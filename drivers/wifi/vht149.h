/* SPDX-License-Identifier: GPL-2.0-only */
/* STA only, channel 149, 80 MHz centered at 155. Long guard interval,
 * MCS 0..7, maximum MPDU 3895. Do not open a Block Ack session.
 * No 160 MHz, LDPC, STBC, MU, beamforming, HE or short GI advertised. */
static unsigned int ac149,rf_selected;
#ifdef __KERNEL__
module_param(ac149,uint,0400);
MODULE_PARM_DESC(ac149,"KLVV managed STA: VHT 149/155 only, 1 or 2 streams");
#endif
static inline int kl_ac(void) {return rf_selected==2 && ac149 && sta_channel==149;}
static inline int kl_qos_channel(void){return sta_channel==153 || kl_ac();}
static int kl_ac_offer(unsigned char *v,unsigned int room,unsigned int streams)
{
 unsigned char m=streams==2?0xf0:0xfc;
 const unsigned char ac[14]={191,12,0,0,0,0,m,255,0,0,m,255,0,0};
 if(!v || room<42 || streams<1 || streams>2 || kl_ht_add(v,room)!=28)return -1;
 v[2]|=2; /* HT 20/40 */
 if(streams==2)v[6]=255;
 memcpy(v+28,ac,sizeof(ac));
 return 42;
}
/* Require the actual association response, not cached scan metadata.
 * The negotiated operation and MCS map must fit the earlier offer. */
static int kl_ac_peer(const unsigned char *p,unsigned int n,unsigned int streams,
                      unsigned char *info,unsigned char *rates,unsigned char *alg)
{
 unsigned char ht[40]={0},ac[20]={0};
 unsigned int seen=0;
 if(!p || !info || !rates || !alg || !streams || streams>2 ||
    !kl_wmm_ap(p,n))return -1;
 while(n){
  unsigned int id,l;
  if(n<2 || p[1]>n-2)return -1;
  id=p[0];l=p[1];n-=l+2;p+=2;
  switch(id){
   case 45:
    if((seen&1) || l!=26 || !(p[0]&2) || p[3]!=255 || (streams==2 && p[4]!=255))return -1;
    ht[0]=1;ht[1]=p[2]&3;ht[2]=(p[2]>>2)&7;
    ht[4]=p[0]&14;ht[6]=255;ht[7]=streams==2?255:0;
    seen|=1;break;
   case 61:
    if((seen&2) || l!=22 || p[0]!=149 || (p[1]&7)!=5)return -1;
    ht[16]=149;ht[17]=5|((p[2]&3)<<4);ht[20]=p[6];
    seen|=2;break;
   case 191:
    if((seen&4) || l!=12 || !kl_two_nss(p+4) || !kl_two_nss(p+8))return -1;
    ac[0]=0x37;ac[1]=0x0f; /* 3895 */
    ac[8]=ac[10]=streams==2?0xf0:0xfc;ac[9]=ac[11]=255;
    ac[16]=1;seen|=4;break;
   case 192:
    if((seen&8) || l!=5 || p[0]!=1 || p[1]!=155 || p[2])return -1;
    if(p[3]!=252 && !(streams==2 && p[3]==240))return -1;
    if((p[3]&0xf0)!=0xf0 || p[4]!=255)return -1;
    ac[2]=p[3];ac[3]=p[4];ac[17]=1;ac[18]=155;
    seen|=8;break;
  }
  p+=l;
 }
 if(seen!=15)return -1;
 info[4]=info[5]=info[6]=rates[121]=6; /* WLAN_VHT_MODE */
 info[7]=info[8]=info[9]=2; /* WLAN_BW_CAP_80M */
 memcpy(rates+48,ac,20);memcpy(rates+68,ht,40);
 memcpy(alg+16,ac,20);memcpy(alg+36,ht,40);
 return 0;
}
/* Hi1105 hd_event.h mac_h2d_usr_info_stru (2001). Preserve negotiated
 * VHT80 capability in octet 7. Restrict the firmware rate algorithm to
 * a subset for local TX. Never alter RX tuning or the channel map. */
static inline int kl_txcap(unsigned char *info,unsigned int size,unsigned int limit)
{
 if(!info || size!=16 || limit>2 || info[0]!=1 || info[1] ||
    info[4]!=6 || info[5]!=6 || info[6]!=6 || info[7]!=2 ||
    info[8]>2 || info[9]>2 || info[11]!=3)return -1;
 info[8]=info[9]=limit;
 return 0;
}
#ifdef __KERNEL__
static unsigned int txbw=2,txbw_applied=2;
static unsigned char tx_info[16];
module_param(txbw,uint,0600);
module_param(txbw_applied,uint,0400);
MODULE_PARM_DESC(txbw,"149 station peer algorithm bandwidth ceiling (0=20, 1=40, 2=80 MHz)");
#endif
