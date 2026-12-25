/* SPDX-License-Identifier: GPL-2.0-only */
/* V100 only. Hold the WLAN wake line as during enumeration. Check all
 * queue shapes from a fresh cold boot before touching consumer pointers. */
static atomic_t falling=ATOMIC_INIT(0);
static DECLARE_COMPLETION(w_ack);
static int w_gpio(void);
/* KLVV has an inverter on the Wi-Fi wake line only. Propagate read errors. */
static int w_active(void)
{
 int raw=w_gpio();
 return raw<0?raw:!raw;
}
#include "stage_rx.h"
#include "host_ready.h"
#include "watch.h"
#include "flight.h"
static int w_console(struct wi *w,void __iomem *r)
{
 const u32 base[]={0x20038328,0x20038728,0x20062720,0x20038ba8,0x20038b28};
 const u32 len[]={1024,1024,2048,128,128},item[]={8,16,16,4,4};
 void __iomem *in=r+96,*out=r+128,*rx,*tx;
 u32 id;
 int i,flight;
 if(!w_up(w) || readl(w->pci+0x2e4)!=0x20038168 ||
    r!=w_ram(w,0x200381b8,160))return -EPROTO;
 for(i=0;i<5;i++){
  void __iomem *q=r+i*32;
  if(readl(q+8) || readl(q+12)!=(i==3?4:0) || readl(q+16)!=len[i] ||
     readl(q+20)!=(item[i]|(ilog2(item[i])<<16)) ||
     readl(q+24)!=base[i] || readl(q+28))return -EPROTO;
 }
 rx=w_ram(w,base[3],128);tx=w_ram(w,base[4],128);
 if(!rx || !tx || !w_up(w))return -ENOLINK;
 id=readl(rx);
 pr_info("KL-GPIO ready edges=%d\n",atomic_read(&falling));
 pr_info("KL-MSG ready id=%u level=%d\n",id,w_gpio());
 if(watch_edma(w,"initial"))return -EIO;
 if(id!=0 || readl(in+12)!=4 || readl(in+8))return -EPROTO;
 writel(4,in+8);
 if(readl(in+8)!=4)return -EIO;
 msleep(12);
 if(!w_up(w))return -ENOLINK;
 pr_info("KL-MSG ready consumed rd=%x wr=%x wake=%d\n",readl(in+8),readl(in+12),w_gpio());
 if(boot_wifi<4)return 0;
 {int rv=rx_shadow(w,r);if(rv)return rv;}
 if(watch_edma(w,"posted"))return -EIO;
 if(readl(out+24)!=base[4] || readl(in+24)!=base[3])return -EPROTO;
 {int rc=host_ready(w,in,out,rx,tx);if(rc)return rc;}
 {
  u32 rd;
  msleep(25);
  if(!w_up(w))return -ENOLINK;
  if(watch_edma(w,"ready"))return -EIO;
  rd=readl(r+8);
  pr_info("KL-D2H after_ready wr=%u rd=%u consumed=%u BME=0\n",readl(r+12),rd,rd/8);
  if(readl(r+12)!=256 || rd>256 || rd%8)return -EPROTO;
 }
 i=atomic_read(&falling);
 flight=exchange(w,r);
 pr_info("KL-FLIGHT before=%d after=%d rc=%d\n",i,atomic_read(&falling),flight);
 if(!w_up(w))return -ENOLINK;
 if(w_active()!=0 || readl(in+12)!=(w->h->burst->ready_again?12:8) || readl(in+12)!=readl(in+8) || readl(out+8)!=4 || readl(out+12)!=4 ||
    readl(out+24)!=base[4] || readl(in+24)!=base[3])return -EBUSY;
 /* wlan_pm_poweroff_cmd_hi1105 + oal_pcie_trigger_message, KLVV 2403.
  * This is only a WLAN device command. Never power down the host. */
 reinit_completion(&w_ack);
 i=atomic_read(&falling);
 writel(4,tx+4);
 if(readl(tx+4)!=4 || !w_up(w))return -EIO;
 writel(8,out+12);
 if(readl(out+12)!=8 || !w_up(w))return -EIO;
 writel(BIT(4),w->pci+0x2d4);
 {
  unsigned long ack=wait_for_completion_timeout(&w_ack,msecs_to_jiffies(1000));
  if(!w_up(w))return -ENOLINK;
  pr_info("KL-GPIO completion=%u before=%d after=%d\n",!!ack,i,atomic_read(&falling));
  if(watch_edma(w,"off"))return -EIO;
  pr_info("KL-MSG wlan_off sent=4 consumed=%u wake=%d raw=%d\n",readl(out+8),w_active(),w_gpio());
  return ack && atomic_read(&falling)==i+1 && readl(out+8)==8 && w_active()==1 ? flight:-ETIMEDOUT;
 }
}
