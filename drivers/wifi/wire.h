/* SPDX-License-Identifier: GPL-2.0-only */
/* Only an 802.11 infrastructure BSS with CCMP pairwise and WPA-PSK.
 * Ignore all other BSSes and keep the selected identity on the device. */
#include "band.h"
static int rsn_client(const unsigned char *p,unsigned int n)
{
 unsigned int i,num,k=6,found=0;
 if(n<18 || p[0]!=1 || p[1] || memcmp(p+2,"\0\x0f\xac",3))return 0;
 for(i=0;i<2;i++){
  if(k+2>n)return 0;
  num=p[k]+256*p[k+1];k+=2;
  if(!num || num>(n-k)/4)return 0;
  while(num--){
   if(!memcmp(p+k,"\0\x0f\xac",3) && p[k+3]==(i?2:4))found|=1U<<i;
   k+=4;
  }
 }
 return found==3 && (k==n || (k+2<=n && !(p[k]&64)));
}
static int join_wire(unsigned char *p,const unsigned char *pair,unsigned int subtype)
{
 unsigned int len,start;
 if(subtype!=9 && subtype!=10)return -1;
 len=subtype==9?72:16;start=subtype==9?0:80;
 if(pair[start]!=7 || pair[start+1]!=subtype || pair[start+2]!=len+8 ||
    pair[start+3] || pair[start+4]!=1 || pair[start+5] || pair[start+6] || pair[start+7]!=1 ||
    memcmp(pair+8,pair+96,6) || !sta_pair_ok(pair))return -1;
 memset(p,0,160);p[2]=56;p[3]=(len<<4)&255;p[4]=len>>4;
 p[61]=7;p[62]=subtype;p[63]=16;memcpy(p+64,pair+start+8,len);
 return len;
}
