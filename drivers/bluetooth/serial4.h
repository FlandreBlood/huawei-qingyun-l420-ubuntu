/* SPDX-License-Identifier: GPL-2.0-only */
/* UART4. Use pinctrl to own the exact KLVV uart4 group, no UART1.
 * Idle DT state retains function mux so save/restore pre-probe mux too. */
#include <linux/amba/bus.h>
#include <linux/pinctrl/consumer.h>
#include <linux/of_irq.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/unaligned.h>
#include "cali.h"
static bool fire_bt;
module_param(fire_bt,bool,0400);
static struct uart4_state {
 struct device *dev;
 void __iomem *u,*clk,*pad,*bank;
 struct pinctrl *pc;
 unsigned int irq,n,errors,service;
 bool region,armed,clk_on,mux,overflow;
 u8 bytes[16384];
} uart;
static int ps_stats(struct uart4_state *s);
#include "transport.h"
static irqreturn_t serial4_isr(int irq,void *ctx)
{
 struct uart4_state *s=ctx;
 void __iomem *u=s->u;
 u32 mis=readl(u+0x40);
 int i;
 if(!(mis&0x7d0))return IRQ_NONE;
 writel(mis&0x7c0,u+0x44);
 s->service++;
 for(i=0;i<256 && !(readl(u+0x18)&0x10);i++){
  u32 d=readl(u);
  if(d&0xf00)s->errors++;
  if(READ_ONCE(streaming)){serial_byte(d);continue;}
  if(s->n>=sizeof(s->bytes)){
   writel(0,u+0x38);s->overflow=true;
   break;
  }
  s->bytes[s->n]=(u8)d;
  smp_store_release(&s->n,s->n+1);
 }
 if(READ_ONCE(streaming))wake_up(&kl_rx_wait);
 else if(s->service>8192){writel(0,u+0x38);s->overflow=true;}
 return IRQ_HANDLED;
}
static int ps_stats(struct uart4_state *s)
{
 unsigned int i=0,n=0,report=0,bad=0;
 u8 dst[KL_BT_REPORT];
 struct kl_cali_rx r={};
 while(i+5<=s->n && n<1024){
  u8 *p=&s->bytes[i];
  u16 len=get_unaligned_le16(p+2);
  if(*p!=0x7e || len<5 || len>s->n-i || p[len-1]!=0x7e){
   bad++;i++;continue;
  }
  if(!p[1])pr_info("KL-PS frame=%u type=%02x size=%u sys=%d\n",n,p[1],len,
    (!p[1] && len==6)?p[4]:-1);
  if(p[1]==1 && len>=12 && p[4]==4 && p[5]==14 && p[6]+8==len){
   unsigned int op=get_unaligned_le16(p+8);
   pr_info("KL-HCI complete opcode=%04x status=%u bytes=%u\n",op,p[10],len);
   if(op==0x1001 && len==20 && !p[10])
    pr_info("KL-HCI version=%u revision=%u lmp=%u vendor=%u sub=%u\n",p[11],get_unaligned_le16(p+12),p[14],get_unaligned_le16(p+15),get_unaligned_le16(p+17));
  }
  if(p[1]==0x12 && len==KL_BT_REPORT+5){
   int j,ret=0;
   for(j=0;j<len && !ret;j++)ret=kl_cali_feed(&r,p[j],dst,sizeof(dst));
   if(ret==1)report++;
   else bad++;
  }
  n++;i+=len;
 }
 memzero_explicit(dst,sizeof(dst));kl_cali_cancel(&r);
 pr_info("KL-PS bytes=%u irq=%u frames=%u cali=%u bad=%u rest=%u errors=%u full=%u\n",
  s->n,s->service,n,report,bad,s->n-i,s->errors,s->overflow);
 return s->overflow?-ENOSPC:0;
}
static int serial4_end(struct uart4_state *s)
{
 int rc=0,i;
 void __iomem *u=s->u;
 if(s->armed){
  writel(0,u+0x38);readl(u+0x38);free_irq(s->irq,s);
  rc=ps_stats(s);
 }
 if(s->clk_on){
  writel(0,u+0x30);
  writel(0,u+0x2c);writel(0,u+0x24);writel(0,u+0x28);
  writel(0,u+0x2c);writel(0x92,u+0x34);writel(0,u+4);
  writel(0x7ff,u+0x44);writel(0x300,u+0x30);
  if(readl(u+0x30)!=0x300 || readl(u+0x24) || readl(u+0x28) ||
     readl(u+0x2c)||readl(u+0x38)||readl(u+0x34)!=0x92)rc=-EIO;
  writel(BIT(20),s->clk+0xac);
  if(readl(s->clk+0xac)!=0x2103)rc=-EIO;
 }
 if(s->mux){
  for(i=0;i<4;i++)writel(0,s->pad+0xc8+4*i);
  for(i=1;i<5;i++)writel(0x4a,s->pad+0x8c8+4*i);
  for(i=0;i<5;i++)
   if((i<4 && readl(s->pad+0xc8+4*i)) || readl(s->pad+0x8c8+4*i)!=0x4a)rc=-EIO;
 }
 if(!IS_ERR_OR_NULL(s->pc))pinctrl_put(s->pc);
 if(s->region)release_mem_region(0xfa041000,4096);
 if(s->bank)iounmap(s->bank);
 if(s->pad)iounmap(s->pad);
 if(s->u)iounmap(s->u);
 if(s->clk)iounmap(s->clk);
 if(s->dev){device_unlock(s->dev);put_device(s->dev);}
 pr_info("KL-PL011 restored=%u rc=%d\n",!rc,rc);
 memzero_explicit(s,sizeof(*s));
 return rc;
}
static int serial4_begin(struct uart4_state *s)
{
 struct device_node *np;
 struct resource r;
 struct pinctrl_state *state;
 struct irq_data *di;
 void __iomem *p,*u;
 const u32 live[]={0x4a,0x18,0x18,0x19,0x18};
 int i,rc;
 np=of_find_node_by_path("serial1");
 if(np){of_node_put(np);return -EBUSY;}
 np=of_find_node_by_path("serial4");
 if(!np)return -ENOENT;
 if(!of_device_is_compatible(np,"arm,pl011") || of_address_to_resource(np,0,&r) ||
    r.start!=0xfa041000 || resource_size(&r)!=4096){of_node_put(np);return -ENODEV;}
 rc=of_irq_get(np,0);
 if(rc<=0){of_node_put(np);return -ENODEV;}
 s->irq=rc;
 s->dev=bus_find_device_by_of_node(&amba_bustype,np);of_node_put(np);
 if(!s->dev)return -ENODEV;
 device_lock(s->dev);
 if(s->dev->driver)return -EBUSY;
 di=irq_get_irq_data(s->irq);
 if(!di || irqd_to_hwirq(di)!=109 || irq_get_trigger_type(s->irq)!=IRQ_TYPE_LEVEL_HIGH)
  return -ENXIO;
 if(!request_mem_region(r.start,4096,"kl-ps4"))return -EBUSY;
 s->region=true;
 p=s->clk=ioremap(0xfff05000,4096);u=s->u=ioremap(r.start,4096);
 s->bank=ioremap(0xfec1a000,4096);s->pad=ioremap(0xfed02000,4096);
 if(!p || !u || !s->bank || !s->pad)return -ENOMEM;
 if(!(readl(p+0x1c)&BIT(8)) || (readb(s->bank+0x400)&15) ||
    readl(p+0xac)!=0x2103 || (readl(p+0xb0)&0xf000)!=0x1000 ||
    !(readl(p+0x100)&1) || !(readl(p+0xf8)&BIT(10)) ||
    !(readl(p+0xf4)&BIT(11)) || (readl(p+0x28)&0x4800)!=0x4800 ||
    (readl(p+0x2c)&0x4800)!=0x4800 || (readl(p+0x80)&0x4800))return -EBUSY;
 if((readl(u+0xfe0)&255)!=0x11 || (readl(u+0xfe4)&255)!=0x10 ||
    (readl(u+0xfe8)&255)!=0x24 || readl(u+0x24) || readl(u+0x28) ||
    readl(u+0x2c) || readl(u+0x30)!=0x300 || readl(u+0x38) || readl(u+0x34)!=0x92 ||
    readl(u+0x48) || (readl(u+0x18)&0x98)!=0x90)return -EBUSY;
 for(i=0;i<5;i++)
  if((i<4 && readl(s->pad+0xc8+4*i)) || readl(s->pad+0x8c8+4*i)!=0x4a)return -EBUSY;
 s->pc=pinctrl_get(s->dev);
 if(IS_ERR(s->pc))return PTR_ERR(s->pc);
 state=pinctrl_lookup_state(s->pc,PINCTRL_STATE_DEFAULT);
 if(IS_ERR(state))return PTR_ERR(state);
 s->mux=true;
 rc=pinctrl_select_state(s->pc,state);
 if(rc)return rc;
 for(i=0;i<5;i++){
  u32 v=readl(s->pad+0x8c8+4*i);
  if((i<4 && readl(s->pad+0xc8+4*i)!=1) || v!=live[i]){
   pr_info("KL-PL011 unexpected pad=%d got=%x\n",i,v);
   return -EINVAL;
  }
 }
 s->clk_on=true;writel(BIT(20)|BIT(4),p+0xac);
 if(readl(p+0xac)!=0x2113)return -EIO;
 writel(0,u+0x30);writel(1,u+0x24);writel(0x13,u+0x28);writel(0x70,u+0x2c);
 writel(0x82,u+0x34);writel(0x7ff,u+0x44);
 rc=request_irq(s->irq,serial4_isr,IRQF_NO_THREAD,"kl-ps4",s);
 if(rc)return rc;
 s->armed=true;
 writel(0x7d0,u+0x38);writel(0xcf01,u+0x30);
 pr_info("KL-PL011 GIC=109 live=%x baud=8000000 FR=%x\n",readl(u+0x30),readl(u+0x18));
 return readl(u+0x30)==0xcf01 && readl(u+0x38)==0x7d0?0:-EIO;
}
