/* SPDX-License-Identifier: GPL-2.0-only */
/* FullMAC: wpa_supplicant handles WPA2; no passwords in driver.
 * Single owner thread serializes all HCC frames and key writes. */
#include "pack.h"
#include <net/netdev_queues.h>
static const u32 kl_suites[]={WLAN_CIPHER_SUITE_CCMP};
static const u32 kl_akm[]={WLAN_AKM_SUITE_PSK};
static struct sk_buff_head kl_out;
static struct completion key_sent;
static bool pending_join,notified,ended,active_keys[4];
static u8 assoc_ies[512];
static int assoc_len,key_rc;
static unsigned long expiry;
static unsigned int sent_pae,sent_ip,got_ip;
static int kl_connect(struct wiphy *phy,struct net_device *d,struct cfg80211_connect_params *s)
{
 const struct cfg80211_crypto_settings *ct=&s->crypto;
 bool psk;
 const u8 *rsn;
 if(ks.closing || READ_ONCE(armed) || ks.request || pending_join || READ_ONCE(ended))return -EBUSY;
 pr_info("KL-DESK connect v=%u group=%u pair=%d akm=%d port=%d mfp=%d auth=%d\n",
     ct->wpa_versions,ct->cipher_group&255,ct->n_ciphers_pairwise,ct->n_akm_suites,
     ct->control_port_over_nl80211,s->mfp,s->auth_type);
 /* nl80211 may supply a list of candidate AKMs. Negotiate only our
  * advertised PSK with CCMP. Never substitute another method for an
  * explicitly selected AKM or an AP requiring frame protection. */
 rsn=s->ie_len?cfg80211_find_ie(WLAN_EID_RSN,s->ie,s->ie_len):NULL;
 psk=kl_psk_offer(ct->akm_suites,ct->n_akm_suites,rsn);
 pr_info("KL-DESK candidates=%x,%x PSK=%d rsn_len=%u\n",
    ct->n_akm_suites?ct->akm_suites[0]:0,ct->n_akm_suites>1?ct->akm_suites[1]:0,
    psk,rsn?rsn[1]:0);
 if(ct->wpa_versions!=NL80211_WPA_VERSION_2 || ct->cipher_group!=WLAN_CIPHER_SUITE_CCMP ||
    ct->n_ciphers_pairwise!=1 || ct->ciphers_pairwise[0]!=WLAN_CIPHER_SUITE_CCMP ||
    !psk ||
    ct->control_port_over_nl80211 || s->mfp==NL80211_MFP_REQUIRED ||
    (s->auth_type!=NL80211_AUTHTYPE_OPEN_SYSTEM && s->auth_type!=NL80211_AUTHTYPE_AUTOMATIC))
  return -EOPNOTSUPP;
 {int rc=kl_choose(s);if(rc){pr_info("KL-DESK select rc=%d\n",rc);return rc;}}
 expiry=jiffies+(high_band()?10:6)*HZ;
 WRITE_ONCE(pending_join,true);
 WRITE_ONCE(station_air,true);
 smp_store_release(&join_air,true);
 pr_info("KL-MANAGED connect channel=%u secure=1\n",sta_channel);
 return 0;
}
static void kl_link_off(u16 reason)
{
 WRITE_ONCE(ended,true);
 netif_carrier_off(ks.nd);
 netif_tx_disable(ks.nd);
 if(xchg(&notified,false))
  cfg80211_disconnected(ks.nd,reason,NULL,0,true,GFP_KERNEL);
 else if(xchg(&pending_join,false))
  cfg80211_connect_result(ks.nd,air_pair+8,NULL,0,NULL,0,WLAN_STATUS_UNSPECIFIED_FAILURE,GFP_KERNEL);
}
static int kl_disconnect(struct wiphy *phy,struct net_device *d,u16 reason)
{
 if(notified || pending_join)kl_link_off(reason);
 return 0;
}
static int kl_install(struct wiphy *phy,struct net_device *d,int link,u8 idx,bool pair,
                      const u8 *addr,struct key_params *k)
{
 struct sk_buff *skb;
 u8 *a;
 if(ks.closing || !READ_ONCE(notified) || READ_ONCE(ended))return -ENOTCONN;
 if(link>=0 || idx>3 || pair!=(idx==0) || k->cipher!=WLAN_CIPHER_SUITE_CCMP || k->key_len!=16 ||
    (k->seq_len!=0 && k->seq_len!=6) || !k->key || (k->seq_len && !k->seq) ||
    (pair && (!addr || !ether_addr_equal(addr,air_pair+8))))return -EINVAL;
 skb=alloc_skb(68,GFP_KERNEL);
 if(!skb)return -ENOMEM;
 a=skb_put_zero(skb,68);a[0]=idx;a[1]=pair;
 if(pair)memcpy(a+2,addr,6);
 memcpy(a+8,k->key,16);
 if(k->seq_len)memcpy(a+40,k->seq,k->seq_len);
 put_unaligned_le32(16,a+56);put_unaligned_le32(k->seq_len,a+60);
 put_unaligned_le32(WLAN_CIPHER_SUITE_CCMP,a+64);
 skb->cb[0]=1;
 reinit_completion(&key_sent);
 skb_queue_tail(&kl_out,skb);
 if(!wait_for_completion_timeout(&key_sent,HZ)){
  WRITE_ONCE(ended,true);return -ETIMEDOUT;
 }
 return key_rc;
}
static int kl_del(struct wiphy *phy,struct net_device *d,int link,u8 idx,bool pair,const u8 *addr)
{
 if(idx>=4 || !READ_ONCE(active_keys[idx]))return -ENOENT;
 /* Never reuse a security context after key deletion. */
 WRITE_ONCE(ended,true);
 WRITE_ONCE(stop_air,true);
 return 0;
}
static int kl_default(struct wiphy *phy,struct net_device *d,int link,u8 idx,bool uni,bool multi)
{
 return idx<4 && READ_ONCE(active_keys[idx])?0:-ENOENT;
}
/* Serialized ndo_start_xmit producer and one HCC consumer. Let the
 * qdisc retain bursts rather than silently dropping the 129th packet.
 * Pause at 32 ordinary frames and restart at 8. The recheck + barrier
 * in the netif helpers handles the last-completion/queue-stop race.
 * Key installation is serialized separately and never flow-controlled. */
