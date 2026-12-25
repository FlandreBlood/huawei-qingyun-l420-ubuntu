/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef KLVV_STA_BAND_H
#define KLVV_STA_BAND_H
/* Fixed for one lifetime of the Wi-Fi driver. Only the selected primary can be probed.
 * Restrict TX to this board's CN non-DFS list, then check cfg80211 again. */
static unsigned int sta_channel=6;
#ifdef __KERNEL__
module_param(sta_channel,uint,0400);
MODULE_PARM_DESC(sta_channel,"KLVV STA primary channel (1..13 or 149/153/157/161/165), 20 MHz");
#endif
static inline int sta_valid(unsigned int c)
{
 return (c>=1 && c<=13) || (c>=149 && c<=165 && !((c-149)%4));
}
static inline int high_band(void) { return sta_channel>=149; }
static inline int sta_ap_ok(const unsigned char *want,const unsigned char *seen)
{
 unsigned int i,nonzero=0;
 if(!high_band())return 1;
 for(i=0;i<6;i++){
  if(want[i]!=seen[i])return 0;
  nonzero|=want[i];
 }
 return nonzero && !(want[0]&1);
}
static inline unsigned int sta_idx(void) { return high_band()?13+(sta_channel-149)/4:sta_channel-1; }
static inline unsigned int sta_oem_idx(void) { return high_band()?sta_idx()+7:sta_channel-1; }
static inline unsigned int sta_freq(void) { return high_band()?5000+sta_channel*5:2407+5*sta_channel; }
static inline int sta_pair_ok(const unsigned char *p)
{
 return sta_valid(sta_channel) && p[16]==sta_channel && p[17]==high_band() &&
  !p[18] && p[19]==sta_oem_idx() && (!high_band() || p[64]==2);
}
/* Hi1105: hmac_config_sta_update_rates -> hmac_config_start_vap_event(false).
 * Only after selection. Keep management rate init false, 11a, 5 GHz, 20 MHz,
 * non-P2P, zero all padding and the reserved net_device pointer. */
static inline int sta_refresh_vap(unsigned char *v,const unsigned char *pair)
{
 unsigned int i;
 if(!v || !pair || !high_band() || !sta_pair_ok(pair))return -1;
 for(i=0;i<24;i++)v[i]=0;
 v[2]=1;
 return 0;
}
/* Factory HMAC 2203 and 2403 both sync the opmode flag (byte 10) in a
 * 24-byte CFG2012. This client has no VHT operating-mode support.
 * No other capability or reserved byte may be set. Only ch153 trials. */
static inline int kl_legacy_sync(unsigned char *out,unsigned int len,const unsigned char *pair)
{
 unsigned int i;
 if(!out || len!=24 || !pair || sta_channel!=153 || !sta_pair_ok(pair))return -1;
 for(i=0;i<len;i++)out[i]=0;
 return 0;
}
static const unsigned char basic_rates[]={2,4,11,22,12,18,24,36,48,72,96,108};
/* Optional 5 GHz 20 MHz subset for a comparison with the same AP.
 * Keep 6, 12, 24 Mbit/s, the basic set advertised on that primary.
 * HMAC info and the supported rates IE must agree. */
static unsigned int rateplan;
#ifdef __KERNEL__
module_param(rateplan,uint,0400);
#endif
static inline unsigned int sta_count(void) { return high_band()?(rateplan==1?3:8):12; }
static inline const unsigned char *sta_rates(void) {
 static const unsigned char mandatory[]={12,24,48};
 return high_band() && rateplan==1 ? mandatory : basic_rates+(high_band()?4:0);
}
/* mac_h2d_usr_info_stru and mac_h2d_usr_rate_info_stru, Hi1105 V100.
 * The firmware's 11a protocol enum is zero. No HT/VHT capabilities yet. */
static inline void peer_mode(unsigned char info[16],unsigned char rates[124])
{
 unsigned int n=sta_count(), mode=high_band()?0:3, j;
 for(j=0;j<16;j++)info[j]=0;
 for(j=0;j<124;j++)rates[j]=0;
 info[0]=1; info[4]=mode;info[5]=mode;info[6]=mode;info[11]=3;
 rates[0]=1;rates[108]=n;rates[121]=mode;
 for(j=0;j<n;j++)rates[109+j]=sta_rates()[j];
}
#endif
