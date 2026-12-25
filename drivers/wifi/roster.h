/* SPDX-License-Identifier: GPL-2.0-only */
/* BSS scope is one registered wiphy. Notify the connection owner only after
 * the upper layer selects the AP and the channel is regulatory-checked. */
#include "selection.h"
static struct kl_ap kl_aps[AP_LIMIT];
static DEFINE_SPINLOCK(kl_ap_lock);
static void kl_remember(const struct kl_result *f)
{
 struct kl_join_input in={};
 const u8 *ie=f->body+12;
 unsigned int k=0,secure=0,i,slot=0;
 unsigned long now=jiffies;
 if(!sta_valid(f->channel) || (f->body[10]&19)!=17 ||
    !ether_addr_equal(f->hdr+10,f->hdr+16) ||
    (f->hdr[0]==0x50 && !ether_addr_equal(f->hdr+4,kl_sta_mac)) ||
    kl_beacon_params(&in,f))return;
 while(k+2<=f->ielen){
  unsigned int id=ie[k],n=ie[k+1];k+=2;
  if(n>f->ielen-k)return;
  if(id==48){
   if(!rsn_client(ie+k,n) || ie[k+5]!=4)return;
   secure++;
  }
  k+=n;
 }
 if(secure!=1 || k!=f->ielen)return;
 spin_lock(&kl_ap_lock);
 for(i=0;i<AP_LIMIT;i++){
  struct kl_ap *ap=&kl_aps[i];
  if(!ap->join.ssid_len || ether_addr_equal(ap->join.bssid,in.bssid)){slot=i;break;}
  if(time_before(ap->seen,kl_aps[slot].seen))slot=i;
 }
 kl_aps[slot]=(struct kl_ap){.join=in,.seen=now,.signal=f->signal,.wide=kl_rf149_ap(ie,f->ielen,f->channel)};
 spin_unlock(&kl_ap_lock);
}
static int kl_choose(struct cfg80211_connect_params *s)
{
 struct kl_ap ap={};
 int i;
 spin_lock(&kl_ap_lock);
 i=kl_pick(kl_aps,s->ssid,s->ssid_len,s->bssid,s->bssid_hint,
   s->channel?s->channel->hw_value:0,jiffies,45*HZ);
 if(i>=0)ap=kl_aps[i];
 spin_unlock(&kl_ap_lock);
 if(i<0)return -ENOENT;
 WRITE_ONCE(rf_selected,0);
 WRITE_ONCE(sta_channel,ap.join.channel);
 /* Only enable VHT for the recognized primary/center and current
  * regulatory flags. Recheck the primary even for legacy fallback. */
 if(rf149 && sta_channel==149 && ap.wide){
  if(rf149>2 || rateplan)return -EINVAL;
  WRITE_ONCE(rf_selected,rf149);
  if(!kl_channel_allowed())WRITE_ONCE(rf_selected,0);
 }
 if(!kl_channel_allowed() || kl_build_join(air_pair,&ap.join) ||
    !sta_pair_ok(air_pair))return -EINVAL;
 ssid_bytes=ap.join.ssid_len;
 memcpy(air_ssid,ap.join.ssid,ssid_bytes);
 ether_addr_copy(sta_bssid,ap.join.bssid);
 signal_db=ap.signal;
 target_scan_time=ap.seen;
 WRITE_ONCE(choices,1);
 return 0;
}
