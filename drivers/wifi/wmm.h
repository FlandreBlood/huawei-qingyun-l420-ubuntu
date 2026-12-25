/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef KL_WMM_H
#define KL_WMM_H
#include "ht20.h"
static unsigned int wmm_trial,wmm_ready;
static unsigned int retry_mode;
#ifdef __KERNEL__
module_param(retry_mode,uint,0400);
module_param(wmm_trial,uint,0400);
module_param(wmm_ready,uint,0400);
MODULE_PARM_DESC(wmm_trial,"ch153 only: 1 prioritize DHCP and ARP, 2 also negotiate WMM");
#endif
/* Hi1105 5/1 forwards a split MAC header. The CB length includes it.
 * Never parse the unused HCC tail as association response IEs. */
static inline int kl_mgmt_size(unsigned int cb,unsigned int hdr,unsigned int n)
{
 if(hdr!=24 || cb<hdr+6 || cb-hdr>n || (n!=cb && n!=cb-hdr))return -1;
 return (int)(cb-hdr);
}
/* One WMM Parameter Element. No U-APSD or admission-controlled BE. */
static int kl_wmm_ap(const unsigned char *p,unsigned int n)
{
 unsigned int found=0;
 if(!p || n>1530)return 0;
 while(n){
  unsigned int l,j,mask=0;
  if(n<2 || (l=p[1])>n-2)return 0;
  if(p[0]==221 && l>=4 && !memcmp(p+2,"\x00\x50\xf2\x02",4)){
   if(found++ || l!=24 || p[6]!=1 || p[7]!=1)return 0;
   for(j=10;j<26;j+=4){
    unsigned int ac=(p[j]>>5)&3;
    if((mask&(1U<<ac)) || !(p[j]&15) || (!ac && (p[j]&16)) ||
       (p[j+1]&15)>(p[j+1]>>4))return 0;
    mask|=1U<<ac;
   }
   if(mask!=15)return 0;
  }
  n-=l+2;p+=l+2;
 }
 return found==1;
}
static int kl_wmm_rx(const unsigned char *h,unsigned int len,unsigned int enabled)
{
 if((h[1]&7)!=2 || (h[22]&15))return 0;
 if(h[0]==8)return len==24;
 /* Single MSDU, no 4-address, fragments, block ack, A-MSDU or HTC. */
 return enabled && h[0]==0x88 && len==26 && !(h[1]&128) && !(h[24]&0xe8);
}
static unsigned int kl_control_type(const unsigned char *d,unsigned int n)
{
 unsigned int h;
 if(n<14)return 31;
 if(d[12]==8 && d[13]==6 && n>=42 && !memcmp(d+14,"\0\1\10\0\6\4\0",7))
  return d[21]==1?3:d[21]==2?2:31;
 if(n<42 || d[12]!=8 || d[13] || d[14]>>4!=4 || d[23]!=17 ||
    (d[20]&0x3f) || d[21])return 31;
 h=4*(d[14]&15);
 if(h<20 || n<22+h || d[16]*256U+d[17]<h+8 || d[16]*256U+d[17]>n-14)return 31;
 return !memcmp(d+14+h,"\0\104\0\103",4)?0:31;
}
#endif
