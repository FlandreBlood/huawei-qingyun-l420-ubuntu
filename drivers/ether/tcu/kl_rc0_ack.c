// SPDX-License-Identifier: GPL-2.0-only
/* Recover the unacknowledged first TBU attach left by the firmware.
 * TCU3 is already owned; do not reset the live SMMU. RC1 not touched. */
#include <linux/module.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/dmi.h>
#include <linux/pci.h>
#include <linux/iommu.h>
#include <linux/delay.h>
static bool restart;
module_param(restart,bool,0400);
static int __init ack_init(void)
{
 struct device_node *n;
 struct platform_device *host,*t;
 struct iommu_fwspec *f;
 struct iommu_domain *d;
 void __iomem *crg,*ctrl,*dbi,*ep,*id,*tbu,*hs;
 int ret=-EXDEV;
 u32 v;
 if(!restart || !dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
    of_property_read_u32(of_root,"board_id",&v) || v!=0x233d93 || pci_find_bus(0,0))return -ENODEV;
 n=of_find_node_by_path("/pcie_kport_rc@0xec000000");
 host=n?of_find_device_by_node(n):NULL;of_node_put(n);
 n=of_find_node_by_path("/smmuv3_hsdt0");
 t=n?of_find_device_by_node(n):NULL;of_node_put(n);
 if(!host || !t || host->dev.driver || !t->dev.driver ||
    strcmp(t->dev.driver->name,"klvv-tcu3") || !device_iommu_mapped(&host->dev))goto put;
 d=iommu_get_domain_for_dev(&host->dev);
 f=dev_iommu_fwspec_get(&host->dev);
 if(!d || d->type!=IOMMU_DOMAIN_DMA || !f || f->num_ids!=1 || f->ids[0]!=14 ||
    f->iommu_fwnode!=dev_fwnode(&t->dev))goto put;
 crg=ioremap(0xf80c0000,4096);ctrl=ioremap(0xf8084000,4096);
 dbi=ioremap(0xec000000,4096);ep=ioremap(0xea000000,4096);
 id=ioremap(0xf8100000,4096);tbu=ioremap(0xf8160000,4096);
 hs=ioremap(0xf80c1000,4096);
 if(!crg || !ctrl || !dbi || !ep || !id || !tbu || !hs)goto out;
 if(readl(crg+0x1c)!=0x102d3e || readl(crg+0x68)!=0xfc02 || readl(ctrl+0x400)!=0x8028 ||
    readl(dbi)!=0x36a019e5 || readw(dbi+4)!=0x102 || readl(ep)!=0x816810ec || readw(ep+4)!=2 ||
    readw(ep+0x7a)!=16 || readw(dbi+0x7a)!=16 || readl(id+0x20)!=0x1d || readl(id+0x24)!=0x1d ||
    readl(id+0x44)!=BIT(20) || readl(hs+0x604)!=0x1000e00 || readl(hs+0x608)!=0x1000e00 ||
    readl(tbu)!=0x10100f03 || readl(tbu+4)!=0)goto out;
 ret=-EIO;
 writel(0x10100f02,tbu);
 if(readl(tbu)!=0x10100f02)goto out;
 usleep_range(2000,3000);
 v=readl(tbu+4);
 pr_info("KL-E0 withdraw ACK=%x\n",v);
 if(v&2 || readw(ep+4)!=2 || readw(dbi+4)!=0x102)goto out;
 writel(BIT(5),crg+0x60);
 if(readl_poll_timeout(crg+0x68,v,v==0xfc22,1,1000)){
  writel(BIT(5),crg+0x64);goto out;
 }
 udelay(5);
 writel(BIT(5),crg+0x64);
 if(readl_poll_timeout(crg+0x68,v,v==0xfc02,1,1000))goto out;
 usleep_range(1000,1500);
 pr_info("KL-E0 TBU reset ctrl=%x ack=%x\n",readl(tbu),readl(tbu+4));
 if(readl(tbu)!=0x10100f02 || readl(tbu+4) || readl(id+0x20)!=0x1d ||
    readl(id+0x24)!=0x1d || readl(id+0x44)!=BIT(20) || readl(ctrl+0x400)!=0x8028 ||
    readw(ep+4)!=2 || readw(dbi+4)!=0x102 || readl(hs+0x604)!=0x1000e00 ||
    readl(hs+0x608)!=0x1000e00)goto out;
 writel(0x10100f03,tbu);
 ret=readl_poll_timeout(tbu+4,v,v==0xf03,1,5000);
 pr_info("KL-E0 TBU second req=%x ack=%x rc=%d\n",readl(tbu),v,ret);
out:
 if(crg)iounmap(crg);
 if(ctrl)iounmap(ctrl);
 if(dbi)iounmap(dbi);
 if(ep)iounmap(ep);
 if(id)iounmap(id);
 if(tbu)iounmap(tbu);
 if(hs)iounmap(hs);
put:
 if(host)put_device(&host->dev);
 if(t)put_device(&t->dev);
 return ret;
}
static void __exit ack_exit(void){}
module_init(ack_init);
module_exit(ack_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 RC0 initial TBU attach acknowledgement");
