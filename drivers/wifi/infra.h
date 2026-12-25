/* SPDX-License-Identifier: GPL-2.0-only */
/* Managed STA: retain legacy 11bg or 11a unless a matching AP and explicit
 * mode opt in. Listen interval 10, WPA2-PSK CCMP. No Block Ack sessions. */
static const unsigned char managed_rsn[]={
 48,20,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,2,0,0
};
#include "band.h"
#include "wmm.h"
#include "ba.h"
#include "vht149.h"
static int sta_assoc(unsigned char *p,const unsigned char *ap,const unsigned char *sta,
                     const unsigned char *id,unsigned int size)
{
 unsigned char *v=p+64;
 unsigned int n=0,ns=high_band()?sta_count():8;
 if(!sta_valid(sta_channel) || !size || size>32 || sta_open(p,ap,sta)!=6)return -1;
 memset(v,0,96);
 p[28]=0;
 v[n++]=high_band()?0x11:0x31;v[n++]=4;v[n++]=10;v[n++]=0;
 v[n++]=0;v[n++]=size;memcpy(v+n,id,size);n+=size;
 v[n++]=1;v[n++]=ns;memcpy(v+n,sta_rates(),ns);n+=ns;
 memcpy(v+n,managed_rsn,sizeof(managed_rsn));n+=sizeof(managed_rsn);
 if(!high_band()){v[n++]=50;v[n++]=4;memcpy(v+n,basic_rates+8,4);n+=4;}
 if(ht20){
  if(wmm_trial!=2 || sta_channel!=153 || kl_ht_add(v+n,128-n)<0)return -1;
  n+=28;
 }
 if(kl_ac()){
  if(kl_ac_offer(v+n,128-n,ac149)!=42)return -1;
  n+=42;
 }
 if((sta_channel==153 && wmm_trial==2) || kl_ac()){
  const unsigned char elem[]={221,7,0,0x50,0xf2,2,0,1,0};
  if(n>((ht20||kl_ac())?128:96)-sizeof(elem))return -1;
  memcpy(v+n,elem,sizeof(elem));n+=sizeof(elem);
 }
 p[3]=n<<4;p[4]=n>>4;p[13]=n+24;
 return n;
}
