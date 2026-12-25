/* SPDX-License-Identifier: GPL-2.0-only */
/* Hi1105 KLVV-W5821D only, 2403 and 2203 HMAC. One local station.
 * Build startup and scan records. Targeted probes require cfg80211 approval.
 * Zero every host pointer, padding and all unused channel entries.
 * Offsets here are in the 536-byte H2D structure, not the inner struct. */
#include "band.h"
enum { FW_CALI_LEN=22972, FW_PART_LEN=1556, STA_CHUNKS=30 };
/* Compare the OEM VHT VAP setup with the 11a and HT setup.
 * Keep join and association legacy 20 MHz for this diagnostic. */
static unsigned int vap5;
static bool start2g;
static bool long_listen;
#ifdef __KERNEL__
module_param(vap5,uint,0400);
module_param(start2g,bool,0400);
module_param(long_listen,bool,0400);
#endif
/* Construct the requested subset on each trigger. Preserve the
 * request sequence number. Bit 13 is channel 149 (OEM index 20). */
static int kl_channels(unsigned char *v,unsigned int mask)
{
 unsigned int n=0,j;
 if(!mask || (mask>>18))return -1;
 for(j=0;j<18;j++)if(mask & (1U<<j)){
  unsigned int k=328+4*n++;
  v[k]=j<13?j+1:149+(j-13)*4;
  v[k+1]=(j>=13);v[k+2]=0;v[k+3]=j<13?j:j+7;
 }
 v[500]=n;v[502]=n>5?120:240;v[506]=8;v[507]=1;
 return 0;
}
static int station_frame(unsigned char *p,unsigned int i,const unsigned char *mac,unsigned int mask)
{
 unsigned int j,n;
 unsigned char *v;
 if(!p || !mac || (mac[0]&1) || i<54 || i>60)return -1;
 for(j=0;j<1560;j++)p[j]=0;
 p[1]=i+1;p[2]=56;p[61]=1;p[62]=2;p[63]=0x10;
 v=p+68;
 switch(i){
 case 54: /* HMAC_TO_DMAC_SYN_CREATE_CFG_VAP, uint16 payload */
  p[62]=1;p[63]=0;n=2;break;
 case 55: /* WLAN_CFGID_ADD_VAP, STA, first data VAP, legacy (non-P2P). */
  p[64]=100;p[66]=24;v[0]=1;v[4]=1;v[11]=1;n=28;break;
 case 56:
  p[64]=0;p[66]=8;for(j=0;j<6;j++)v[j]=mac[j];n=12;break;
 case 57: /* START_VAP: retain legacy 2 GHz init, 11a for 5 GHz; tune after passive scan. */
  p[64]=101;p[66]=24;v[0]=1;if(high_band() && vap5 && vap5!=5 && vap5!=6)return -1;
  v[1]=(high_band() && !start2g)?vap5:5;v[2]=high_band() && !start2g;n=28;break;
 case 58:case 59:case 60:
  p[61]=7;p[62]=6;n=536;
  v=p+64;
  v[8]=1;v[9]=0;v[10]=1;v[11]=1;
  for(j=0;j<6;j++){v[12+j]=mac[j];v[20+j]=0xff;}
  v[19]=(mask&0x1fff)?1:2;
  v[320]=0; /* zero probe requests */
  if(kl_channels(v,mask))return -1;
  if(!(mask&0x1fff) && (mask & (mask-1))){v[19]=1;v[502]=400&255;v[503]=400>>8;}
  /* u16 us_scan_time in ms, low and high octets. Listen for ~9
   * beacon intervals only on the fixed primary. Never extend TX. */
  if(long_listen && high_band() && sta_valid(sta_channel) && mask==(1U<<sta_idx())){
   v[19]=1;v[502]=960&255;v[503]=960>>8;
  }
  break;
 default:return -1;
 }
 p[3]=(n<<4)&255;p[4]=n>>4;
 return n;
}
/* A single active scan for the saved network. Offsets from Hi1105
 * hd_event.h, mac_scan_req_stru + 8. Each SSID slot is 36 bytes.
 * Only called for a cfg80211 active request on our allowed primary. */
static inline int kl_target_scan(unsigned char *v,unsigned int mask,const unsigned char *ap,
                          const unsigned char *id,unsigned int size)
{
 unsigned int i;
 if(!sta_valid(sta_channel) || !high_band() || mask!=(1U<<sta_idx()) ||
    !sta_ap_ok(ap,ap) || !size || size>32 || v[500]!=1 ||
    v[328]!=sta_channel || v[329]!=1 || v[330] || v[331]!=sta_oem_idx())return -1;
 for(i=0;i<size;i++)if(!id[i])return -1;
 v[9]=1;
 for(i=0;i<6;i++)v[20+i]=ap[i];
 for(i=0;i<size;i++)v[32+i]=id[i];
 v[320]=1;
 v[502]=150;v[503]=0;
 return 0;
}
/* Both chains arrive with a full-sized final packet. Do not retain bytes
 * beyond the actual OEM length, or copy calibration data off-board. */
static int cal_step(unsigned int count,unsigned int idx,unsigned int n)
{
 unsigned int off=idx*FW_PART_LEN;
 if(count>=STA_CHUNKS || idx!=count%15 || n!=FW_PART_LEN || off>=FW_CALI_LEN)return -1;
 return off+n>FW_CALI_LEN ? FW_CALI_LEN-off : n;
}

/* hd_event.h mac_scan_req_stru +8. Return to the serving channel while
 * scanning. Do not send any probes or change association state. */
static int kl_background(unsigned char *v,unsigned int n)
{
 if(n!=536 || v[9] || v[320] || !v[500] || v[500]>18 || v[504] || v[506]!=8 || v[507]!=1)
  return -1;
 v[19]=1;
 v[324]=1;v[325]=2;v[326]=110;v[327]=0;
 v[502]=48;v[503]=0;v[504]=1;
 return 0;
}
