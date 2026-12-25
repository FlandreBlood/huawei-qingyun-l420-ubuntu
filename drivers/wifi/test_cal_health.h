#include "cal_health.h"
static void test_calsum(void){
 struct kl_calsum a={0};
 unsigned char data[22972]={0};
 unsigned int i;
 assert(kl_cal_part(&a,data,15,1556)<0 && kl_cal_part(&a,data,14,1556)<0);
 for(i=0;i<16;i++){data[1716+i*708]=1;data[1716+i*708+707]=1;}
 for(i=0;i<10;i++)data[13044+i*216+215]=1;
 data[21068]=9;data[21071]=0x80;data[22748]=12;data[22968]=15;
 for(i=0;i<15;i++)assert(!kl_cal_part(&a,data+i*1556,i,i==14?1188:1556));
 assert(a.fem==0x80000009U && a.fail==12 && a.invalid==15);
 assert(a.rx5==0xffff && a.iq5==0xffff && a.iq20==0x3ff);
 memset(data,0,sizeof(data));
 for(i=0;i<15;i++)assert(!kl_cal_part(&a,data+i*1556,i,i==14?1188:1556));
 assert(!(a.fem|a.fail|a.invalid|a.rx5|a.iq5|a.iq20));
 puts("PASS Hi1105 22972-byte calibration split, status, presence only and reset");
}
