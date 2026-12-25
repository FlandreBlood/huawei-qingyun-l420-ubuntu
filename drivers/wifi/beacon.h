/* SPDX-License-Identifier: GPL-2.0-only */
/* KLVV 2403 HCC control block +19, 36 bytes reserved for the MAC header.
 * The last 18 bytes of the body are device scan metadata, not IEs. */
struct kl_result {
 const unsigned char *hdr,*body;
 unsigned int channel,ielen;
 int signal;
};
static int kl_parse(struct kl_result *out,const unsigned char *cb,unsigned int ncb,
                    const unsigned char *payload,unsigned int len)
{
 const unsigned char *mac;
 unsigned int i=12,channel=0,last,ssid=0;
 int sig;
 if(ncb!=55 || (cb[3]&63)!=24 || len<32 || len>1560)return 1;
 mac=cb+19;
 if((mac[0]!=0x80 && mac[0]!=0x50) || (mac[1]&0x43) || (mac[16]&1) ||
    (!mac[16]&&!mac[17]&&!mac[18]&&!mac[19]&&!mac[20]&&!mac[21]))return 2;
 last=len-18;
 while(i<last){
  unsigned int l,id;
  if(last-i<2)return 3;
  id=payload[i];l=payload[i+1];i+=2;
  if(l>last-i)return 3;
  if(id==0 && (++ssid>1 || l>32))return 3;
  if((id==3 && l==1) || (id==61 && l>=1 && !channel))channel=payload[i];
  i+=l;
 }
 if(!ssid)return 3;
 if(!channel)channel=cb[7];
 if(!(channel>=1 && channel<=13) &&
    !(channel>=149 && channel<=165 && (channel-149)%4==0))return 4;
 sig=(signed char)payload[last];
 if(sig>=0 || sig< -120 || payload[last+1]!=255 || payload[last+2]!=255 || payload[last+3]!=255)return 5;
 out->hdr=mac;out->body=payload;out->channel=channel;out->ielen=last-12;out->signal=sig;
 return 0;
}
