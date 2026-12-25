#include "rx_budget.h"
#include <assert.h>
#include <stdio.h>
#include <errno.h>
#include "lifetime.h"
static unsigned int failures_checked;
static void walk(struct kl_life prev,int depth)
{
 int i;
 if(depth==7)return;
 for(i=0;i<8;i++){
  int rc;
  struct kl_life l=prev;
  int ok=(i==0 && l.state==CLEAR) || (i==1 && l.state==ARMED) ||
    (i==3 && l.state==OWNED) || (i==5 && l.state==IN_WORK) ||
    (i==7 && (l.state==OWNED || l.state==QUIET));
  switch(i){
   case 0:rc=kl_arm(&l);break;
   case 1:case 2:rc=kl_attach(&l,i==1);break;
   case 3:case 4:rc=kl_enter(&l,i==3);break;
   case 5:case 6:rc=kl_finish(&l,i==5);break;
   default:rc=kl_detach(&l);
  }
  assert(ok==(rc==0));
  if(rc){assert(l.state==prev.state && l.add==prev.add && l.remove==prev.remove);failures_checked++;}
  assert(l.add<=1 && l.remove<=l.add);
  if(l.state==DETACHED)assert(l.add==l.remove && l.add==1);
  if(l.state==IN_WORK)assert(l.add==1 && !l.remove);
  walk(l,depth+1);
 }
}
static unsigned int initial=61;
#include "packet.h"
#include "ini.h"
#include "batch.h"
#include <string.h>
#include "checkframes.h"
#include "passive.h"
#include "beacon.h"
#define memzero_explicit(p,n) memset((p),0,(n))
#include "checkjoin.h"
#include "wire.h"
static void check_join(void)
{
 unsigned char hdr[24]={0},body[1560]={0};
 unsigned char good[]={0,3,65,66,67,5,4,1,3,0,0,1,2,0x82,0x84,50,2,0x8c,0xb0};
 struct kl_result f={.hdr=hdr,.body=body,.channel=6,.ielen=sizeof(good)};
 unsigned int i;
 hdr[16]=2;body[8]=100;
 memcpy(body+12,good,sizeof(good));
 assert(!kl_dry_join(&f));
 for(i=0;i<=sizeof(good);i++){
  f.ielen=i;assert((!kl_dry_join(&f))==(i==sizeof(good) || i==15));
 }
 for(i=0;i<256;i++){
  body[13]=i;assert((kl_dry_join(&f)==0)==(i==3));
 }
 body[13]=3;body[19]=3;assert(kl_dry_join(&f)==3);
 body[19]=1;body[14]=0;assert(kl_dry_join(&f)==2);
 body[14]=65;f.channel=153;assert(kl_dry_join(&f)==5);
 body[25]=12;body[26]=18;assert(!kl_dry_join(&f));
 f.ielen=1531;assert(kl_dry_join(&f)==1);
 /* Scan reports without TIM are valid only for 5 GHz Probe Responses. */
 memmove(body+17,body+23,8);f.ielen=sizeof(good)-6;
 hdr[0]=0x80;assert(kl_dry_join(&f)==3);
 hdr[0]=0x50;assert(!kl_dry_join(&f));
 f.channel=6;assert(kl_dry_join(&f)==3);
 f.channel=153;memcpy(body+12,good,sizeof(good));f.ielen=sizeof(good);
 body[25]=12;body[26]=18;body[19]=3;assert(kl_dry_join(&f)==3);
 body[19]=body[20]=0;assert(kl_dry_join(&f)==3);
 puts("PASS 5 GHz Probe Response without TIM, reject malformed TIM and missing beacon TIM");
 puts("PASS beacon TIM, rates, SSID, lengths, channel and JOIN dry run");
}
static void check_bss(void)
{
 unsigned char cb[55]={0},p[1560]={0};
 struct kl_result f;
 unsigned int i;
 cb[3]=24;cb[19]=128;cb[35]=2;cb[7]=6;
 p[12]=0;p[13]=0;p[14]=3;p[15]=1;p[16]=6;
 p[17]=200;p[18]=p[19]=p[20]=255;
 assert(kl_parse(&f,cb,55,p,35)==0 && f.ielen==5 && f.channel==6 && f.signal==-56);
 for(i=0;i<35;i++)assert(kl_parse(&f,cb,55,p,i)!=0);
 for(i=0;i<64;i++)assert((kl_parse(&f,cb,i,p,35)==0)==(i==55));
 for(i=2;i<256;i++){p[15]=i;assert(kl_parse(&f,cb,55,p,35)==3);}
 p[15]=1;p[16]=149;assert(kl_parse(&f,cb,55,p,35)==0 && f.channel==149);
 p[16]=14;assert(kl_parse(&f,cb,55,p,35)==4);
 p[16]=1;p[17]=42;assert(kl_parse(&f,cb,55,p,35)==5);
 cb[35]=1;assert(kl_parse(&f,cb,55,p,35)==2);
 puts("PASS KLVV split beacon header, truncated IEs, signal bounds, channel mask");
}
static void check_sta(void)
{
 unsigned char p[1561],mac[6]={2,4,6,8,10,12};
 unsigned int i,j,sum=0;
 for(i=0;i<30;i++){
  int sz=cal_step(i,i%15,1556);
  assert(sz==(i%15==14?1188:1556));sum+=sz;
  assert(cal_step(i,(i+1)%15,1556)<0 && cal_step(i,i%15,1555)<0);
 }
 assert(sum==45944 && cal_step(30,0,1556)<0);
 for(i=54;i<59;i++){
  int n;
  memset(p,0x55,sizeof(p));
  n=station_frame(p,i,mac,0x3ffff);
  assert(n>0 && envelope(p,n+64)==n && envelope(p,n+63)<0 && p[1560]==0x55);
  for(j=n+64;j<1560;j++)assert(!p[j]);
  if(i==56)assert(!memcmp(p+68,mac,6));
 }
 assert(p[61]==7 && p[62]==6 && p[63]==16 && !p[64+9] && !p[64+320] && p[64+500]==18);
 for(j=0;j<18;j++){
  unsigned int k=64+328+4*j;
  assert(p[k]==(j<13?j+1:149+(j-13)*4) && p[k+1]==(j>=13) && !p[k+2] && p[k+3]==(j<13?j:j+7));
 }
 for(j=64+400;j<64+500;j++)assert(!p[j]);
 for(j=64+508;j<64+536;j++)assert(!p[j]);
 assert(station_frame(p,61,mac,1)<0 && station_frame(p,53,mac,1)<0);
 assert(station_frame(p,59,mac,0)<0 && station_frame(p,60,mac,1U<<18)<0);
 for(i=1;i<262144;i++){
  unsigned int cursor=0;
  assert(station_frame(p,59+(i&1),mac,i)==536);
  assert(p[1]==60+(i&1) && !p[64+9] && !p[64+320] && p[1560]==0x55);
  for(j=0;j<18;j++)if(i&(1U<<j)){
   unsigned int k=64+328+4*cursor++;
   assert(p[k]==(j<13?j+1:149+4*(j-13)) && p[k+1]==(j>=13) && !p[k+2] && p[k+3]==(j<13?j:j+7));
  }
  assert(cursor==p[64+500] && p[64+502]+256*p[64+503]==(!(i&8191) && cursor>1?400:(cursor>5?120:240)));
  for(j=64+328+4*cursor;j<64+500;j++)assert(!p[j]);
 }
 puts("PASS 262143 passive channel sets, second and third requests");
 puts("PASS two calibration chains clipped to 45944 bytes, zero probe scan 1-13 and 149-165, callback cleared");
}
static void test_packets(void);
static void check_wire(void)
{
 unsigned char rsn[]={1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,2,0,0};
 unsigned char p[162],pair[104];
 struct kl_join_input in={.period=1,.interval=100,.channel=6,.num_rates=1,.rates={2},.ssid_len=1,.ssid={1},.bssid={2}};
 unsigned int i;
 for(i=0;i<=20;i++)assert(rsn_client(rsn,i)==(i==18||i==20));
 rsn[18]=64;assert(!rsn_client(rsn,20));rsn[18]=0;
 rsn[7]=255;assert(!rsn_client(rsn,20));rsn[7]=0;
 rsn[17]=1;assert(!rsn_client(rsn,20));
 memset(p,0xac,sizeof p);
 assert(!kl_build_join(pair,&in));
 assert(join_wire(p,pair,9)==72 && envelope(p,136)==72 && !memcmp(p+64,pair+8,72));
 assert(join_wire(p,pair,10)==16 && envelope(p,80)==16 && !memcmp(p+64,pair+88,16));
 pair[96]=1;assert(join_wire(p,pair,10)<0 && p[160]==0xac);
 puts("PASS target selector and HCC JOIN 72, DTIM 16");
}
#include "client.h"
#include "apnss.h"
#include "infra.h"
#include "pack.h"
static void open_test(void)
{
 unsigned char p[73]={0},sta[6]={2,3},ap[6]={2,1},*cb=p+9,*h=p+28;
 int i;
 {unsigned char q[161]={0},ssid[32]={1};q[160]=99;
  for(i=0;i<=33;i++){
   int n=sta_assoc(q,ap,sta,ssid,i);
   if(i==0 || i==33)assert(n<0);
   else assert(n==44+i && envelope(q,160)==n && !q[28] && q[13]==24+n && q[160]==99 && !memcmp(q+70,ssid,i));
  }
  puts("PASS assoc IE size, padding and length checks");
 }
 {unsigned char q[1573]={0},data[1514]={0};
  memcpy(data,ap,6);memcpy(data+6,sta,6);q[1572]=93;
  data[12]=8;assert(managed_pack(q,data,60,ap,sta,0)<0);
  for(i=15;i<=1514;i++){
   int n=managed_pack(q,data,i,ap,sta,1);
   assert(n==i-6 && envelope(q,n+64)==n && q[29]==0x41 && q[1572]==93);
  }
  data[12]=0x88;data[13]=0x8e;
  assert(managed_pack(q,data,110,ap,sta,0)==104 && q[29]==1);
  data[0]^=1;assert(managed_pack(q,data,110,ap,sta,0)<0);
  puts("PASS Ethernet 15..1514, port closed before CCMP, EAPOL restricted to selected AP");
 }
 p[72]=42;assert(sta_open(p,ap,sta)==6 && p[72]==42 && envelope(p,72)==6);
 cb[3]=24;memcpy(h+10,ap,6);memcpy(h+4,sta,6);p[66]=2;
 for(i=0;i<6;i++)assert(sta_response(ap,sta,cb,55,p+64,i)!=2);
 assert(sta_response(ap,sta,cb,55,p+64,6)==2);
 p[68]=1;assert(sta_response(ap,sta,cb,55,p+64,6)==3);
 h[4]^=1;assert(!sta_response(ap,sta,cb,55,p+64,6));
 assert(sta_response(ap,sta,cb,0,p+64,6)<0);
 assert(sta_open(p,sta,sta)<0);
 puts("PASS managed response length, refusal, address and status checks");
}
#include "stats.h"
static void check_stat(void)
{
 unsigned char data[64]={0xe3,1,60,0,1,0xcb,[8]=94,[12]=71,[24]=2,[28]=4,[32]=8,
  [42]=42,[43]=44,[44]=71,[45]=1,[48]=4,[52]=0,[54]=28,[55]=2,[60]=60};
 struct kl_report r={0};
 for(unsigned int i=0;i<=1600;i++)assert((kl_unpack_stat(&r,data,i)==0)==(i==64));
 assert(r.db==-53 && r.snr0==42 && r.snr1==44 && r.rx==94 && r.tx==71 && r.retries==2);
 assert(r.dropped==4 && r.failed==8 && r.beacons==327 && r.timeouts==4);
 assert(r.tx_rate==540 && r.rx_rate==60 && !r.flags);
 for(unsigned short a=0;;a++){
  data[36]=a&255;data[37]=a>>8;data[38]=a&255;data[39]=a>>8;
  assert(!kl_unpack_stat(&r,data,64));
  assert(r.noise==(a>=32768?a-65536:a) && r.chan_load==a);
  assert(r.snr0==42 && r.snr1==44 && r.beacons==327);
  if(a==65535)break;
 }
 puts("PASS raw chan_load and signed noise at every 16-bit value");
 for(int i=0;i<5;i++){data[i]^=1;assert(kl_unpack_stat(&r,data,64)<0);data[i]^=1;}
 puts("PASS KLVV station statistics header, lengths, offsets and signed dBm");
}
#include "test_ap.h"
#include "rf149.h"
#include "test_rf149.h"
#include "test_cal_health.h"
#include "test_probe149.h"
#include "test_ac.h"
#include "test_band.h"
#include "stock_scan.h"
static void test_stock(void)
{
 unsigned char buf[26];
 unsigned int mode,c,r,b,v,i,j;
 assert(stock_scan==0);
 {unsigned int q=0;
  for(i=0;i<40;i++)q=stock_quiet(q,934,934,934,7472,0,0xaaaa,0);
  assert(q==40);
  assert(!stock_quiet(q,934,935,935,7480,0,0xaaaa,0));
  assert(!stock_quiet(q,934,934,934,7480,0,0xaaaa,0));
  assert(!stock_quiet(q,934,934,933,7472,0,0xaaaa,0));
  assert(!stock_quiet(q,934,934,934,7472,8,0xaaa0,0));
  assert(!stock_quiet(q,934,934,934,7472,0,0xaaa0,0));
  assert(!stock_quiet(q,934,934,934,7472,8,0xaaaa,0));
  assert(!stock_quiet(q,934,934,934,7472,0,0xaaaa,1));
  assert(!stock_quiet(q,0x20000000,0x20000000,0x20000000,0,0,0xaaaa,0));
 }
 for(unsigned int ch=6;ch<=165;ch++)
  for(unsigned int mode=0;mode<=3;mode++)
   for(unsigned int phase=0;phase<7;phase++)
    for(unsigned int result=0;result<6;result++)
     for(unsigned int k=0;k<=5;k++)
      for(int active=0;active<2;active++)
       assert(stock_retry(mode,ch,phase,result,k,active)==
        (mode>0 && mode<3 && (ch>=149 && ch<=165 && !( (ch-149)%4 )) && phase==5 && result==0 && k<=3 && active));
 for(mode=0;mode<4;mode++)for(c=0;c<256;c++)for(r=0;r<2;r++)
  for(b=0;b<2;b++)for(v=0;v<=6;v++)
   assert(stock_ok(c,mode,r,b,v)==(!mode || (mode<3 && sta_valid(c) && r && !b && !v)));
 for(i=0;i<256;i++){
  memset(buf,0xad,sizeof(buf));
  assert((stock_rate(buf+1,24,i)==0)==(i<2));
  assert(buf[0]==0xad && buf[25]==0xad);
  if(i<2){
   assert(buf[1]==i && buf[2]==10 && buf[3]==1 && buf[4]==8);
   for(j=5;j<=24;j++)assert(buf[j]==0);
  }else for(j=1;j<=24;j++)assert(buf[j]==0xad);
  assert((stock_rate(buf+1,i,1)==0)==(i==24));
 }
 assert(stock_rate(NULL,24,0)<0);
 puts("PASS stock states and pre-scan VAP gate, lengths, flags, padding");
}
static void wmm_test(void)
{
 unsigned char e[]={221,24,0,0x50,0xf2,2,1,1,0,0,3,0xa4,0,0,39,0xa4,0,0,66,0x43,0,0,98,0x32,0,0};
 unsigned char sta[6]={2,1},ap[6]={2,2},s[32]={1},p[1573]={0},d[1514]={0};
 unsigned int i;
 for(i=0;i<26;i++)assert(!kl_wmm_ap(e,i));
 assert(kl_mgmt_size(122,24,122)==98 && kl_mgmt_size(122,24,98)==98);
 for(i=0;i<=65535;++i)assert((kl_mgmt_size(i,24,122)>=0)==(i==122 || i==146));
 assert(kl_mgmt_size(24,24,0)<0 && kl_mgmt_size(30,26,6)<0);
 assert(kl_wmm_ap(e,26)); e[10]|=16;assert(!kl_wmm_ap(e,26));e[10]=3;
 e[14]=7;assert(!kl_wmm_ap(e,26));
 puts("PASS bounded unique AP WMM AC parameters");
 sta_channel=153;wmm_trial=2;p[160]=67;
 assert(sta_assoc(p,ap,sta,s,32)==79 && p[160]==67 && p[134]==221);
 memcpy(d+6,sta,6);d[12]=8;d[14]=0x45;d[17]=28;d[23]=17;d[35]=68;d[37]=67;
 for(i=0;i<42;i++)assert(kl_control_type(d,i)==31);
 assert(kl_control_type(d,42)==0);d[20]=32;assert(kl_control_type(d,42)==31);
 d[13]=6;memcpy(d+14,"\0\1\10\0\6\4\0\1",8);assert(kl_control_type(d,42)==3);
 wmm_ready=1;assert(managed_pack(p,d,42,ap,sta,1)==36 && p[28]==136 && p[52]==7 && p[15]==26 && p[19]==65);
 p[29]=0x42;assert(kl_wmm_rx(p+28,26,1) && !kl_wmm_rx(p+28,24,1) && !kl_wmm_rx(p+28,26,0));
 p[52]=128;assert(!kl_wmm_rx(p+28,26,1));
 retry_mode=2;
 assert(managed_pack(p,d,42,ap,sta,1)==36 && p[11]==31 && p[52]==0);
 d[13]=0;assert(managed_pack(p,d,42,ap,sta,1)==36 && p[19]==65);
 retry_mode=3;assert(managed_pack(p,d,42,ap,sta,1)==36 && p[16]==3 && p[52]==3 && p[19]==65);
 retry_mode=4;
 for(i=15;i<=1514;i++){
  assert(managed_pack(p,d,i,ap,sta,0)==-2);
  assert(managed_pack(p,d,i,ap,sta,1)==(int)i-6 && p[28]==8 && p[29]==0x41 && p[15]==24 && p[11]==31);
 }
 d[13]=6;
 assert(managed_pack(p,d,42,ap,sta,1)==36 && p[28]==136 && p[52]==7 && p[15]==26 && p[19]==65);
 puts("PASS ch153 separate normal unicast, controlled port");
 retry_mode=0;
 sta_channel=6;assert(managed_pack(p,d,42,ap,sta,1)==36 && p[28]==8 && p[15]==24);
 wmm_ready=wmm_trial=0;
 puts("PASS ch153 QoS headers, VIP DHCP and ARP, ch6 legacy");
}
static void ba_test(void)
{
 unsigned char cb[58]={0},body[33]={3,0,55,3,16,4,8},*h=cb+19,p[74]={0};
 unsigned char sta[6]={2,1},ap[6]={2,2};
 int i;
 cb[3]=24;cb[4]=33;h[0]=0xd0;
 memcpy(h+4,sta,6);memcpy(h+10,ap,6);memcpy(h+16,ap,6);
 p[73]=41;
 for(i=0;i<65536;i++)assert(!!kl_ba_decline(p,ap,sta,cb,55,body,i)==(i==9 || i==33));
 for(i=0;i<16;i++){
  body[3]=3+4*i;
  assert(!!kl_ba_decline(p,ap,sta,cb,55,body,33)==(i<8));
  if(i<8)assert(p[69]==2+4*i && p[68]==0 && p[70]==16 && p[71]==4 && p[72]==8);
 }
 assert(p[73]==41 && p[64]==3 && p[65]==1 && p[66]==55 && p[67]==37 && p[28]==208 && p[13]==33);
 assert(!memcmp(p+32,ap,6) && !memcmp(p+38,sta,6) && !memcmp(p+44,ap,6));
 body[3]=3;
 for(i=4;i<22;i++){h[i]^=1;assert(!kl_ba_decline(p,ap,sta,cb,55,body,9));h[i]^=1;}
 for(i=0;i<55;i++)assert(!kl_ba_decline(p,ap,sta,cb,i,body,9));
 h[1]=64;assert(!kl_ba_decline(p,ap,sta,cb,55,body,9));
 h[1]=0;body[1]=1;assert(!kl_ba_decline(p,ap,sta,cb,55,body,9));
 puts("PASS ADDBA decline on matching current peer only, lengths, no aggregation");
}
#include "selection.h"
static void choose_test(void)
{
 struct kl_ap a[AP_LIMIT]={};
 unsigned char name[]={1,2},one[6]={2,1},two[6]={2,2},miss[6]={2,3};
 for(int i=0;i<2;i++){
  a[i].join.ssid_len=2;memcpy(a[i].join.ssid,name,2);
  a[i].seen=99;memcpy(a[i].join.bssid,i?two:one,6);
  a[i].join.channel=i?149:4;a[i].signal=i?-40:-32;
 }
 assert(kl_pick(a,name,2,NULL,NULL,0,100,4)==0);
 assert(kl_pick(a,name,2,NULL,two,0,100,4)==1);
 assert(kl_pick(a,name,2,two,one,0,100,4)==1);
 assert(kl_pick(a,name,2,two,one,4,100,4)==-1);
 assert(kl_pick(a,name,2,miss,NULL,0,100,4)==-1);
 assert(kl_pick(a,name,2,NULL,NULL,0,104,4)==-1);
 assert(kl_pick(a,name,33,NULL,NULL,0,100,4)==-1);
 a[0].join.channel=149;
 a[1].signal=-70;
 assert(kl_pick(a,name,2,NULL,two,149,100,4)==0);
 assert(kl_pick(a,name,2,two,one,149,100,4)==1);
 a[1].signal=-38;
 assert(kl_pick(a,name,2,NULL,two,149,100,4)==1);
 a[1].seen=95;
 assert(kl_pick(a,name,2,NULL,two,149,100,4)==0);
 a[1].seen=99;
 puts("PASS 149 strong peer, close hint, expiry and fixed BSSID precedence");
 a[1].join.channel=52;
 assert(kl_pick(a,name,2,two,NULL,0,100,4)==-1);
 puts("PASS AP selection same name, hint, fixed, expiry and invalid channel");
}
int main(void)
{
 {
  unsigned int n, slices=0, step=0, base=271002;
  for(n=1;n<=250;n++){
   unsigned int rx=271002+n;
   ++step;
   if(kl_rx_slice(1,step,0,0xaaa0,62962,62962,base,rx-1,rx,rx)){
    slices++;step=0;base=rx;
   }
  }
  assert(slices==31 && step==2);
  for(n=0;n<65536;n++)
   assert(kl_rx_slice(1,8,0,n,2,2,1,8,9,9)==(n==0xaaa0));
  assert(!kl_rx_slice(1,250,0,0xaaa0,1,2,1,8,9,9));
  assert(!kl_rx_slice(0,250,0,0xaaa0,2,2,1,8,9,9));
  assert(!kl_rx_slice(1,250,0,0xaaa0,2,2,1,9,9,9));
  assert(!kl_rx_slice(1,250,0,0xaaa0,2,2,1,8,9,8));
  assert(!kl_rx_slice(1,250,128,0xaaa0,2,2,1,8,9,9));
  assert(!kl_rx_slice(1,250,0,0xaaa0,2,2,1,8,41,41));
  assert(!kl_rx_slice(1,7,0,0xaaa0,2,2,1,8,9,9));
  assert(!kl_rx_slice(1,8,0,0xaaa0,2,2,1,7,8,8));
  puts("PASS bounded complete RX only, timeout and partial checks retained");
 }

 choose_test();
 {
  unsigned char buf[1560],m[6]={2,1,1,1,1,1},*v=buf+64;
  assert(station_frame(buf,58,m,0x3ffff)==536);
  assert(kl_background(v,535)<0 && !kl_background(v,536));
  assert(v[324]==1 && v[325]==2 && v[326]==110 && v[504]==1);
  assert(!v[320] && !v[9] && v[500]==18 && v[502]==48 && !v[503]);
  assert(kl_background(v,536)<0);
  puts("PASS passive background STA scan and return-to-home fields");
 }
 {
  unsigned int a[]={0x000fac06u,0x000fac02u};
  unsigned char b[sizeof(managed_rsn)];
  memcpy(b,managed_rsn,sizeof(b));
  assert(kl_psk_offer(a,2,b) && kl_psk_offer(a+1,1,b));
  assert(!kl_psk_offer(a,1,b) && !kl_psk_offer(a,0,b));
  b[20]=64;assert(!kl_psk_offer(a,2,b));
  b[20]=0;b[19]=6;assert(!kl_psk_offer(a,2,b));
  b[19]=2;b[1]=19;assert(!kl_psk_offer(a,2,b));
  puts("PASS PSK candidate list and selected RSN restrictions");
 }
 ba_test();
 unsigned int phase;
 wmm_test();
 {
  unsigned char b[52]={[0]=45,[1]=26,[5]=255,[28]=61,[29]=22,[30]=153},h[42]={0};
  unsigned char p[193]={0},ap[6]={2},sta[6]={4},s[32]={0};
  for(unsigned int i=0;i<52;i++)assert(!kl_ht_params(h,b,i));
  h[40]=22;assert(kl_ht_params(h,b,52) && h[0] && h[6]==255 && h[16]==153 && h[40]==22);
  b[30]=6;assert(!kl_ht_params(h,b,52));b[30]=153;
  b[5]=0;assert(!kl_ht_params(h,b,52));
  for(unsigned int i=0;i<28;i++)assert(kl_ht_add(h,i)<0);
  p[192]=41;sta_channel=153;ht20=1;wmm_trial=2;
  for(unsigned int i=1;i<=32;i++){
   int n=sta_assoc(p,ap,sta,s,i);
   assert(n==75+i && p[64+38+i]==45 && p[64+66+i]==221 && p[192]==41 && envelope(p,n+64)==n);
  }
  sta_channel=6;ht20=0;wmm_trial=0;
  puts("PASS 153 HT20 single stream: truncated inputs, cap, primary, MCS, assoc bounds");
 }
 test_stock();
 for(phase=0;phase<=7;phase++){
  assert(kl_policy_action(1,0,phase,0)==(phase==0 || phase==6));
  assert(!kl_policy_action(1,1,phase,0) && !kl_policy_action(1,0,phase,1));
  assert(!kl_policy_action(0,0,phase,0));
 }
 {unsigned char packet[7]={0};
  for(unsigned int mode=0;mode<260;mode++){
   assert((kl_chain_cmd(mode,packet+1)==0)==(mode>0 && mode<4));
   if(mode>0 && mode<4){
    assert(packet[1]==2 && !packet[2] && !packet[3] && packet[4]==mode && packet[5]==16);
   }
   assert(!packet[0] && !packet[6]);
  }
 }
 puts("PASS Hi1105 software chain request and bounds");
 assert(kl_poll_due(119,120,4) && !kl_poll_due(120,120,4));
 assert(!kl_poll_due(0,121,0) && !kl_poll_due(1,2,5));
 puts("PASS power policy, one-way activation and bounded polling");
 check_stat();test_ac149();test_calsum();test_direct();test_rf149();test_ap();test_band();open_test();allframes();check_wire();check_sta();check_bss();check_join();
 test_packets();
 walk((struct kl_life){0},0);
 printf("PASS PCI lifetime, 2097152 sequences, %u invalid transitions rejected\n",failures_checked);
}
static void test_packets(void)
{
 unsigned int n,i,j;
 unsigned char buf[417],board[517];
 for(i=0;i<=513;i++)for(j=0;j<=513;j++)
  assert(capacity(i,j)==(i<=0x00ffffff && j<=i && i<=j+32));
 assert(capacity(0xffffff,0xffffe0) && !capacity(0x1000000,0xffffff));
 assert(!capacity(0xffffff,0xffffde));
 memset(board,0,sizeof(board));
 board[2]=1;board[6]=board[7]=4;board[3]=128;board[66]=4;
 assert(notice(board,72)==8 && notice(board,71)<0);
 for(i=0;i<256;i++){
  board[66]=i;assert((notice(board,72)==8)==(i==4));
 }
 board[66]=4;board[8]=1;assert(notice(board,72)<0);
 board[0]=0x10;assert(notice(board,72)==8);
 puts("PASS streaming window, D2H sync payload guards, diagnostics");
 memset(board,0x5a,sizeof(board));
 assert(hmac_board(board)==452 && sizeof(board_609)==448 && board[516]==0x5a);
 assert(envelope(board,516)==452 && envelope(board,515)<0);
 assert(board[0]==0 && board[1]==3 && board[2]==56);
 for(i=5;i<61;i++)assert(!board[i]);
 assert(board[61]==1 && board[62]==2 && !board[63]);
 assert(board[64]+256*board[65]==609 && board[66]+256*board[67]==448);
 assert(!memcmp(board+68,board_609,sizeof(board_609)));
 puts("PASS 609 448-byte HMAC frame and boundary");
 for(i=0;i<65536;i++)assert(data_status(i)==((i&0xfe53)==0));
 assert(data_status(0x108) && !data_status(0x208) && !data_status(0x408));
 assert(batch_count(30,30,0)==30 && batch_count(30,30,2)==30 && batch_count(30,30,3)==-1);
 assert(batch_count(~0u-1,2,0)==-1 && batch_count(2,2,~0u)==-1);
 for(i=0;i<35;i++)for(j=0;j<68;j++)for(n=0;n<68;n++){
  int expected=(j%2||n%2||!((j+n)/2)||i+(j+n)/2>32)?-1:(int)((j+n)/2);
  assert(batch_count(j,n,i)==expected);
 }
 memset(buf,0,sizeof(buf));
 assert(envelope(buf,64)==0);
 buf[0]=0x65;assert(envelope(buf,128)<0);
 buf[0]=0x10;buf[4]=4;assert(envelope(buf,128)==64);
 buf[3]=4;assert(envelope(buf,128)<0);
 puts("PASS dual FIFO batch sizes, invalid descriptors and HCC envelope");
 for(i=0;i<2;i++){
  unsigned int size;
  memset(buf,0x5a,sizeof(buf));
  size=hcc_ini(buf,i);
  assert(buf[416]==0x5a && size==(i?151:350));
  assert(buf[0]==(i?0x41:0x43) && buf[1]==i+1 && buf[2]==59);
  assert(((buf[4]<<4)|(buf[3]>>4))==size && !(buf[3]&15));
  for(j=5;j<64;j++)assert(buf[j]==0);
  assert(!memcmp(buf+64,i?cfg_ini:cfg_priv,size));
  for(j=64+size;j<416;j++)assert(buf[j]==0);
 }
 puts("PASS HCC config payload, lengths, tails, guards, order");
 for(n=1;n<=260;n++){
  unsigned int fifo[128]={};
  unsigned char p[128]={};
  for(i=0;i<32;i++)fifo[i]=i;
  for(i=0;i<n+2;i++){
   unsigned int k=tx_index(i,n);
   assert(k==(!i?0:i==n+1?2:1));
   assert(tx_offset(i)==16*(i%64));
   encode(p,i,n);
   assert(p[1]==((i+1+initial)%256));
   if(!i)continue;
   assert(fifo[(i-1)%128]==rx_index(i-1));
   if(i<=n)fifo[rx_offset((i+31)*8)/8]=rx_index(i-1);
   assert(decode_one(p,128,i-1,n)==(i<=n?1:2));
   assert(decode_one(p,127,i-1,n)<0);
   if(i<=n){
    assert(decode_one(p,128,i,n)<0);
    if(i>32)assert(decode_one(p,128,i-33,n)<0);
    for(j=64;j<128;j++){
     p[j]^=1;
     assert(decode_one(p,128,i-1,n)<0);
     p[j]^=1;
    }
   }
   for(j=0;j<i && j<32;j++){
    unsigned int last=last_rx(j,i);
    assert(last<i && last+32>=i && last%32==j);
   }
  }
 }
 puts("PASS HCC N=1..260 cursor, recycle, stale/corrupt, stop and 8-bit sequence rollover");
}
