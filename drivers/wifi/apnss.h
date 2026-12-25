/* SPDX-License-Identifier: GPL-2.0-only */
/* VHT AP capability, not our negotiated PHY. Restrict this experiment to
 * an unambiguous two-stream AP on the measured ch153/center 155 BSS.
 * IEEE 802.11 VHT MCS maps use a two-bit field, 3 means unsupported. */
static inline int kl_two_nss(const unsigned char *p)
{
 unsigned int v=p[0]+256U*p[1];
 return (v&3)!=3 && ((v>>2)&3)!=3 && (v&0xfff0U)==0xfff0U;
}
static inline int kl_ap_two(const unsigned char *ie,unsigned int n,unsigned int chan)
{
 unsigned int seen=0;
 if(!ie || n>1530 || chan!=153)return 0;
 while(n){
  unsigned int id,len;
  if(n<2)return 0;
  id=ie[0];len=ie[1];ie+=2;n-=2;
  if(len>n)return 0;
  if(id==191){ /* VHT Capabilities */
   if((seen&1) || len!=12 || !kl_two_nss(ie+4) || !kl_two_nss(ie+8))return 0;
   seen|=1;
  }else if(id==192){ /* VHT Operation, 80 MHz */
   if((seen&2) || len!=5 || ie[0]!=1 || ie[1]!=155 || ie[2])return 0;
   seen|=2;
  }else if(id==127){ /* WLAN_EXT_CAPA8_OPMODE_NOTIF */
   if((seen&4) || len<8 || !(ie[7]&0x40))return 0;
   seen|=4;
  }
  ie+=len;n-=len;
 }
 return seen==7;
}
static inline int kl_ap_sync(unsigned char *out,unsigned int len,const unsigned char *pair,
                             unsigned int variant)
{
 if(variant>2 || !pair || pair[79]!=(variant?1:0) || kl_legacy_sync(out,len,pair))return -1;
 if(variant==2)out[10]=1;
 return 0;
}
