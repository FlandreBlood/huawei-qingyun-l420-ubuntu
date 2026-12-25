// SPDX-License-Identifier: GPL-2.0-only
/* RC0 host domain. Endpoint Bus Master stays off throughout. */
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

#include "power.h"
#include "provider.h"
static bool resource_is(struct device_node *n,int idx,phys_addr_t start,size_t size)
{
 struct resource r;
 return !of_address_to_resource(n,idx,&r) && r.start==start && resource_size(&r)==size;
}

static int probe_clock(void)
{
 void __iomem *crg=NULL,*ctrl=NULL,*root=NULL,*cfg=NULL,*rtl=NULL,*hs=NULL,*atu=NULL;
 int rc=-ENOMEM;
 struct stage x={};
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
 atu=ioremap(0xec300000,8192);
 if(!root || !hs || !atu || readl(root)!=0x36a019e5 || readl(root+0x18)!=0x10100 ||
    readl(root+0x20)!=0xeb40ea40 || readl(root+0x80)!=0x20110000 ||
    readl(atu)!=0 || readl(atu+4)!=0x80000000 || readl(atu+8)!=0xea400000 ||
    readl(atu+12) || readl(atu+16)!=0xeb3fffff || readl(atu+20)!=0xea400000 ||
    readl(atu+24) || readl(atu+0x200)!=4 || readl(atu+0x204)!=0x80000000 ||
    readl(atu+0x208)!=0xea000000 || readl(atu+0x20c) || readl(atu+0x210)!=0xea00ffff ||
    readl(atu+0x214) || readl(atu+0x218) || readl(ctrl+0x400)!=0x8028)goto out;
 cfg=ioremap(0xea000000,4096);
 if(!cfg || readl(cfg)!=0x816810ec || readl(cfg+8)!=0x02000016 ||
    readl(cfg+0x18)!=0xea404004 || readl(cfg+0x1c) || (readw(cfg+4)!=7 && readw(cfg+4)!=2) ||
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
 if(!kl_cold(&s) || s.command!=2 || readw(root+4)!=0x102)goto out;
 x=(struct stage){crg,ctrl,root,cfg,rtl,hs,atu};
 x.tbu=ioremap(0xf8160000,4096);
 x.id=ioremap(0xf8100000,4096);
 x.lp=ioremap(0xf8130000,4096);
 if(!x.tbu || !x.id || !x.lp)goto out;
 rc=isolate(&x);
 if(!rc){
  rc=power_up(&x);
  if(!rc)rc=attach(&x);
  working=NULL;
 }
out:
 if(x.lp)iounmap(x.lp);
 if(x.id)iounmap(x.id);
 if(x.tbu)iounmap(x.tbu);
 if(rtl)iounmap(rtl);
 if(cfg)iounmap(cfg);
 if(atu)iounmap(atu);
 if(hs)iounmap(hs);
 if(root)iounmap(root);
 if(ctrl)iounmap(ctrl);
 if(crg)iounmap(crg);
 return rc;
}
static int thread_fn(void *unused)
{
 int ret=probe_clock();
 put_device(&host->dev);put_device(&target->dev);
 pr_info("KL-E0 provider outcome=%d BME disabled\n",ret);
 WRITE_ONCE(result,ret);
 module_put_and_kthread_exit(ret);
}
static bool takeover;
module_param(takeover,bool,0400);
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
 if(takeover && rc && tcu && !rc->dev.driver && !tcu->dev.driver &&
    !strcmp(dev_name(&rc->dev),"ec000000.pcie_kport_rc") &&
    !strcmp(dev_name(&tcu->dev),"f8100000.smmuv3_hsdt0") &&
    !pci_find_bus(0,0) && !rc->dev.iommu_group){
  struct task_struct *task;
  host=rc;target=tcu;
  get_device(&rc->dev);get_device(&tcu->dev);
  __module_get(THIS_MODULE);
  task=kthread_run(thread_fn,NULL,"kl-lan-setup");
  ret=0;
  if(IS_ERR(task)){
   put_device(&rc->dev);put_device(&tcu->dev);
   module_put(THIS_MODULE);ret=PTR_ERR(task);
  }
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
MODULE_DESCRIPTION("KLVV Ethernet SID14 strict provider");
