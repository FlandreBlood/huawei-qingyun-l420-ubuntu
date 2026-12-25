// SPDX-License-Identifier: GPL-2.0-only
/* Qingyun L420 May Kport RC0. Demonstrate the isolated TCU3 gate and
 * restore it while TCU3 remains reset. Never write PCI config or NIC.
 * No SMMU accesses, SMCCC, POR, DMA or change to the live RC1 link. */
#include <linux/module.h>
#include <linux/dmi.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/pci.h>
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/of_address.h>
#include <linux/utsname.h>
#include "gate.h"

static bool pulse;
module_param(pulse,bool,0400);
static bool resource_is(struct device_node *n,int idx,phys_addr_t start,size_t size)
{
 struct resource r;
 return !of_address_to_resource(n,idx,&r) && r.start==start && resource_size(&r)==size;
}

static int probe_clock(void)
{
 void __iomem *crg=NULL,*ctrl=NULL,*root=NULL,*cfg=NULL,*rtl=NULL,*hs=NULL,*atu=NULL;
 int rc=-ENOMEM;
 u32 v;
 struct kl_rc0_sample s;
 crg=ioremap(0xf80c0000,4096);
 if(!crg)goto out;
 rc=-EBUSY;
 if(!kl_gate_state(readl(crg+0x18),readl(crg+0x1c),readl(crg+0x68),0) ||
    readl(crg+0x204)!=0x4b)goto out;
 ctrl=ioremap(0xf8084000,4096);
 if(!ctrl || readl(ctrl+0x400)!=0x8028)goto out;
 root=ioremap(0xec000000,4096);
 hs=ioremap(0xf80c1000,4096);
 atu=ioremap(0xec300000,4096);
 if(!root || !hs || !atu || readl(root)!=0x36a019e5 || readl(root+0x18)!=0x10100 ||
    readl(root+0x20)!=0xeb40ea40 || readl(root+0x80)!=0x20110000 ||
    readl(atu)!=0 || readl(atu+4)!=0x80000000 || readl(atu+8)!=0xea400000 ||
    readl(atu+12) || readl(atu+16)!=0xeb3fffff || readl(atu+20)!=0xea400000 ||
    readl(atu+24) || readl(atu+0x200)!=4 || readl(atu+0x204)!=0x80000000 ||
    readl(atu+0x208)!=0xea000000 || readl(atu+0x20c) || readl(atu+0x210)!=0xea00ffff ||
    readl(atu+0x214) || readl(atu+0x218) || readl(ctrl+0x400)!=0x8028)goto out;
 cfg=ioremap(0xea000000,4096);
 if(!cfg || readl(cfg)!=0x816810ec || readl(cfg+8)!=0x02000016 ||
    readl(cfg+0x18)!=0xea404004 || readl(cfg+0x1c) || readw(cfg+4)!=7 ||
    readb(cfg+0x40)!=PCI_CAP_ID_PM || readw(cfg+0x44)!=8 ||
    readb(cfg+0x70)!=PCI_CAP_ID_EXP || readl(ctrl+0x400)!=0x8028)goto out;
 rtl=ioremap(0xea404000,4096);
 if(!rtl)goto out;
 s=(struct kl_rc0_sample){
  .gate=readl(crg+0x1c),.request=readl(crg+0x18),.reset=readl(crg+0x68),
  .pll=readl(crg+0x204),.link=readl(ctrl+0x400),.root=readl(root),
  .device=readl(cfg),.command=readw(cfg+4),.devsta=readw(cfg+0x7a),
  .pm=readw(cfg+0x44),.bar=readl(cfg+0x18),.chip=readb(rtl+0x37),
  .txcfg=readl(rtl+0x40),.aw=readl(hs+0x604),.ar=readl(hs+0x608)
 };
 if(!kl_cold(&s))goto out;
 pr_info("KL-RC0 KLVV RTL8168h XID=%x TxRx=off pending=0 TCU3 reset=1 pulse=%u\n",
         (s.txcfg>>20)&0xfcf,pulse);
 rc=0;
 if(!pulse)goto out;
 /* PEREN1/PERDIS1 are single bit set/clear aliases for the MAY HSDT CRG.
  * Never write an entire status word. No logging while temporarily on. */
 if(!kl_gate_state(readl(crg+0x18),readl(crg+0x1c),readl(crg+0x68),0)){
  rc=-EBUSY;goto out;
 }
 writel(BIT(10),crg+0x10);
 rc=readl_poll_timeout_atomic(crg+0x1c,v,v&BIT(10),5,1000);
 if(!kl_gate_state(readl(crg+0x18),v,readl(crg+0x68),1))rc=-EIO;
 writel(BIT(10),crg+0x14);
 if(readl_poll_timeout_atomic(crg+0x1c,v,!(v&BIT(10)),5,1000) ||
    !kl_gate_state(readl(crg+0x18),v,readl(crg+0x68),0))rc=-EIO;
 pr_info("KL-RC0 TCU3 clock pulse rc=%d restored=%x reset=%x\n",rc,v,readl(crg+0x68));
out:
 if(rtl)iounmap(rtl);
 if(cfg)iounmap(cfg);
 if(atu)iounmap(atu);
 if(hs)iounmap(hs);
 if(root)iounmap(root);
 if(ctrl)iounmap(ctrl);
 if(crg)iounmap(crg);
 return rc;
}
static int __init kl_init(void)
{
 struct device_node *n,*c;
 struct platform_device *rc,*tcu;
 struct of_phandle_args a;
 u32 id;
 int ret=-ENODEV;
 if(strcmp(init_uts_ns.name.release,"6.18.68-l420-rc21") ||
    !dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
    of_property_read_u32(of_root,"board_id",&id) || id!=0x233d93 ||
    pci_find_bus(0,0))return -ENODEV;
 n=of_find_node_by_path("/pcie_kport_rc@0xec000000");
 c=of_find_compatible_node(NULL,NULL,"hisilicon,clk-cs-extreme-hsdt-crg");
 if(!n || !c || !resource_is(c,0,0xf80c0000,4096) ||
    !of_device_is_compatible(n,"pcie-kport,rc") ||
    !resource_is(n,0,0xec000000,0x400000) || !resource_is(n,1,0xf8084000,4096) ||
    !resource_is(n,3,0xea000000,0x2000) || !resource_is(n,4,0xf80c1000,4096) ||
    of_parse_phandle_with_args(n,"iommus","#iommu-cells",0,&a))goto nodes;
 if(a.args_count!=2 || a.args[0]!=14 || a.args[1] ||
    of_property_read_u32(a.np,"smmuid",&id) || id!=3 ||
    !resource_is(a.np,0,0xf8100000,0x60000))goto args;
 rc=of_find_device_by_node(n);
 tcu=of_find_device_by_node(a.np);
 if(rc && tcu && device_trylock(&rc->dev)){
  if(device_trylock(&tcu->dev)){
   if(!rc->dev.driver && !tcu->dev.driver && !pci_find_bus(0,0))
    ret=probe_clock();
   device_unlock(&tcu->dev);
  }
  device_unlock(&rc->dev);
 }
 if(rc)put_device(&rc->dev);
 if(tcu)put_device(&tcu->dev);
args:
 of_node_put(a.np);
nodes:
 of_node_put(c);
 of_node_put(n);
 return ret;
}
static void __exit kl_exit(void) {}
module_init(kl_init);
module_exit(kl_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KLVV RC0 handoff and isolated clock test");
