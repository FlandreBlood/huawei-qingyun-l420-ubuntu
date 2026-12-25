#include "prime.h"
static void allframes(void)
{
 unsigned char pa[544]={0},p[1561];
 unsigned int i,j,m=0;
 for(i=0;i<sizeof(kl_matrix_data);i++)kl_matrix_data[i]=(i*17U+3U)%251;
 pa[542]=1;
 for(i=0;i<54;i++){
  int n;
  memset(p,0x55,sizeof(p));
  n=kal_frame(p,i,pa);
  assert(n>0 && n<=1496 && envelope(p,64+n)==n);
  assert(envelope(p,63+n)<0 && p[1]==i+1 && p[1560]==0x55);
  for(j=64+n;j<1560;j++)assert(p[j]==0);
  if(i>=8 && i<51){
   assert(p[61]==7 && p[62]==24 && !p[63]);
   assert(!memcmp(p+64,mt[parts[i-8][0]].ptr+parts[i-8][1],n));m+=n;
  }else if(i>=2){
   static const unsigned int ids[]={609,503,2009,247,606,607,605,605,608};
   assert(p[61]==1 && p[62]==2 && !p[63]);
   assert(p[64]+256*p[65]==ids[i>=51?i-45:i-2]);
   assert(p[66]+256*p[67]==n-4);
  }
 }
 assert(m==39632 && kal_frame(p,54,pa)<0 && kal_frame(p,51,NULL)<0);
 pa[542]=0;assert(kal_frame(p,52,pa)<0);
 assert(klcn_247[4]==4 && klcn_247[5]==3);
 for(i=0;i<4;i++){
  assert(klcn_247[12+16*i]==20 && klcn_247[14+16*i]==200 && !klcn_247[15+16*i]);
  if(i==1 || i==2)assert((klcn_247[10+16*i]&1) && klcn_247[9+16*i]<=5);
 }
 for(i=0;i<8;i++)assert(klcn_2009[3+4*i]==3);
 puts("PASS 54 ordered frames, all lengths, 43 matrix fragments, dynamic RF identity, CN and DFS limits");
}
