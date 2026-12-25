static void test_ap(void)
{
 unsigned char b[]={191,12,0,0,0,0,0xfa,255,0,0,0xfa,255,0,0,
                    192,5,1,155,0,0,0,127,8,0,0,0,0,0,0,0,0x40};
 unsigned char both[2*sizeof(b)],out[25],pair[104]={0};
 unsigned int i,c;
 unsigned char m[2];
 for(i=0;i<65536;i++){
  m[0]=i;m[1]=i>>8;
  assert(kl_two_nss(m)==(i>=0xfff0 && i%4!=3 && ((i/4)%4)!=3));
 }
 assert(kl_ap_two(b,sizeof(b),153));
 for(i=0;i<sizeof(b);i++)assert(!kl_ap_two(b,i,153));
 for(c=0;c<256;c++)assert(kl_ap_two(b,sizeof(b),c)==(c==153));
 memcpy(both,b,sizeof(b));memcpy(both+sizeof(b),b,sizeof(b));
 assert(!kl_ap_two(both,sizeof(both),153));
 for(i=0;i<sizeof(b);i++){
  unsigned char a=b[i];
  if(i==6 || i==10 || i==17 || i==30 || i==1 || i==15 || i==22){
   b[i]=255;if(i==30)b[i]=0;
   assert(!kl_ap_two(b,sizeof(b),153));
   b[i]=a;
  }
 }
 sta_channel=153;
 pair[16]=153;pair[17]=1;pair[19]=21;pair[64]=2;
 for(c=0;c<=2;c++){
  pair[79]=!!c;memset(out,0xaa,25);
  assert(!kl_ap_sync(out,24,pair,c));
  for(i=0;i<24;i++)assert(out[i]==(i==10 && c==2));
  assert(out[24]==0xaa);
  pair[79]^=1;assert(kl_ap_sync(out,24,pair,c)<0);
 }
 assert(kl_ap_sync(out,24,pair,3)<0);
 sta_channel=6;
 puts("PASS VHT IE bounds, 65536 NSS maps, opmode and AP/STA separation");
}
