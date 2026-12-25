// SPDX-License-Identifier: GPL-2.0-only
/* KLVV-W5821D only. Adopt an idle firmware link after TCU3 attach.
 * With publish=0 the host disappears again without any driver or DMA. */
#include <linux/module.h>
#include <linux/dmi.h>
#include <linux/io.h>
#include <linux/pci.h>
#include <linux/irq.h>
#include <linux/of_pci.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include "../../share/ready.h"
static bool publish;
module_param(publish,bool,0400);
struct hw {void __iomem *crg,*ctrl,*dbi,*cfg,*atu,*id,*hs,*tbu;};
static struct hw board;
static struct device *scan_parent;
static struct fwnode_handle *scan_iommu;
static bool armed;
static int inta;
static bool up_now(struct hw *x)
{
 return readl(x->crg+0x1c)==0x102d3e && readl(x->crg+0x68)==0xfc02 &&
  (readl(x->ctrl+0x400)&0x8020)==0x8020 && readl(x->id+0x20)==0x1d &&
  readl(x->id+0x24)==0x1d && readl(x->id+0x44)==BIT(20) &&
  readl(x->hs+0x604)==0x01000e00 && readl(x->hs+0x608)==0x01000e00 &&
  readl(x->tbu)==0x10100f03 && readl(x->tbu+4)==0xf03 &&
  readl(x->atu+4)==BIT(31) && readl(x->atu+0x204)==BIT(31);
}
#include "map.h"
static struct resource win=DEFINE_RES_NAMED(0xea400000,0x1000000,"KLVV RC0",IORESOURCE_MEM);
static void __iomem *valid(struct pci_bus *bus,unsigned int fn,int pos,int len)
{
 struct hw *x=bus->sysdata;
 if(x!=&board || fn || bus->number>1 || pci_domain_nr(bus)!=0 || pos<0 ||
  (len!=1 && len!=2 && len!=4) || (pos&(len-1)) || pos>4096-len ||
  !up_now(x) || readl(x->dbi+0x18)!=0x10100)return NULL;
 return (bus->number?x->cfg:x->dbi)+pos;
}
static int get_cfg(struct pci_bus *b,unsigned int fn,int pos,int len,u32 *val)
{
 void __iomem *p=valid(b,fn,pos,len);
 *val=~0U;
 if(!p)return PCIBIOS_DEVICE_NOT_FOUND;
 if(!b->number && pos>=8 && pos+len<=12)
  *val=(0x06040001U>>((pos-8)*8)) & (len==1?0xff:len==2?0xffff:~0U);
 /* Both unused RP windows read back as base=limit=0 on this IP,
  * which would incorrectly advertise ranges starting at zero. */
 else if(!b->number && ((pos>=0x1c && pos+len<=0x20) ||
                        (pos>=0x24 && pos+len<=0x28))){
  u32 v=readl(p-(pos&3));
  v|=pos<0x20?0xf0U:0xfff0U;
  *val=(v>>((pos&3)*8)) & (len==1?0xff:len==2?0xffff:~0U);
 }
 /* No I/O space in this host. Do not expose the legacy port BAR. */
 else if(b->number && pos>=16 && pos+len<=20)*val=0;
 else *val=len==1?readb(p):len==2?readw(p):readl(p);
 return PCIBIOS_SUCCESSFUL;
}
static int set_cfg(struct pci_bus *b,unsigned int fn,int pos,int len,u32 val)
{
 void __iomem *p=valid(b,fn,pos,len);
 if(!p)return PCIBIOS_DEVICE_NOT_FOUND;
 if(b->number && pos==16 && len==4)return PCIBIOS_SUCCESSFUL;
 if(!READ_ONCE(armed)){
  if(!b->number || pos<0x18 || pos>0x24 || len!=4 ||
     (val!=~0U && val!=((pos&4)?0:(pos==0x18?0xea404004:0xea400004))) ||
     (readw(board.dbi+4)&7) || (readw(board.cfg+4)&7))return PCIBIOS_SET_FAILED;
 }else{
  /* Keep fixed bus numbers and BARs. No enabling legacy I/O or MSI. */
  if((pos>=16 && pos<0x3c) || (pos==4 && (val&1)) ||
     (b->number && pos==0x52 && (val&1)))return PCIBIOS_SET_FAILED;
 }
 if(len==1)writeb(val,p);
 else if(len==2)writew(val,p);
 else writel(val,p);
 return PCIBIOS_SUCCESSFUL;
}
static struct pci_ops ops={.read=get_cfg,.write=set_cfg};
static int map_irq(const struct pci_dev *p,u8 slot,u8 pin)
{
 return p->bus->number==1 && !p->devfn && pin==1 ? inta:0;
}
static int audit(struct hw *x,struct pci_dev *rp,struct pci_dev *ep)
{
 int ref,rc;
 struct irq_data *data;
 if(!rp || !ep || rp->driver || ep->driver || rp->vendor!=0x19e5 || rp->device!=0x36a0 ||
    ep->vendor!=0x10ec || ep->device!=0x8168 || rp->is_busmaster || ep->is_busmaster ||
    rp->revision!=1 || ep->revision!=0x16 || !up_now(x) ||
    (readl(x->dbi+4)&7) || (readl(x->cfg+4)&7))return -ENODEV;
 rc=kl_shared_ready(ep,scan_parent->of_node,scan_iommu,14);
 pr_info("KL-ETH %s %s group=%d BAR2 %pR claimed=%d BAR4 %pR claimed=%d\n",
  pci_name(rp),pci_name(ep),rc,&ep->resource[2],!!ep->resource[2].parent,
  &ep->resource[4],!!ep->resource[4].parent);
 if(rc)return rc;
 if(ep->resource[2].start!=0xea404000 || ep->resource[4].start!=0xea400000 ||
    !ep->resource[2].parent || !ep->resource[4].parent || ep->pin!=1 ||
    pci_resource_len(ep,2)!=0x1000 || pci_resource_len(ep,4)!=0x4000)return -EINVAL;
 rc=kl_group_pages(x,rp,ep);
 if(rc)return rc;
 inta=of_irq_parse_and_map_pci(ep,0,1);
 ref=platform_get_irq_byname(to_platform_device(scan_parent),"INTa");
 data=inta>0?irq_get_irq_data(inta):NULL;
 pr_info("KL-ETH INTA=%d ref=%d GIC=%lu type=%x\n",inta,ref,data?(unsigned long)irqd_to_hwirq(data):0UL,data?irqd_get_trigger_type(data):0);
 if(!data || inta!=ref || irqd_to_hwirq(data)!=314 || irqd_get_trigger_type(data)!=IRQ_TYPE_LEVEL_HIGH)return -EINVAL;
 return 0;
}
static bool fw_ok(struct hw *x);
static int scan(struct hw *x)
{
 struct pci_host_bridge *hb;
 struct pci_bus *root;
 struct pci_dev *rp,*ep=NULL;
 struct resource *busres;
 int rc=-ENOMEM;
 hb=pci_alloc_host_bridge(sizeof(*busres));
 if(!hb)return rc;
 busres=pci_host_bridge_priv(hb);
 *busres=(struct resource)DEFINE_RES_NAMED(0,2,"KL RC0",IORESOURCE_BUS);
 pci_add_resource(&hb->windows,busres);
 if(list_empty(&hb->windows))goto free;
 pci_add_resource(&hb->windows,&win);
 if(list_is_singular(&hb->windows))goto free;
 hb->dev.parent=scan_parent;hb->sysdata=x;hb->ops=&ops;
 hb->busnr=0;hb->domain_nr=0;hb->preserve_config=1;
 hb->native_pcie_hotplug=0;hb->native_aer=0;hb->native_pme=0;
 hb->map_irq=map_irq;
 rc=pci_scan_root_bus_bridge(hb);
 if(rc)goto free;
 root=hb->bus;
 pci_bus_claim_resources(root);
 rp=pci_get_slot(root,0);
 if(rp && rp->subordinate)ep=pci_get_slot(rp->subordinate,0);
 rc=audit(x,rp,ep);
 if(!rc && (!fw_ok(x) || readl(x->dbi+0x20)!=0xeb30ea40))rc=-EIO;
 if(!rc && publish){
  ep->no_msi=1;rp->no_msi=1;
  root->bus_flags|=PCI_BUS_FLAGS_NO_MSI;
  ep->bus->bus_flags|=PCI_BUS_FLAGS_NO_MSI;
  ep->irq=inta;
  __module_get(THIS_MODULE);
  WRITE_ONCE(armed,true);
  writew(0x102,x->dbi+4);readw(x->dbi+4);
  pci_set_master(rp);
  pci_bus_add_devices(root);
  pr_info("KL-ETH published driver=%s irq=%d cmds=%x/%x\n",ep->driver?ep->driver->name:"none",ep->irq,readw(x->dbi+4),readw(x->cfg+4));
  pci_dev_put(ep);pci_dev_put(rp);
  return 0;
 }
 pci_dev_put(ep);pci_dev_put(rp);
 pci_stop_root_bus(root);
 pci_remove_root_bus(root);
free:
 pci_free_host_bridge(hb);
 return rc;
}
static bool fw_ok(struct hw *x)
{
 int i;
 if(!up_now(x) || readl(x->dbi)!=0x36a019e5 || readl(x->dbi+8)!=1 ||
    readw(x->dbi+0x1c) || readl(x->dbi+0x24)!=0x10001 || readl(x->dbi+0x28) || readl(x->dbi+0x2c) ||
    readl(x->dbi+0x18)!=0x10100 || readl(x->dbi+0x70)!=0x00420010 ||
    readl(x->cfg)!=0x816810ec || readl(x->cfg+8)!=0x02000016 ||
    readl(x->cfg+16)!=1 || readl(x->cfg+24)!=0xea404004 || readl(x->cfg+28) ||
    readl(x->cfg+32)!=0xea400004 || readl(x->cfg+36) ||
    readw(x->cfg+0x7a)!=16 || readw(x->dbi+0x7a)!=16 || readl(x->cfg+0x50)!=0x00807005 ||
    readl(x->atu+8)!=0xea400000 || readl(x->atu+0x10)!=0xeb3fffff ||
    readl(x->atu+0x14)!=0xea400000 || readl(x->atu+0x200)!=4 ||
    readl(x->atu+0x208)!=0xea000000 || readl(x->atu+0x210)!=0xea00ffff)return false;
 for(i=0;i<16;i++)if(readl(x->atu+0x104+0x200*i)&BIT(31))return false;
 return true;
}
static int __init bus_init(void)
{
 struct hw *x=&board;
 struct device_node *n;
 struct platform_device *host,*t;
 int rc=-EXDEV;
 u32 v;
 if(!dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
    of_property_read_u32(of_root,"board_id",&v) || v!=0x233d93)return -ENODEV;
 n=of_find_node_by_path("/pcie_kport_rc@0xec000000");host=n?of_find_device_by_node(n):NULL;of_node_put(n);
 n=of_find_node_by_path("/smmuv3_hsdt0");t=n?of_find_device_by_node(n):NULL;of_node_put(n);
 if(!host || !t || host->dev.driver || !t->dev.driver || strcmp(t->dev.driver->name,"klvv-tcu3") ||
    !device_iommu_mapped(&host->dev))goto put;
 scan_parent=&host->dev;scan_iommu=dev_fwnode(&t->dev);
#define MAP(f,a,s) do{x->f=ioremap(a,s);if(!x->f){rc=-ENOMEM;goto done;}}while(0)
 MAP(crg,0xf80c0000,4096);MAP(ctrl,0xf8084000,4096);
 MAP(dbi,0xec000000,4096);MAP(cfg,0xea000000,4096);
 MAP(atu,0xec300000,8192);MAP(id,0xf8100000,4096);
 MAP(hs,0xf80c1000,4096);MAP(tbu,0xf8160000,4096);
 pci_lock_rescan_remove();
 if(pci_find_bus(0,0) || pci_find_bus(0,1) || !fw_ok(x) ||
   !((readw(x->dbi+4)==0x102 && readw(x->cfg+4)==2 && readl(x->dbi+0x20)==0xeb40ea40) ||
     (!publish && readw(x->dbi+4)==0x100 && !readw(x->cfg+4) && readl(x->dbi+0x20)==0xeb30ea40)) ||
   request_resource(&iomem_resource,&win))goto unlock;
 writew(0,x->cfg+4);readw(x->cfg+4);
 writew(0x100,x->dbi+4);readw(x->dbi+4);
 writel(0xeb30ea40,x->dbi+0x20);
 if(readw(x->cfg+4)==0 && readw(x->dbi+4)==0x100 && readl(x->dbi+0x20)==0xeb30ea40)
  rc=scan(x);
 if(!armed){
  if(!pci_find_bus(0,0) && fw_ok(x) && !(readw(x->dbi+4)&7) && !(readw(x->cfg+4)&7)){
   writel(0xeb40ea40,x->dbi+0x20);readl(x->dbi+0x20);
   writew(0x102,x->dbi+4);readw(x->dbi+4);
   writew(2,x->cfg+4);readw(x->cfg+4);
  }else rc=-EIO;
  if(win.parent)release_resource(&win);
 }
unlock:
 pci_unlock_rescan_remove();
 pr_info("KL-ETH rc=%d armed=%d\n",rc,armed);
 if(armed)return 0;
done:
#define DROP(f) do{if(x->f)iounmap(x->f);}while(0)
 DROP(crg);DROP(ctrl);DROP(dbi);DROP(cfg);DROP(atu);DROP(id);DROP(hs);DROP(tbu);
put:
 if(host)put_device(&host->dev);
 if(t)put_device(&t->dev);
 return rc;
}
static void __exit bus_exit(void){}
module_init(bus_init);
module_exit(bus_exit);
MODULE_DESCRIPTION("KLVV RC0 fixed firmware PCIe bridge with TCU3 and INTx");
MODULE_LICENSE("GPL");
