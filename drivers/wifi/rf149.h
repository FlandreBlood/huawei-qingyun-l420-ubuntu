/* SPDX-License-Identifier: GPL-2.0-only */
/* KLVV / 2403 JOIN_SET_REG is 72 bytes. This is an RX tuning comparison,
 * not a promise to the AP of client HE or aggregation support.
 * The separate ac149 option enables VHT on air. Only change the firmware VAP
 * and the JOIN copy for a confirmed primary 149, center 155, two-stream AP.
 * See baseline54/site149.OGm2Yxx2/events and stats/hmac_sta_update_join_req_params_post_event-2403.asm. */
#ifndef KL_RF149
#define KL_RF149
static unsigned int rf149;
#ifdef __KERNEL__
module_param(rf149,uint,0400);
MODULE_PARM_DESC(rf149,"0 baseline, 1 AP 2SS and opmode sync, 2 also test 149+80 receive tuning");
#endif
/* Require HT Operation and VHT Operation from the very same beacon.
 * HT secondary above, 20/40 operation. No 160, 80+80 or extension below. */
static inline int kl_rf149_ap(const unsigned char *ie,unsigned int len,unsigned int chan)
{
 unsigned int ht=0,vht=0,op=0,om=0,he=0,hop=0;
 if(chan!=149 || !ie || len>1530)return 0;
 while(len){
  unsigned int id,n;
  if(len<2 || ie[1]>len-2)return 0;
  id=ie[0];n=ie[1];ie+=2;len-=2;
  if(id==61){
   if(ht++ || n!=22 || ie[0]!=149 || (ie[1]&7)!=5)return 0;
  }else if(id==191){
   if(vht++ || n!=12 || !kl_two_nss(ie+4) || !kl_two_nss(ie+8))return 0;
  }else if(id==192){
   if(op++ || n!=5 || ie[0]!=1 || ie[1]!=155 || ie[2])return 0;
  }else if(id==255 && n && ie[0]==35){
   if(he++ || n<22)return 0;
  }else if(id==255 && n && ie[0]==36){
   if(hop++ || n<7)return 0;
  }else if(id==127){
   if(om++ || n<8 || !(ie[7]&0x40))return 0;
  }
  ie+=n;len-=n;
 }
 return ht && vht && op && om && he && hop;
}
static inline int kl_rf149_apply(unsigned char *vap,unsigned char *reg,unsigned int size,
                                unsigned int mode,unsigned int approved)
{
 if(!mode)return 0;
 if(mode>2 || !approved || sta_channel!=149)return -1;
 if(!vap && !reg)return -1;
 if(vap){
  if(size!=24 || reg || vap[0] || vap[1] || vap[2]!=1 || vap[3])return -1;
  if(mode==2){vap[1]=10;vap[3]=3;}
 }else{
  if(size!=72 || reg[8]!=149 || reg[9]!=1 || reg[10] || reg[11]!=20 ||
     reg[54] || reg[55] || reg[56]!=2 || reg[71])return -1;
  reg[71]=1; /* maximum NSS at AP */
  if(mode==2){
   reg[10]=3; /* WLAN_BAND_WIDTH_80PLUSPLUS */
   reg[54]=1; /* forty MHz operation */
   reg[55]=3; /* firmware HE/VHT receive bits */
  }
 }
 return 0;
}
#endif
