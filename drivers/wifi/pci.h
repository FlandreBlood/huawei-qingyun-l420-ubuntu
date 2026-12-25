/* SPDX-License-Identifier: GPL-2.0-only */
/* Private PCI scan and claim of the fixed windows. No driver autobind.
 * PCI core may size EP BAR0/2 while both PCI command registers are clear.
 * Only the exact sizing and restore patterns measured on this board pass. */
#include "../share/ready.h"
static struct resource kl_window=DEFINE_RES_NAMED(0xec800000,0x900000,"KLVV RC1",IORESOURCE_MEM);
static bool kl_sizing;
static struct device *scan_parent;
static struct fwnode_handle *scan_iommu;
static void __iomem *kl_config(struct pci_bus *bus,unsigned int fn,int pos,int len)
{
 struct hw *x=bus->sysdata;
 if(!x || fn || bus->number>1 || pci_domain_nr(bus)!=1 || pos<0 ||
    (len!=1 && len!=2 && len!=4) || (pos&(len-1)) || pos>4096-len ||
    !up_now(x) || (readl(x->dbi+4)&7) || readl(x->dbi+0x18)!=0x10100 ||
    readl(x->atu+4)!=BIT(31) || (readl(x->cfg+4)&7)) return NULL;
 return (bus->number?x->cfg:x->dbi)+pos;
}
static int kl_read(struct pci_bus *bus,unsigned int fn,int pos,int len,u32 *val)
{
 void __iomem *p=kl_config(bus,fn,pos,len);
 *val=~0U;
 if(!p)return PCIBIOS_DEVICE_NOT_FOUND;
 /* The DesignWare RC powers up unclassified. For this diagnostic
  * supply the PCI bridge class on config reads only. Preserve the
  * measured revision and require the real Type 1 header and RP cap. */
 if(!bus->number && pos>=8 && pos+len<=12 && readl(p-pos+8)==1){
  *val=(0x06040001U>>((pos-8)*8)) & (len==1?0xff:len==2?0xffff:~0U);
  return PCIBIOS_SUCCESSFUL;
 }
 *val=len==1?readb(p):len==2?readw(p):readl(p);
 return PCIBIOS_SUCCESSFUL;
}
static int kl_write(struct pci_bus *bus,unsigned int fn,int pos,int len,u32 val)
{
 void __iomem *p=kl_config(bus,fn,pos,len);
 if(!p)return PCIBIOS_DEVICE_NOT_FOUND;
 if(READ_ONCE(kl_sizing) && bus->number==1 && len==4 && pos>=0x10 && pos<=0x1c &&
    (val==~0U || val==((pos&4)?0:(pos==0x10?0xec800004:0xed000004)))) {
  writel(val,p);
  readl(p);
  return PCIBIOS_SUCCESSFUL;
 }
 return PCIBIOS_SET_FAILED;
}
static struct pci_ops scan_ops={.read=kl_read,.write=kl_write};
#include "map.h"
#include "bridge.h"
#include "bind.h"
static int kl_scan(struct hw *x)
{
 struct pci_host_bridge *hb;
 struct pci_bus *root;
 struct pci_dev *rp=NULL,*ep=NULL;
 struct resource *busres;

 int rc=-EBUSY;
 u32 rev=readl(x->dbi+8);
 pr_info("KL-PCISCAN root class/rev=%08x ep=%08x\n",rev,readl(x->cfg+8));
 if((rev!=1 && rev!=0x06040001) || (readb(x->dbi+14)&0x7f)!=1 || readl(x->dbi+0x70)!=0x00420010 || !up_now(x) || !scan_parent || !scan_iommu ||
    readl(x->cfg+8)!=0x02800002 || readl(x->cfg)!=0x110519e5 ||
    (readl(x->dbi+4)&7) || (readl(x->cfg+4)&7))return -EINVAL;
 pci_lock_rescan_remove();
 if(pci_find_bus(1,0) || pci_find_bus(1,1))goto unlock;
 hb=pci_alloc_host_bridge(sizeof(*busres));
 if(!hb){rc=-ENOMEM;goto unlock;}
 busres=pci_host_bridge_priv(hb);
 *busres=(struct resource)DEFINE_RES_NAMED(0,2,"KL RC1",IORESOURCE_BUS);
 pci_add_resource(&hb->windows,busres);
 if(list_empty(&hb->windows)){rc=-ENOMEM;goto free;}
 if(kl_window.parent!=&iomem_resource)goto free;
 pci_add_resource(&hb->windows,&kl_window);
 if(list_is_singular(&hb->windows)){rc=-ENOMEM;goto free;}
 hb->dev.parent=scan_parent;
 hb->sysdata=x;
 hb->ops=&scan_ops;
 hb->busnr=0;
 hb->domain_nr=1;
 hb->preserve_config=1;
 hb->native_pcie_hotplug=0;
 hb->native_aer=0;
 hb->native_pme=0;
 WRITE_ONCE(kl_sizing,true);
 rc=pci_scan_root_bus_bridge(hb);
 WRITE_ONCE(kl_sizing,false);
 if(rc) goto free;
 root=hb->bus;
 pci_bus_claim_resources(root);
 rp=pci_get_slot(root,0);
 if(rp && rp->subordinate)ep=pci_get_slot(rp->subordinate,0);
 rc=-ENODEV;
 if(rp && ep && !rp->driver && !ep->driver && rp->vendor==0x19e5 && rp->device==0x36a0 &&
    ep->vendor==0x19e5 && ep->device==0x1105 && !rp->is_busmaster && !ep->is_busmaster &&
    rp->revision==1 && ep->revision==2 && up_now(x) &&
    !(readl(x->dbi+4)&7) && !(readl(x->cfg+4)&7)){
  rc=kl_shared_ready(ep,scan_parent->of_node,scan_iommu,15);
  if(!rc) rc=kl_group_pages(x,rp,ep);
  if(!rc) rc=kl_bound_work(x,rp,ep);
  pr_info("KL-PCISCAN %s %s share=%d BAR0=%llx BAR2=%llx guarded driver initial BME off\n",
    pci_name(rp),pci_name(ep),rc,(u64)pci_resource_len(ep,0),(u64)pci_resource_len(ep,2));
 }
 pci_dev_put(ep);
 pci_dev_put(rp);
 pci_stop_root_bus(root);
 pci_remove_root_bus(root);
 mutex_lock(&kl_guard);
 target_ep=NULL;authorized=NULL;
 if(!rc && (life.state!=DETACHED || life.add!=1 || life.remove!=1))rc=-EIO;
 mutex_unlock(&kl_guard);
 if(pci_find_bus(1,0) || pci_find_bus(1,1) || !up_now(x) ||
    readl(x->cfg+16)!=0xec800004 || readl(x->cfg+20) || readl(x->cfg+24)!=0xed000004 || readl(x->cfg+28) ||
    (readl(x->dbi+4)&7) || (readl(x->cfg+4)&7))rc=-EIO;
 pr_info("KL-PCISCAN removed rc=%d\n",rc);
free:
 pci_free_host_bridge(hb);

unlock:
 pci_unlock_rescan_remove();
 return rc;
}
