// SPDX-License-Identifier: GPL-2.0
#include <linux/platform_device.h>
#include <linux/module.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/io.h>
#include <linux/dma-mapping.h>
#include <linux/iopoll.h>
#include "handoff.h"
static bool usb, host, pcie, recover;
module_param(recover, bool, 0400);
module_param(usb, bool, 0400);
module_param(host, bool, 0400);
module_param(pcie, bool, 0400);
static void __iomem *map_checked(const char *compat, u32 addr)
{
 struct device_node *np = of_find_compatible_node(NULL,NULL,compat);
 struct resource res;
 int err;
 if (!np) return NULL;
 err = of_address_to_resource(np,0,&res);
 of_node_put(np);
 if (err || res.start != addr || resource_size(&res) != 0x1000) return NULL;
 return ioremap(addr,0x1000);
}
#include "rc0.inc"
static void rc0(u32 idle)
{
 void __iomem *b=map_checked("hisilicon,clk-cs-extreme-hsdt-crg",0xf80c0000);
 struct device_node *np;
 struct resource r;
 u32 gate, reset, pll, state;
 if (!b) return;
 gate=readl(b+0x1c);reset=readl(b+0x68);pll=readl(b+0x204);
 iounmap(b);
 pr_info("L420-RC0 gates=%08x reset=%08x pll=%08x sc_lock=%d fn_lock=%d\n",gate,reset,pll,!!(pll&1),!!(pll&16));
 if ((idle&BIT(10)) || (gate&0x38)!=0x38 || (reset&0x380) || !(pll&0x11)) {
  pr_info("L420-RC0 APB skipped: power, clocks or reset\n");
  return;
 }
 np=of_find_node_by_path("/pcie_kport_rc@0xec000000");
 if (!np) return;
 if (of_device_is_compatible(np,"pcie-kport,rc") &&
     of_property_match_string(np,"reg-names","apb")==1 &&
     !of_address_to_resource(np,1,&r) && r.start==0xf8084000 && resource_size(&r)==4096) {
  b=ioremap(r.start,4096);
  if (b) {
   state=readl(b+0x400);
   pr_info("L420-RC0 state0=%08x link_bits=%d tcu_gate=%d tcu_rst=%d\n",
    state,(state&0x8020)==0x8020,!!(gate&BIT(10)),!!(reset&BIT(3)));
   iounmap(b);
   check_rc0(np,state);
  }
 }
 of_node_put(np);
}
static bool phywake;
module_param(phywake,bool,0400);
static void usb_host(u32 idle)
{
 struct device_node *np;
 struct platform_device *old,*pdev;
 struct resource r, res[2]={};
 void __iomem *b=map_checked("hisilicon,clk-cs-extreme-hsdt1-crg",0xf8481000);
 u32 rst,gate, id,ctl,sts,cap,op,misc;
 int irq,ret;
 u32 cmd,u2,u3;
 struct platform_device_info info={.name="xhci-hcd",.id=PLATFORM_DEVID_AUTO,.dma_mask=DMA_BIT_MASK(64)};
 if (!b) return;
 rst=readl(b+0x28);gate=readl(b+0xc);iounmap(b);
 pr_info("L420-USB hsdt1=%08x rst=%08x idle=%d\n",gate,rst,!!(idle&BIT(6)));
 if ((idle&BIT(6)) || (rst&0x60) || !gate || gate==~0U) return;
 np=of_find_compatible_node(NULL,NULL,"hisilicon,usb-misc-ctrl");
 if (!np) return;
 if (of_address_to_resource(np,0,&r) || r.start!=0xf8688000 || resource_size(&r)!=0x8000) goto out;
 of_node_put(np);
 b=ioremap(r.start,0x1000);
 if (!b) return;
 misc=readl(b+0xa0);iounmap(b);
 pr_info("L420-USB CFGA0=%08x reset_n=%d\n",misc,!!(misc&BIT(8)));
 if (misc==~0U || !(misc&BIT(8))) return;
 np=of_find_node_by_path("/hisi_usb/dwc3@f8600000");
 if (!np) return;
 old=of_find_device_by_node(np);
 if (old) {put_device(&old->dev); goto out;}
 if (!of_device_is_available(np) || !of_device_is_compatible(np,"snps,dwc3") ||
     of_property_match_string(np,"dr_mode","host")!=0 ||
     of_find_property(np,"iommus",NULL) || of_find_property(np->parent,"iommus",NULL) ||
     of_address_to_resource(np,0,&r) || r.start!=0xf8600000 || resource_size(&r)!=0x80000) goto out;
 b=ioremap(r.start,0x10000);
 if (!b) goto out;
 id=readl(b+0xc120)>>16;ctl=readl(b+0xc110);sts=readl(b+0xc118);
 pr_info("L420-USB id=%04x gctl=%08x gsts=%08x\n",id,ctl,sts);
 if ((id!=0x5533 && id!=0x3331 && id!=0x3332) || ((ctl>>12)&3)!=1 || (sts&3)!=1 || (ctl&BIT(11))) goto unmap;
 cap=readl(b);op=cap&255;
 if (op<0x20 || op>0x80 || op%4 || cap>>16<0x100 || cap>>16>0x120) goto unmap;
 sts=readl(b+op+4);
 pr_info("L420-USB xhci cap=%08x status=%08x\n",cap,sts);
 cmd=readl(b+op);
 pr_info("L420-USB cmd=%08x decision=%d\n",cmd,handoff(sts,cmd,recover));
 u2=readl(b+0xc200);u3=readl(b+0xc2c0);
 pr_info("L420-USB u2=%08x u3=%08x hcs1=%08x ports=%08x,%08x\n",u2,u3,readl(b+4),readl(b+op+0x400),readl(b+op+0x410));
 if (readl(b+0xc120)!=0x33313130 || readl(b+4)!=0x02000140 ||
     u2==~0U || u3==~0U || ((u2|u3)&BIT(31))) goto unmap;
 if (!host || handoff(sts,cmd,recover)==STOP) goto unmap;
 if (handoff(sts,cmd,recover)==RESET) {
  pr_info("L420-USB halted HCE: HCRST start\n");
  if (phywake) {
   /* Same pre-init SUSPHY ordering as upstream dwc3/core.c. */
   writel(u3 & ~BIT(17),b+0xc2c0);
   writel(u2 & ~BIT(6),b+0xc200);
   usleep_range(1000,1500);
   pr_info("L420-USB awake u2=%08x u3=%08x\n",readl(b+0xc200),readl(b+0xc2c0));
  }
  writel(cmd|BIT(1),b+op);
  usleep_range(1000,1500);
  ret=readl_poll_timeout(b+op,cmd,!(cmd&BIT(1)),100,1000000);
  if (!ret)
   ret=readl_poll_timeout(b+op+4,sts,!(sts&BIT(11)),100,1000000);
  pr_info("L420-USB HCRST rc=%d cmd=%08x status=%08x\n",ret,cmd,sts);
  if (!ret && phywake && (u2&BIT(6)))
   writel(readl(b+0xc200)|BIT(6),b+0xc200);
  if (ret || handoff(sts,cmd,0)!=REGISTER) goto unmap;
 }
 iounmap(b);
 irq=of_irq_get(np,0);
 pr_info("L420-USB irq=%d\n",irq);
 if (irq<=0) goto out;
 res[0].flags=IORESOURCE_MEM;res[0].start=r.start;res[0].end=r.start+0x7fff;
 res[1].flags=IORESOURCE_IRQ;res[1].start=res[1].end=irq;
 info.res=res;info.num_res=2;
 pdev=platform_device_register_full(&info);
 if (!IS_ERR(pdev)) pr_info("L420-USB bound=%d\n",device_is_bound(&pdev->dev));
 pr_info("L420-USB xhci platform rc=%d irq=%d\n",PTR_ERR_OR_ZERO(pdev),irq);
 goto out;
unmap:
 iounmap(b);
out:
 of_node_put(np);
}
static int __init start(void)
{
 u32 board,ack,idle;
 void __iomem *b;
 if (!of_machine_is_compatible("hisilicon,baltimore") ||
     of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93) {
  pr_info("L420-BUS skipped: other board\n");return -ENODEV;
 }
 b=map_checked("hisilicon,pmctrl",0xfff01000);
 if (!b) return -ENODEV;
 ack=readl(b+0x384);idle=readl(b+0x388);iounmap(b);
 pr_info("L420-BUS noc ack=%08x idle=%08x\n",ack,idle);
 if (pcie) rc0(ack|idle);
 if (usb) usb_host(ack|idle);
 return 0;
}
module_init(start);
MODULE_DESCRIPTION("L420 guarded RC0 observation and firmware USB host handoff");
MODULE_LICENSE("GPL");
