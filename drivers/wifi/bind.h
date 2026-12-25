/* SPDX-License-Identifier: GPL-2.0-only */
/* One soldered, pre-identified EP. Separate probe/remove from HCC work.
 * No autoload table. The only DMA path is still the bounded HCC test.
 * No wireless RF, suspend or asynchronous traffic enabled here. */
#include "lifetime.h"
static DEFINE_MUTEX(kl_guard);
static struct kl_life life;
static struct pci_dev *target_ep;
static struct hw *authorized;
static unsigned int bind_test;
module_param(bind_test,uint,0400);
static int kl_probe(struct pci_dev *ep,const struct pci_device_id *id)
{
 int rc;
 guard(mutex)(&kl_guard);
 if(ep!=target_ep || !authorized || life.state!=ARMED ||
    ep->vendor!=0x19e5 || ep->device!=0x1105 || ep->revision!=2 ||
    pci_domain_nr(ep->bus)!=1 || ep->bus->number!=1 || ep->devfn ||
    ep->driver!=&kl_pci || ep->is_busmaster || !up_now(authorized) ||
    (readw(authorized->cfg+4)&7) || (readw(authorized->dbi+4)&7))
  return -ENODEV;
 rc=kl_shared_ready(ep,scan_parent->of_node,scan_iommu,15);
 if(!rc)rc=kl_attach(&life,ep->dev.dma_iommu);
 if(!rc)pci_set_drvdata(ep,&life);
 pr_info("KL-BIND probe sid=15 attach=%u master=off rc=%d\n",life.add,rc);
 return rc;
}
static void kl_unbind(struct pci_dev *ep)
{
 guard(mutex)(&kl_guard);
 if(pci_get_drvdata(ep)==&life){
  int rc=kl_detach(&life);
  pci_set_drvdata(ep,NULL);
  pr_info("KL-BIND remove count=%u rc=%d\n",life.remove,rc);
 }
}
static const struct pci_device_id kl_ids[]={
 {PCI_DEVICE(0x19e5,0x1105)},{}
};
static struct pci_driver kl_pci={
 .name="klvv-hi1105-test",.id_table=kl_ids,.probe=kl_probe,
 .remove=kl_unbind,.shutdown=kl_unbind,
 .driver={.suppress_bind_attrs=true,.probe_type=PROBE_FORCE_SYNCHRONOUS}
};
static int kl_bound_work(struct hw *x,struct pci_dev *rp,struct pci_dev *ep)
{
 int rc;
 /* No mutable PCI config cycles after initial BAR discovery. */
 WRITE_ONCE(kl_sizing,false);
 if(device_has_driver_override(&rp->dev)||device_has_driver_override(&ep->dev))
  return -EBUSY;
 rc=device_set_driver_override(&rp->dev,"klvv-rc1-reserved");
 if(rc)return rc;
 rc=device_set_driver_override(&ep->dev,kl_pci.name);
 if(rc)return rc;
 mutex_lock(&kl_guard);
 rc=kl_arm(&life);
 if(!rc){target_ep=ep;authorized=x;}
 mutex_unlock(&kl_guard);
 if(rc)return rc;
 pci_bus_add_device(ep);
 if(ep->driver!=&kl_pci || !device_is_bound(&ep->dev) || pci_get_drvdata(ep)!=&life)
  return -ENODEV;
 /* pci_dev_get references held by kl_scan. The per-port mutex fences
  * .remove before any resource is freed, including a concurrent hot-remove. */
 pci_unlock_rescan_remove();
 mutex_lock(&kl_guard);
 rc=kl_enter(&life,pci_get_drvdata(ep)==&life && ep==target_ep);
 if(!rc){
  rc=kl_shared_ready(ep,scan_parent->of_node,scan_iommu,15);
  if(!rc)rc=kl_group_pages(x,rp,ep);
  pr_info("KL-BIND unlocked stage=%u shared group rc=%d\n",bind_test,rc);
  if(!rc && bind_test==2)rc=bridge_check(x,ep);
  if(kl_finish(&life,1))rc=-EIO;
 }
 mutex_unlock(&kl_guard);
 pci_lock_rescan_remove();
 if(!device_is_registered(&ep->dev) || !device_is_registered(&rp->dev) ||
    ep->driver!=&kl_pci || life.state!=QUIET)rc=-ENODEV;
 pr_info("KL-BIND relocked state=%d rc=%d\n",life.state,rc);
 return rc;
}