static unsigned int q_stops,q_wakes;
module_param(q_stops,uint,0400);
module_param(q_wakes,uint,0400);
static inline unsigned int kl_free_slots(void)
{
 unsigned int used=skb_queue_len_lockless(&kl_out);
 return used<32 ? 32-used : 0;
}
static inline void kl_q_done(unsigned int bytes)
{
 struct netdev_queue *q=netdev_get_tx_queue(ks.nd,0);
 if(!__netif_txq_completed_wake(q,1,bytes,kl_free_slots(),24,
    READ_ONCE(ended) || !READ_ONCE(notified) || !netif_carrier_ok(ks.nd)))
  ++q_wakes;
}
static netdev_tx_t kl_transmit(struct sk_buff *s,struct net_device *nd)
{
 if(READ_ONCE(ended) || !READ_ONCE(notified) || skb_queue_len(&kl_out)>=128 ||
    skb_is_gso(s) || s->len>1514 || s->len<15){
  nd->stats.tx_dropped++;dev_kfree_skb_any(s);return NETDEV_TX_OK;
 }
 s->cb[0]=0;
 if(kl_ac())netdev_sent_queue(nd,s->len);
 skb_queue_tail(&kl_out,s);
 if(kl_ac() && !netif_txq_maybe_stop(netdev_get_tx_queue(nd,0),kl_free_slots(),1,24))
  ++q_stops;
 return NETDEV_TX_OK;
}
static void kl_purge(void)
{
 struct sk_buff *s;
 while((s=skb_dequeue(&kl_out))){
  if(s->cb[0]){
   memzero_explicit(s->data,s->len);
   key_rc=-ENETDOWN;
   complete(&key_sent);
  }
  kfree_skb(s);
 }
}
static unsigned int unicast_rx,group_rx,rx_drops,opaque_rx,control_rx;
module_param(unicast_rx,uint,0400);
module_param(group_rx,uint,0400);
module_param(opaque_rx,uint,0400);
module_param(rx_drops,uint,0400);
module_param(control_rx,uint,0400);
module_param(sent_ip,uint,0400);
module_param(got_ip,uint,0400);
static unsigned int rx_arp,rx_ip,rx_icmp,tx_arp,tx_icmp,rx_fmt;
static void kl_indicate(const u8 *x,const u8 *v,unsigned int len)
{
 struct sk_buff *s;
 const u8 *h=x+22;
 bool pae;
 if(v-(x+3)>=55){
  if(is_multicast_ether_addr(h+4))group_rx++;
  else unicast_rx++;
 }
 if(v-(x+3)<55 || !kl_wmm_rx(h,x[6]&63,wmm_ready)){rx_fmt++;rx_drops++;return;}
 if(
    !ether_addr_equal(h+10,air_pair+8) || !is_valid_ether_addr(h+16) ||
    (!is_multicast_ether_addr(h+4) && !ether_addr_equal(h+4,kl_sta_mac)) ||
    len<9 || len>1508 || memcmp(v,"\xaa\xaa\x03\0\0\0",6)){rx_drops++;return;}
 pae=get_unaligned_be16(v+6)==ETH_P_PAE;
 if(pae && !ether_addr_equal(h+16,air_pair+8))return;
 if(!pae && (!active_keys[0] || !(h[1]&0x40))){opaque_rx++;return;}
 if(!notified || ended)return;
 s=netdev_alloc_skb_ip_align(ks.nd,len+6);if(!s)return;
 skb_put_data(s,h+4,6);skb_put_data(s,h+16,6);skb_put_data(s,v+6,len-6);
 s->protocol=eth_type_trans(s,ks.nd);
 if(!pae){
  got_ip++;
  if(v[6]==8 && v[7]==6)rx_arp++;
  if(v[6]==8 && !v[7]){rx_ip++;if(len>=28 && v[17]==1)rx_icmp++;}
 }
 ks.nd->stats.rx_packets++;ks.nd->stats.rx_bytes+=len+6;
 if(pae)pr_info("KL-MANAGED EAPOL rx\n");
 netif_rx(s);
}
static int kl_get_sta(struct wiphy *phy,struct net_device *d,const u8 *addr,struct station_info *s)
{
 if(!READ_ONCE(notified) || !ether_addr_equal(addr,sta_bssid))return -ENOENT;
 s->signal=READ_ONCE(signal_db);
 s->rx_packets=d->stats.rx_packets;
 s->tx_packets=d->stats.tx_packets;
 s->rx_bytes=d->stats.rx_bytes;s->tx_bytes=d->stats.tx_bytes;
 s->filled=BIT_ULL(NL80211_STA_INFO_SIGNAL)|BIT_ULL(NL80211_STA_INFO_RX_PACKETS)|
  BIT_ULL(NL80211_STA_INFO_TX_PACKETS)|BIT_ULL(NL80211_STA_INFO_RX_BYTES64)|BIT_ULL(NL80211_STA_INFO_TX_BYTES64);
 return 0;
}
