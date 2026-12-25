/* SPDX-License-Identifier: GPL-2.0-only */
static void test_band(void)
{
 unsigned int c,i,k,valid=0;
 unsigned char ap[]={2,0,1,2,3,4},sta[]={2,0,1,2,3,5};
 unsigned char frame[1561],info[16],rs[124],pair[104],q[161];
 struct kl_join_input in={.period=2,.interval=100,.ssid_len=1,.ssid={65},.bssid={2},.num_rates=1,.rates={12}};
 for(c=0;c<256;c++){
  int hi=c>=149;unsigned int idx=hi?13+(c-149)/4:c-1;
  sta_channel=c;
  assert(sta_valid(c)==((c>=1 && c<=13) || c==149 || c==153 || c==157 || c==161 || c==165));
  if(!sta_valid(c)){assert(sta_assoc(q,ap,sta,in.ssid,1)<0);continue;}
  valid++;
  assert(sta_ap_ok(ap,ap) && sta_ap_ok(ap,sta)==!hi);
  if(hi){
   unsigned char addr[6]={0};
   assert(!sta_ap_ok(addr,addr));
   addr[0]=1;assert(!sta_ap_ok(addr,addr));
   for(i=0;i<6;i++){
    memcpy(addr,ap,6);addr[i]^=2;assert(!sta_ap_ok(ap,addr));
   }
  }
  assert(sta_freq()==(hi?5000+c*5:2407+c*5));
  assert(sta_idx()==idx);
  in.channel=c;
  assert(!kl_build_join(pair,&in) && sta_pair_ok(pair));
  memset(frame,0xaa,25);
  assert((sta_refresh_vap(frame,pair)==0)==hi);
  if(hi){
   for(i=0;i<24;i++)assert(frame[i]==(i==2));
   assert(frame[24]==0xaa);
   for(i=16;i<20;i++){pair[i]^=1;assert(sta_refresh_vap(frame,pair)<0);pair[i]^=1;}
  }else assert(frame[0]==0xaa);
  memset(frame,0xaa,25);
  assert(kl_legacy_sync(frame,23,pair)<0 && kl_legacy_sync(frame,25,pair)<0);
  assert(kl_legacy_sync(NULL,24,pair)<0 && kl_legacy_sync(frame,24,NULL)<0);
  assert((kl_legacy_sync(frame,24,pair)==0)==(c==153));
  assert(frame[24]==0xaa);
  for(i=0;i<24;i++)assert(frame[i]==(c==153?0:0xaa));
  if(c==153)for(k=16;k<20;k++){pair[k]^=1;assert(kl_legacy_sync(frame,24,pair)<0);pair[k]^=1;}
  assert(station_frame(frame,57,sta,1u<<idx)==28);
  assert(frame[68]==1 && frame[69]==(hi?0:5) && frame[70]==hi && !frame[71]);
  if(hi){
   for(k=0;k<=10;k++){
    vap5=k;
    assert((station_frame(frame,57,sta,1u<<idx)==28)==(k==0 || k==5 || k==6));
    if(k==0 || k==5 || k==6)assert(frame[69]==k && frame[70]==1 && frame[71]==0);
   }
   vap5=0;
   start2g=1;
   assert(station_frame(frame,57,sta,1u<<idx)==28);
   assert(frame[69]==5 && !frame[70] && !frame[71]);
   start2g=0;
  }
  assert(station_frame(frame,58,sta,1u<<idx)==536);
  assert(!frame[64+320] && frame[64+500]==1 && frame[64+19]==1+hi);
  assert(!memcmp(frame+64+328,pair+16,4));
  assert(kl_target_scan(frame+64,1U<<idx,ap,in.ssid,0)<0);
  assert(kl_target_scan(frame+64,1U<<idx,ap,in.ssid,33)<0);
  assert(kl_target_scan(frame+64,3,ap,in.ssid,1)<0);
  assert((kl_target_scan(frame+64,1U<<idx,ap,in.ssid,1)==0)==hi);
  if(hi)assert(frame[73] && frame[384]==1 && !memcmp(frame+84,ap,6) &&
               frame[96]==65 && !frame[97] && frame[566]==150);
  long_listen=1;
  assert(station_frame(frame,58,sta,1u<<idx)==536);
  assert(frame[83]==1 && frame[566]+256*frame[567]==(hi?960:240));
  if(hi){
   assert(!kl_target_scan(frame+64,1U<<idx,ap,in.ssid,1));
   assert(frame[566]==150 && !frame[567] && frame[83]==1);
  }
  assert(station_frame(frame,58,sta,(1u<<idx)|1)==536);
  assert(frame[566]==240 && !frame[567]);
  long_listen=0;
  rateplan=1;
  peer_mode(info,rs);
  assert(rs[108]==(hi?3:12));
  if(hi)assert(rs[109]==12 && rs[110]==24 && rs[111]==48 && !rs[112]);
  for(i=1;i<=32;i++){
   unsigned char name[32]={65};
   int k=hi?3:8;
   memset(q,0xa4,sizeof(q));
   int n=sta_assoc(q,ap,sta,name,i);
   assert(n==(int)i+(hi?33:44) && envelope(q,160)==n && q[160]==0xa4);
   assert(q[71+i]==k && !memcmp(q+72+i,rs+109,k));
   assert(!memcmp(q+72+i+k,managed_rsn,sizeof(managed_rsn)));
  }
  rateplan=0;
  assert(join_wire(q,pair,9)==72 && join_wire(q,pair,10)==16);
  for(k=16;k<20;k++){
   pair[k]^=1;assert(join_wire(q,pair,9)<0 && join_wire(q,pair,10)<0);pair[k]^=1;
  }
  peer_mode(info,rs);
  assert(info[0]==1 && info[11]==3 && info[4]==(hi?0:3) && info[5]==info[4] && info[6]==info[4]);
  assert(rs[108]==(hi?8:12) && rs[121]==info[4] && !memcmp(rs+109,sta_rates(),rs[108]));
  for(i=109+rs[108];i<121;i++)assert(!rs[i]);
  for(i=1;i<=32;i++){
   unsigned char name[32]={65};int n;
   memset(q,0xad,sizeof(q));n=sta_assoc(q,ap,sta,name,i);
   assert(n==(int)i+(hi?38:44) && envelope(q,160)==n && q[160]==0xad);
   assert(q[64]==(hi?0x11:0x31) && q[70+i]==1 && q[71+i]==8);
   assert(!memcmp(q+72+i,sta_rates(),8));
   assert(!memcmp(q+80+i,managed_rsn,sizeof(managed_rsn)));
   if(hi)assert(q[64+n]==0);
   else assert(q[64+n-6]==50 && q[64+n-5]==4);
  }
 }
 assert(valid==18);sta_channel=6;
 puts("PASS reject null, multicast and six BSSID mismatches on each high-band channel");
 puts("PASS mandatory-only 5 GHz profile, matching host and firmware, 576 trials");
 puts("PASS 256 channel IDs; 18 allowed CN primaries, 576 associations, 72 mismatched JOIN/DTIM cases");
}
