/* SPDX-License-Identifier: GPL-2.0-only */
/* ch153 only, one spatial stream, long GI 20 MHz. Do not open BA
 * sessions, transmit aggregates or advertise LDPC/STBC/SGI. */
#ifndef KL_HT20
#define KL_HT20
static unsigned int ht20;
#ifdef __KERNEL__
module_param(ht20,uint,0400);
#endif
static inline int kl_ht_params(unsigned char *a,const unsigned char *p,unsigned int n)
{
 unsigned int mask=0;
 unsigned char temp[40]={0};
 if(!p || n>1530)return 0;
 while(n){
  unsigned int id,l;
  if(n<2 || p[1]>n-2)return 0;
  id=p[0];l=p[1];p+=2;n-=2;
  if(id==45){
   if((mask&1) || l!=26 || p[3]!=255)return 0;
   mask|=1;
   temp[0]=1;temp[1]=p[2]&3;temp[2]=(p[2]>>2)&7;
   temp[4]=p[0]&12;temp[6]=255;
  }else if(id==61){
   if((mask&2) || l!=22 || p[0]!=153)return 0;
   mask|=2;
   temp[16]=153;temp[17]=(p[2]&3)<<4;
   temp[20]=p[6];
  }
  p+=l;n-=l;
 }
 if(mask!=3)return 0;
 if(a)memcpy(a,temp,sizeof(temp));
 return 1;
}
static inline int kl_ht_add(unsigned char *p,unsigned int space)
{
 if(space<28)return -1;
 memset(p,0,28);p[0]=45;p[1]=26;p[2]=12;
 p[4]=7<<2; /* 8K AMPDU exponent 0, longest MPDU spacing */
 p[5]=255;p[17]=1; /* RX MCS 0..7, TX equal */
 return 28;
}
#endif
