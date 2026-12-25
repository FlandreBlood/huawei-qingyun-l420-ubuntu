static void test_ac149(void)
{
 unsigned char b[99]={45,26,14,0,19,255,255,[28]=61,22,149,5,
    [52]=191,12,0,0,0,0,250,255,0,0,250,255,
    [66]=192,5,1,155,0,252,255,[73]=221,24,0,80,242,2,1,1,
    [83]=3,0x54,0,0,0x27,0x54,0,0,0x42,0x43,0,0,0x62,0x32,0,0};
 unsigned char peer[16],rates[124],alg[81],req[193],name[32]={65},ap[6]={2,1},sta[6]={2,2};
 unsigned int i,k;
 for(k=1;k<=2;k++){
  ac149=k;sta_channel=149;rf_selected=0;
  assert(!kl_ac() && !kl_qos_channel() && sta_assoc(req,ap,sta,name,32)<96);
  rf_selected=1;assert(!kl_ac());
  rf_selected=2;assert(kl_ac());
  for(i=1;i<=32;i++){
   int n;
   memset(req,0xa5,sizeof(req));
   n=sta_assoc(req,ap,sta,name,i);
   assert(n==89+(int)i && req[192]==0xa5 && req[64+n-9]==221);
   assert(req[64+n-23]==191 && req[64+n-23+6]==(k==1?252:240));
   assert(req[64+n-51]==45 && req[64+n-51+2]==14);
  }
  for(i=0;i<42;i++)assert(kl_ac_offer(req,i,k)<0);
  for(i=0;i<sizeof(b);i++)assert(kl_ac_peer(b,i,k,peer,rates,alg)<0);
  for(i=0;i<sizeof(b);i++){unsigned char saved=b[i];unsigned int j;for(j=0;j<256;j++){b[i]=j;kl_ac_peer(b,sizeof(b),k,peer,rates,alg);}b[i]=saved;}
  peer_mode(peer,rates);memset(alg,0,81);alg[80]=121;
  assert(!kl_ac_peer(b,sizeof(b),k,peer,rates,alg));
  assert(!memcmp(alg+16,rates+48,60) && alg[80]==121);
  assert(peer[4]==6 && peer[7]==2 && rates[121]==6 && rates[108]==8);
  assert(kl_txcap(peer,15,0) && kl_txcap(peer,16,3));
  for(i=0;i<3;i++){
   assert(!kl_txcap(peer,16,i));
   assert(peer[8]==i && peer[9]==i && peer[7]==2 && peer[11]==3);
  }
  peer[4]=0;assert(kl_txcap(peer,16,1));peer[4]=6;
  assert(rates[48+16]==1 && rates[68+16]==149);
  b[69]=154;assert(kl_ac_peer(b,99,k,peer,rates,alg)<0);b[69]=155;
  b[31]=3;assert(kl_ac_peer(b,99,k,peer,rates,alg)<0);b[31]=5;
  sta_channel=4;assert(!kl_ac() && !kl_qos_channel());
  assert(sta_assoc(req,ap,sta,name,32)<96);
 }
 ac149=0;rf_selected=0;sta_channel=6;
 {
  unsigned char s[4096];
  assert(station_frame(s,58,sta,1U<<13)==536);
  assert(kl_listen149(s+64,1U<<14,1)<0 && !kl_listen149(s+64,1U<<13,0));
  assert(!s[64+9] && !s[64+320] && s[64+19]==1 && s[64+502]+256*s[64+503]==960);
  assert(!kl_listen149(s+64,1U<<13,1) && s[64+330]==3 && !s[64+9] && !s[64+320]);
  assert(station_frame(s,58,sta,1U<<13)==536);
  s[64+324]=1;assert(kl_listen149(s+64,1U<<13,0)<0);
 }
 puts("PASS 149/155 VHT80 offer bounds and response truncation, WMM and MCS checks");
 puts("PASS KLVV VHT peer width, 1/2 SS, HT/VHT offsets, 2.4 GHz isolation");
}
