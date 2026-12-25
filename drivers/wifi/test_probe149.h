#include "probe149.h"
static void test_direct(void)
{
 unsigned char p[536]={ [500]=1,[328]=149,[329]=1,[331]=20 },v[536],a[6]={2},s[33];
 unsigned int k;
 memset(s,65,sizeof(s));
 for(k=0;k<=33;k++){
  memcpy(v,p,536);assert((kl_direct149(v,8192,a,s,k,1)==0)==(k>0 && k<33));
  if(k && k<=32)assert(!memcmp(v+32,s,k) && !v[32+k] && v[320]==1 && v[9]==1);
 }
 assert(kl_direct149(p,8192,a,s,5,0)<0);
 assert(kl_direct149(p,8193,a,s,5,1)<0);
 a[0]=1;assert(kl_direct149(p,8192,a,s,5,1)<0);
 memset(a,255,6);assert(!kl_direct149(p,8192,a,s,5,1));
 assert(kl_direct149(p,8192,a,s,5,1)<0);
 puts("PASS only explicit single SSID single channel 149 active scan");
}
