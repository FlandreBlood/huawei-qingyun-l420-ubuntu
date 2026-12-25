/* SPDX-License-Identifier: GPL-2.0-only */
static void test_rf149(void)
{
 unsigned char b[96]={61,22,149,5,[24]=191,12,0,0,0,0,250,255,0,0,250,255,
   [38]=192,5,1,155,0,0,0,127,8,[54]=64,255,22,35,[79]=255,7,36};
 unsigned char t[176],vap[25],reg[73];
 unsigned int i,k,n=88;
 assert(kl_rf149_ap(b,n,149));
 for(i=0;i<n;i++)assert(!kl_rf149_ap(b,i,149));
 for(i=0;i<256;i++){
  assert(kl_rf149_ap(b,n,i)==(i==149));
  b[41]=i;assert(kl_rf149_ap(b,n,149)==(i==155));b[41]=155;
  b[30]=i;assert(kl_rf149_ap(b,n,149)==(i>=240 && (i&3)!=3 && (i&12)!=12));b[30]=250;
 }
 memcpy(t,b,n);memcpy(t+n,b,n);assert(!kl_rf149_ap(t,2*n,149));
 assert(!kl_rf149_ap(NULL,n,149));assert(!kl_rf149_ap(b,1531,149));
 puts("PASS ch149 HT/VHT/HE primary, offset, center, 2SS, duplicate and truncation guards");
 for(k=0;k<4;k++){
  rf149=k;sta_channel=149;
  memset(vap,0,25);memset(reg,0,73);
  vap[2]=1;vap[24]=170;reg[8]=149;reg[9]=1;reg[11]=20;reg[56]=2;reg[72]=170;
  if(k){
   assert(kl_rf149_apply(vap,NULL,24,k,0));assert(kl_rf149_apply(NULL,reg,72,k,0));
   assert(kl_rf149_apply(NULL,reg,71,k,1));assert(kl_rf149_apply(vap,NULL,23,k,1));
   sta_channel=153;assert(kl_rf149_apply(NULL,reg,72,k,1));sta_channel=149;
  }
  assert((kl_rf149_apply(vap,NULL,24,rf149,1)==0)==(k<=2));
  assert((kl_rf149_apply(NULL,reg,72,rf149,1)==0)==(k<=2));
  assert(vap[24]==170 && reg[72]==170);
  assert(vap[1]==(k==2?10:0) && vap[3]==(k==2?3:0) && reg[10]==vap[3]);
  assert(reg[71]==(k==1||k==2) && reg[54]==(k==2) && reg[55]==(k==2?3:0));
 }
 rf149=0;sta_channel=6;
 puts("PASS 2403 CFG101 and JOIN_SET_REG sizes, offsets, limits and baseline");
}
