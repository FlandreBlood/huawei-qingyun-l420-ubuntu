/* SPDX-License-Identifier: GPL-2.0-only */
/* Build host records on the stack and discard them. Never enqueue.
 * The selected AP and HT capabilities are intentionally not negotiated. */
#include "../join/prepare.h"
static int kl_beacon_params(struct kl_join_input *in,const struct kl_result *f)
{
 unsigned int i=0,j,ssid=0,tim=0;
 const unsigned char *ie=f->body+12;
 if(f->ielen>1530)return 1;
 in->channel=f->channel;
 in->interval=f->body[8]+256*f->body[9];
 for(j=0;j<6;j++)in->bssid[j]=f->hdr[j+16];
 while(i<f->ielen){
  unsigned int id,l;
  if(f->ielen-i<2)return 1;
  id=ie[i++];l=ie[i++];
  if(l>f->ielen-i)return 1;
  if(id==0){
   if(++ssid>1 || l>32)return 1;
   for(j=0;j<l;j++)in->ssid[j]=ie[i+j];
   in->ssid_len=l;
  }else if(id==5){
   if(++tim>1 || l<4)return 1;
   in->count=ie[i];in->period=ie[i+1];
  }else if(id==1 || id==50){
   for(j=0;j<l;j++){
    unsigned int k;
    unsigned char r=ie[i+j]&127;
    if(!r || r>=126)continue;
    for(k=0;k<in->num_rates && in->rates[k]!=r;k++){}
    if(k<in->num_rates)continue;
    if(k>=12)return 1;
    in->rates[in->num_rates++]=r;
   }
  }
  i+=l;
 }
 for(j=0;j<in->ssid_len;j++)if(!in->ssid[j])return 2;
 if(!in->ssid_len)return 2;
 if(!tim && f->channel>=149 && f->hdr[0]==0x50)in->probe=1;
 else if(!tim || !in->period || in->count>=in->period)return 3;
 if(!in->num_rates)return 4;
 return 0;
}
static int kl_dry_join(const struct kl_result *f)
{
 struct kl_join_input in={0};
 unsigned char pair[104]={0};
 int why=kl_beacon_params(&in,f);
 if(!why && kl_build_join(pair,&in))why=5;
 if(!why && (pair[0]!=7 || pair[1]!=9 || pair[2]!=80 || pair[81]!=10 ||
    pair[82]!=24 || pair[16]!=f->channel || pair[88]!=in.period || pair[92]!=in.count ||
    memcmp(pair+8,pair+96,6) || memcmp(pair+28,in.ssid,in.ssid_len)))why=6;
 memzero_explicit(pair,sizeof(pair));
 memzero_explicit(&in,sizeof(in));
 return why;
}
