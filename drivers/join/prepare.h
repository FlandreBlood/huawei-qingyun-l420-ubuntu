/* SPDX-License-Identifier: GPL-2.0-only */
/* Hi1105 on KLVV. Prepare the two *host* FRW events with zeroed storage.
 * Offline only: no hardware submission, encryption, association or TX.
 * This model is for one legacy 20 MHz STA. Exclude HE/MBSSID/roaming.
 * Never retain a beacon pointer after the caller returns its DMA buffer. */
struct kl_join_input {
 unsigned char channel,period,count,nss,ssid_len,num_rates,probe;
 unsigned short interval;
 unsigned char bssid[6],ssid[32],rates[12];
};
static int kl_build_join(unsigned char *pair,const struct kl_join_input *in)
{
 static const unsigned char rates[12]={2,4,11,22,12,18,24,36,48,72,96,108};
 unsigned char *join,*dt;
 unsigned int i,j,hi,any=0;
 if(!in || !pair)return -1;
 for(i=0;i<104;i++)pair[i]=0;
 /* Hi1105 mac_get_dtim_{cnt,period} return zero for absent TIM in
  * Probe Response. Never apply that exception to an ordinary beacon. */
 if(in->probe>1 || (in->probe && in->channel<149))return -2;
 if((in->period ? in->count>=in->period : (!in->probe || in->count)) || !in->interval ||
    in->ssid_len<1 || in->ssid_len>32 || in->num_rates<1 || in->num_rates>12 ||
    in->bssid[0]&1 || in->nss>1)return -2;
 hi=in->channel>=149;
 if(hi ? (in->channel>165 || (in->channel-149)%4) : (!in->channel || in->channel>13))return -3;
 for(i=0;i<6;i++)any|=in->bssid[i];
 if(!any)return -4;
 join=pair+8;dt=pair+88;
 for(i=0;i<in->num_rates;i++){
  unsigned int kind,idx;
  for(j=0;j<12;j++)if((in->rates[i]&127)==rates[j])break;
  if(j>=12)continue;
  kind=j>=4;idx=kind?j-4:j;
  if(!(join[56]&(1U<<kind)) || join[57+kind]>idx)join[57+kind]=idx;
  join[56]|=1U<<kind;
 }
 if(!join[56] || (hi && join[56]!=2))return -5;
 pair[0]=7;pair[1]=9;pair[2]=80;pair[4]=pair[7]=1;
 pair[80]=7;pair[81]=10;pair[82]=24;pair[84]=pair[87]=1;
 for(i=0;i<6;i++)join[i]=dt[8+i]=in->bssid[i];
 join[6]=in->interval;join[7]=in->interval>>8;
 join[8]=in->channel;join[9]=hi;
 join[11]=hi ? 20+(in->channel-149)/4 : in->channel-1;
 join[16]=1;
 for(i=0;i<in->ssid_len;i++)join[20+i]=in->ssid[i];
 join[71]=in->nss;
 dt[0]=in->period;dt[4]=in->count;dt[14]=1;
 return 0;
}
