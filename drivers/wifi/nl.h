/* SPDX-License-Identifier: GPL-2.0-only */
/* Explicit primary channel for one managed station. Scans default to passive. */
#include <linux/etherdevice.h>
#include <net/cfg80211.h>
#include "beacon.h"
#include "checkjoin.h"
#include "link.h"
#include "probe149.h"
static bool kl_allow149(const struct ieee80211_channel *ch)
{
 return ch->hw_value==149 && ch->center_freq==5745 && ch->band==NL80211_BAND_5GHZ &&
   !(READ_ONCE(ch->flags)&(IEEE80211_CHAN_DISABLED|IEEE80211_CHAN_NO_IR|
                            IEEE80211_CHAN_RADAR|IEEE80211_CHAN_NO_20MHZ));
}
struct kl_scan_session {
 u8 probe_mac[6],probe_id[32],probe_size;
 struct wiphy *phy;
 struct wireless_dev wd;
 struct platform_device *pdev;
 struct net_device *nd;
 struct cfg80211_scan_request *request;
 struct completion trigger;
 struct ieee80211_supported_band band,hi;
 struct ieee80211_channel channels[18];
 struct ieee80211_rate rates[12];
 unsigned int received,accepted,reason[7],done;
 unsigned int mask,round,dry[7],lo,high;
 bool closing,probe,background,bg_failed,survey80;
};
static struct kl_scan_session ks;
static bool wide_listen;
module_param(wide_listen,bool,0600);
MODULE_PARM_DESC(wide_listen,"149/155 passive foreground survey with all 4 channels allowed");
static bool kl_wide149_ok(void)
{
 unsigned int k;
 for(k=0;k<4;k++){
  const struct ieee80211_channel *s=&ks.channels[13+k];
  if(s->center_freq!=5745+20*k || s->hw_value!=149+4*k ||
     s->band!=NL80211_BAND_5GHZ ||
     (READ_ONCE(s->flags)&(IEEE80211_CHAN_DISABLED|IEEE80211_CHAN_NO_IR|
      IEEE80211_CHAN_RADAR|IEEE80211_CHAN_NO_20MHZ|IEEE80211_CHAN_NO_80MHZ|
      (k%2?IEEE80211_CHAN_NO_HT40MINUS:IEEE80211_CHAN_NO_HT40PLUS))))return false;
 }
 return true;
}
static bool kl_channel_allowed(void)
{
 struct ieee80211_channel *ch;
 if(!sta_valid(sta_channel))return false;
 ch=&ks.channels[sta_idx()];
 if(READ_ONCE(rf_selected)==2 && (sta_channel!=149 || !kl_wide149_ok()))return false;
 return ch->center_freq==sta_freq() && ch->hw_value==sta_channel &&
  ch->band==(high_band()?NL80211_BAND_5GHZ:NL80211_BAND_2GHZ) &&
  !(READ_ONCE(ch->flags)&(IEEE80211_CHAN_DISABLED|IEEE80211_CHAN_NO_IR|
    IEEE80211_CHAN_RADAR|IEEE80211_CHAN_NO_20MHZ));
}
#include "roster.h"
#include "portdev.h"
static bool bgscan;
module_param(bgscan,bool,0600);
static int kl_nl_trigger(struct wiphy *phy,struct cfg80211_scan_request *req)
{
 unsigned int i,m=0;
 unsigned int state=READ_ONCE(armed);
 if(state && (state!=6 || !READ_ONCE(bgscan) || READ_ONCE(ks.bg_failed) ||
   !READ_ONCE(notified) || !READ_ONCE(active_keys[0])))return -EBUSY;
 if(phy!=ks.phy || READ_ONCE(ended) || READ_ONCE(pending_join) || ks.closing || ks.request)return -EBUSY;
 pr_info("KL-NL request ssids=%d ie=%zu channels=%u flags=%x\n",req->n_ssids,req->ie_len,req->n_channels,req->flags);
 if(req->n_ssids>1 || req->ie_len>1024 || !req->n_channels || req->n_channels>18 || (req->flags & NL80211_SCAN_FLAG_RANDOM_ADDR))return -EOPNOTSUPP;
 for(i=0;i<req->n_channels;i++){
  int n;
  for(n=0;n<18;n++)if(req->channels[i]==ks.channels+n && !(ks.channels[n].flags&IEEE80211_CHAN_DISABLED))m|=BIT(n);
 }
 if(hweight32(m)!=req->n_channels || READ_ONCE(stop_air))return -EINVAL;
 ks.background=state==6;
 ks.probe=false;
 if(!state && m==BIT(13) && req->n_ssids==1 && req->ssids &&
    req->ssids[0].ssid_len && req->ssids[0].ssid_len<=32 && !req->duration_mandatory &&
    kl_allow149(&ks.channels[13]) && !memchr(req->ssids[0].ssid,0,req->ssids[0].ssid_len) &&
    (is_broadcast_ether_addr(req->bssid) || is_valid_ether_addr(req->bssid))){
  ether_addr_copy(ks.probe_mac,req->bssid);
  ks.probe_size=req->ssids[0].ssid_len;
  memcpy(ks.probe_id,req->ssids[0].ssid,ks.probe_size);
  ks.probe=true;
 }
 ks.survey80=ac149 && READ_ONCE(wide_listen) && !state && !ks.probe &&
             !req->duration_mandatory && (m&GENMASK(16,13))==GENMASK(16,13);
 ks.mask=m;
 ks.round++;
 ks.request=req;
 pr_info("KL-NL accepted probe=%u channels=%u round=%u mask=%x\n",ks.probe,req->n_channels,ks.round,m);
 complete(&ks.trigger);
 return 0;
}
static const struct cfg80211_ops kl_ops={
 .get_station=kl_get_sta,.scan=kl_nl_trigger,.connect=kl_connect,.disconnect=kl_disconnect,
 .add_key=kl_install,.del_key=kl_del,.set_default_key=kl_default
};
static int kl_open(struct net_device *nd)
{
 netif_carrier_off(nd);
 netif_tx_disable(nd);
 return 0;
}
static const struct net_device_ops kl_net_ops={.ndo_open=kl_open,.ndo_start_xmit=kl_transmit};
static void kl_scan_end(int rc,bool last)
{
 struct cfg80211_scan_info info={.aborted=!!rc || ks.done!=1};
 struct cfg80211_scan_request *req;
 if(!ks.phy)return;
 wiphy_lock(ks.phy);
 ks.closing=last;
 req=ks.request;
 ks.request=NULL;
 ks.probe=false;ks.probe_size=0;
 memzero_explicit(ks.probe_id,sizeof(ks.probe_id));
 eth_zero_addr(ks.probe_mac);
 if(!last)reinit_completion(&ks.trigger);
 if(req)cfg80211_scan_done(req,&info);
 wiphy_unlock(ks.phy);
 if(req){
  pr_info("KL-NL reports=%u accepted=%u skip=%u/%u/%u/%u/%u/%u done=%u aborted=%u rc=%d\n",
    ks.received,ks.accepted,ks.reason[1],ks.reason[2],ks.reason[3],ks.reason[4],ks.reason[5],ks.reason[6],ks.done,info.aborted,rc);
  pr_info("KL-JOIN offline=%u band2=%u band5=%u skipped=%u/%u/%u/%u/%u/%u enqueued=0\n",
    ks.dry[0],ks.lo,ks.high,ks.dry[1],ks.dry[2],ks.dry[3],ks.dry[4],ks.dry[5],ks.dry[6]);
  memset(ks.dry,0,sizeof(ks.dry));ks.lo=0;ks.high=0;
  if(last)msleep(2500);
 }
}
static void kl_scan_close(int rc)
{
 if(!ks.phy)return;
 kl_scan_end(rc,true);
 kl_link_off(WLAN_REASON_DEAUTH_LEAVING);
 unregister_netdev(ks.nd);
 kl_purge();
 free_netdev(ks.nd);
 wiphy_unregister(ks.phy);
 wiphy_free(ks.phy);
 put_device(&ks.pdev->dev);
 ks.phy=NULL;
 pr_info("KL-NL interface removed\n");
}
static int kl_scan_open(void)
{
 struct device_node *node;
 struct wiphy *phy;
 struct net_device *nd;
 int rc,i;
 static const int rates[]={10,20,55,110,60,90,120,180,240,360,480,540};
 init_completion(&ks.trigger);
 init_completion(&key_sent);skb_queue_head_init(&kl_out);
 node=of_find_node_by_path("/hi110x");
 if(!node)return -ENODEV;
 if(!of_device_is_compatible(node,"hisilicon,hi1105")){of_node_put(node);return -ENODEV;}
 ks.pdev=of_find_device_by_node(node);
 of_node_put(node);
 if(!ks.pdev)return -ENODEV;
 rc=-EBUSY;
 if(ks.pdev->dev.driver || strcmp(dev_name(&ks.pdev->dev),"hi110x"))goto put;
 rc=-ENOMEM;
 phy=wiphy_new(&kl_ops,0);
 if(!phy)goto put;
 set_wiphy_dev(phy,&ks.pdev->dev);
 phy->interface_modes=BIT(NL80211_IFTYPE_STATION);
 phy->signal_type=CFG80211_SIGNAL_TYPE_MBM;
 phy->max_scan_ssids=1;phy->max_scan_ie_len=1024;
 phy->cipher_suites=kl_suites;phy->n_cipher_suites=ARRAY_SIZE(kl_suites);
 phy->akm_suites=kl_akm;phy->n_akm_suites=ARRAY_SIZE(kl_akm);
 ether_addr_copy(phy->perm_addr,kl_sta_mac);
 ks.band.band=NL80211_BAND_2GHZ;
 ks.band.channels=ks.channels;ks.band.n_channels=13;
 ks.band.bitrates=ks.rates;ks.band.n_bitrates=12;
 for(i=0;i<12;i++)ks.rates[i].bitrate=rates[i];
 for(i=0;i<13;i++)ks.channels[i]=(struct ieee80211_channel){
  .band=NL80211_BAND_2GHZ,.center_freq=2412+5*i,.hw_value=1+i,
  .flags=0,.max_power=20};
 phy->bands[NL80211_BAND_2GHZ]=&ks.band;
 ks.hi.band=NL80211_BAND_5GHZ;
 ks.hi.channels=ks.channels+13;ks.hi.n_channels=5;
 ks.hi.bitrates=ks.rates+4;ks.hi.n_bitrates=8;
 for(i=0;i<5;i++)ks.channels[13+i]=(struct ieee80211_channel){
  .band=NL80211_BAND_5GHZ,.center_freq=5745+20*i,.hw_value=149+4*i,
  .flags=0,.max_power=20};
 phy->bands[NL80211_BAND_5GHZ]=&ks.hi;
 rc=wiphy_register(phy);
 if(rc)goto free;
 rc=-ENOMEM;
 nd=alloc_etherdev(0);
 if(!nd)goto unreg;
 ks.wd.wiphy=phy;ks.wd.iftype=NL80211_IFTYPE_STATION;ks.wd.netdev=nd;
 nd->ieee80211_ptr=&ks.wd;nd->netdev_ops=&kl_net_ops;
 SET_NETDEV_DEV(nd,wiphy_dev(phy));
 strscpy(nd->name,"klscan0",IFNAMSIZ);
 eth_hw_addr_set(nd,kl_sta_mac);
 nd->mtu=1400;nd->max_mtu=1500;
 netif_carrier_off(nd);
 ks.phy=phy;ks.nd=nd;
 rc=register_netdev(nd);
 if(rc){ks.phy=NULL;free_netdev(nd);goto unreg;}
 pr_info("KL-NL klscan0 registered, managed STA channel %u\n",sta_channel);
 return 0;
unreg:
 wiphy_unregister(phy);
free:
 wiphy_free(phy);
put:
 put_device(&ks.pdev->dev);
 return rc;
}
static void kl_accept_bss(const u8 *x,const u8 *msg,unsigned int len)
{
 struct kl_result f;
 struct ieee80211_channel *ch;
 struct cfg80211_bss *bss;
 int reason;
 ks.received++;
 reason=kl_parse(&f,x+3,msg-(x+3),msg,len);
 if(reason){
  ks.reason[reason]++;
  if(ks.reason[reason]==1)
   pr_info("KL-NL reject=%d ext=%td hdr=%u frame=%u body=%u\n",reason,msg-(x+3),x[6]&63,get_unaligned_le16(x+7),len);
  return;
 }
 ch=&ks.channels[f.channel<=13?f.channel-1:13+(f.channel-149)/4];
 if(ch->flags&IEEE80211_CHAN_DISABLED){ks.reason[6]++;return;}
 bss=cfg80211_inform_bss(ks.phy,ch,
    f.hdr[0]==0x50?CFG80211_BSS_FTYPE_PRESP:CFG80211_BSS_FTYPE_BEACON,f.hdr+16,
    get_unaligned_le64(f.body),get_unaligned_le16(f.body+10),get_unaligned_le16(f.body+8),
    f.body+12,f.ielen,f.signal*100,GFP_KERNEL);
 if(!bss){ks.reason[6]++;return;}
 cfg80211_put_bss(ks.phy,bss);ks.accepted++;
 reason=kl_dry_join(&f);
 if(!reason && !(ch->flags & (IEEE80211_CHAN_DISABLED|IEEE80211_CHAN_NO_IR|IEEE80211_CHAN_RADAR)))kl_remember(&f);
 ks.dry[reason]++;
 if(!reason){if(f.channel<=13)ks.lo++;else ks.high++;}
}
