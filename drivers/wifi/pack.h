/* SPDX-License-Identifier: GPL-2.0-only */
/* Ethernet-II -> STA, WMM only on an explicitly negotiated 153 trial. Encrypt all non-control traffic
 * through the device. Local station only, never bridged/spoofed. */
static int managed_pack(unsigned char *p,const unsigned char *d,unsigned int n,
 const unsigned char *ap,const unsigned char *sta,int port)
{
 unsigned char *c=p+9,*h=p+28;
 int pae;
 if(n<15 || n>1514 || d[12]<6 || memcmp(sta,d+6,6))return -1;
 pae=d[12]==0x88 && d[13]==0x8e;
 if(!pae && !port)return -2;
 if(pae && memcmp(d,ap,6))return -3;
 memset(p,0,72);
 p[2]=1;p[6]=2;p[8]=16;
 c[0]=2;c[1]=2;c[2]=pae?1:31;c[3]=129;
 c[6]=24;c[7]=pae?0x37:0;c[9]=1;c[10]=pae?0x41:1;
 if(pae && !port)c[11]=8;
 h[0]=8;h[1]=pae && !port?1:0x41;
 if((wmm_trial && sta_channel==153) || kl_ac()){
  if(!pae){
   c[2]=kl_control_type(d,n);
   if(c[2]!=31){c[7]=0x37;c[10]|=0x40;}
  }
  if(retry_mode && !pae){
   /* Request firmware retry for unicast data. Use regular BE for ARP in mode 2. */
   if(retry_mode==2 && (c[2]==2 || c[2]==3)){c[7]=0;c[2]=31;}
   if(!(d[0]&1))c[10]|=0x40;
   /* Isolate TID=0 transmit queue without changing access category or
    * protocol. UP 0 and UP 3 both map to BE. */
   if(retry_mode==3 && c[2]==31)c[7]=3;
  }
  /* A/B test non-QoS MPDUs for ordinary data only, keep the
   * AP response parsing, controlled port and cipher policy intact. */
  if(wmm_ready && !(retry_mode==4 && c[2]==31)){
   h[0]=0x88;h[24]=c[7]&15;c[6]=26;
  }
 }
 memcpy(h+4,ap,6);memcpy(h+10,sta,6);memcpy(h+16,d,6);
 p[64]=p[65]=0xaa;p[66]=3;
 memcpy(p+70,d+12,n-12);n-=6;
 c[4]=n;c[5]=n>>8;p[3]=n<<4;p[4]=n>>4;
 return n;
}
