/* SPDX-License-Identifier: GPL-2.0-only */
#include "clock.h"
/* V100 WLAN-only, OEM wifi_cfg. All controls are 16-bit. Boot and read
 * control queues and publish RX slots. Host DMA gated until exchange.
 * Do not overwrite the running image. Only touch agreed control rings. */
static unsigned int boot_wifi;
module_param(boot_wifi,uint,0400);
static void __iomem *w_ram(struct wi *w,u32 addr,u32 n)
{
 if(!addr || !n || !IS_ALIGNED(addr,4) || n>0x1000)return NULL;
 if(addr>=0x20018000 && addr<=0x20080000-n)
  return w->h->itcm+w->d.offset+(addr-0x20018000);
 if(addr>=0x60000000 && addr<=0x60100000-n)
  return w->h->itcm+w->r.offset+(addr-0x60000000);
 if(addr>=0x40000 && addr<=0xc0000-n)return w->h->itcm+addr;
 return NULL;
}
#include "console.h"
static int w_mailbox(struct wi *w)
{
 u32 addr=0,ring,word;
 int i;
 void __iomem *s,*r;
 for(i=0;i<120;i++){
  msleep(10);
  if(!w_up(w))return -ENOLINK;
  addr=readl(w->pci+0x2e4);
  if(addr)break;
 }
 pr_info("KL-BOOT wait=%d sel=%x share=%x BME=0\n",i,readw(w->aon+0x204),addr);
 if(!addr)return -ETIMEDOUT;
 s=w_ram(w,addr,12);
 if(!s || !w_up(w))return -ERANGE;
 ring=readl(s);
 pr_info("KL-BOOT rings=%x write_llt=%x read_llt=%x\n",ring,readl(s+4),readl(s+8));
 r=w_ram(w,ring,160);
 if(!r)return -ERANGE;
 for(i=0;i<5;i++){
  void __iomem *q=r+i*32;
  if(!w_up(w))return -ENOLINK;
  word=readl(q+20);
  pr_info("KL-Q %d rd=%u wr=%u size=%u item=%u shift=%u base=%x:%x\n",i,readl(q+8),readl(q+12),
    readl(q+16),word&0xffff,word>>16,readl(q+28),readl(q+24));
 }
 if(boot_wifi>=3)return w_console(w,r);
 return w_up(w) && readl(w->pci+0x2e4)==addr && readl(s)==ring ? 0:-EIO;
}
static int w_go(struct wi *w)
{
 int i,j;
 u32 *data[]={payload,dtcm_file};
 const u32 len[]={524136,EX_LEN};
 void __iomem *dst[]={w->h->itcm+0x40000,w->h->itcm+0xc0000+EX_OFFSET};
 if(loan->online() || !w_up(w))return -ESHUTDOWN;
 pr_info("KL-COEX pre B=%x wait=%x sel=%x CLDO=%x\n",readw(w->aon+0x94),readw(w->aon+0xe04),readw(w->aon+0x204),readw(w->aon+0x2120));
 if(stage_len!=524136 || boot_wifi>4 || !payload || !dtcm_file ||
    memchr_inv((u8 *)payload+0x77fc0,0,sizeof(dcxo)) || !w_up(w) ||
    readw(w->aon+0x204)!=0x5353 ||
    readw(w->aon+0x94)!=1 || readw(w->aon+0xe04)!=0 || readl(w->pci+0x2e4))return -EINVAL;
 /* On a warm restart with BT still running the previous WLAN shutdown
  * leaves CLDO0 at b700. Follow this board's hash-checked wifi_cfg first
  * WRITEM (u16) instead of assuming a cold rail. No user-set voltages. */
 if(readw(w->aon+0x2120)==0xb700){
  if(!w_up(w) || loan->online() || readw(w->aon+0x94)!=1 ||
     readw(w->aon+0xe04) || readw(w->aon+0x204)!=0x5353 ||
     readw(w->aon+0x2120)!=0xb700)return -EBUSY;
  writew(0x7700,w->aon+0x2120);
  if(readw(w->aon+0x2120)!=0x7700)return -EIO;
  usleep_range(1000,1400);
  pr_info("KL-COEX wifi_cfg WRITEM16 CLDO0 warm restart verified\n");
 }
 if(!w_up(w)||loan->online()||readw(w->aon+0x2120)!=0x7700)return -EBUSY;
 for(i=0;i<2;i++){
  for(j=0;j<len[i]/4;j++){
   if(!(j&255) && !w_up(w))return -ENOLINK;
   writel(data[i][j],dst[i]+4*j);
  }
 }
 for(i=0;i<2;i++)for(j=0;j<len[i]/4;j++){
  if(!(j&255) && !w_up(w))return -ENOLINK;
  if(readl(dst[i]+4*j)!=data[i][j])return -EBADMSG;
 }
 if(!w_up(w))return -ENOLINK;
 for(i=0;i<ARRAY_SIZE(dcxo);i++)writel(dcxo[i],w->h->itcm+0xb7fc0+4*i);
 for(i=0;i<ARRAY_SIZE(dcxo);i++)if(readl(w->h->itcm+0xb7fc0+4*i)!=dcxo[i])return -EBADMSG;
 pr_info("KL-BOOT OEM WLAN code=524136 data=415696 clock=56 mode=%u verified\n",boot_wifi);
 if(boot_wifi==1)return 0;
 if(!w_up(w) || readw(w->aon+0x204)!=0x5353 || readl(w->pci+0x2e4))return -EIO;
 writew(0xffff,w->aon+0x22a8);
 readw(w->aon+0x22a8);
 if(!w_up(w))return -ENOLINK;
 writew(0x7070,w->aon+0x204);
 return w_mailbox(w);
}
