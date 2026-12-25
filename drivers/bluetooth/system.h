/* SPDX-License-Identifier: GPL-2.0-only */
static int uart4_send(const u8 *p,unsigned int n)
{
 void __iomem *u=uart.u;
 u32 v;
 unsigned int i;
 if(!uart.armed || !n || n>16 || b_wake()!=1 || READ_ONCE(uart.overflow) ||
    readl(u+0x30)!=0xcf01 || readl_poll_timeout(u+0x18,v,(v&0xa9)==0x81,50,20000))return -EAGAIN;
 for(i=0;i<n;i++){
  if(readl_poll_timeout_atomic(u+0x18,v,!(v&0x20),1,30))return -EIO;
  writel(p[i],u);
 }
 return readl_poll_timeout(u+0x18,v,(v&0x88)==0x80,10,10000);
}
static int sys4(u8 id)
{
 u8 pkt[]={0x7e,0,6,0,id,0x7e};
 int ret;
 if(id!=0 && id!=1 && id!=15 && id!=16)return -EINVAL;
 ret=uart4_send(pkt,6);
 pr_info("KL-PS tx=%u rc=%d bytes=%u\n",id,ret,READ_ONCE(uart.n));
 return ret;
}
/* PS envelope contains H4. Never send a command before a complete BT_INIT. */
static int hci_queries(unsigned int off,bool cold)
{
 static const u16 ops[]={0x0c03,0x1001,0x1003,0x1005,0x1009};
 u8 cmd[]={0x7e,1,9,0,1,0,0,0,0x7e};
 unsigned int ok=0,t;
 if(!cold){put_unaligned_le16(ops[0],cmd+5);if(uart4_send(cmd,sizeof(cmd)))return -EIO;ok=1;}
 for(t=0;t<250;t++){
  unsigned int lim=smp_load_acquire(&uart.n);
  if(READ_ONCE(uart.errors) || READ_ONCE(uart.overflow) || lim>sizeof(uart.bytes))return -EIO;
  while(off+5<=lim){
   const u8 *b=uart.bytes+off;
   unsigned int len=get_unaligned_le16(b+2);
   if(b[0]!=0x7e || len<5 || len>4096)return -EPROTO;
   if(len>lim-off)break;
   if(b[len-1]!=0x7e)return -EBADMSG;
   off+=len;
   if(ok==0){
    if(len!=6 || b[1]!=0 || b[4]!=1)continue;
   }else{
    if(len<12 || b[1]!=1 || b[4]!=4 || b[5]!=14)continue;
    if(b[6]+8!=len || get_unaligned_le16(b+8)!=ops[ok-1] || b[10])return -EPROTO;
    if(ok==ARRAY_SIZE(ops))return 0;
   }
   put_unaligned_le16(ops[ok],cmd+5);
   if(uart4_send(cmd,sizeof(cmd)))return -EIO;
   ok++;
  }
  usleep_range(2000,2500);
 }
 return -ETIMEDOUT;
}
#include "handoff.h"
