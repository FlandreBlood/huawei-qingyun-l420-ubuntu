/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/platform_device.h>
#include <linux/of_pci.h>
#include <linux/irq.h>
#include "kport_rc1.h"
/* Probe only. Hold this Kport while the control fixture is running. The
 * full vendor driver remains unbound and data DMA stays off. */
static struct pci_driver kl_pci;
static struct pci_dev *found;
static struct hw *path;
static int check_ep(void)
{
 if(!found || !path || found->driver!=&kl_pci || !up_now(path) ||
    readl(path->cfg)!=0x110519e5 || (readl(path->cfg+4)&7) ||
    (readl(path->dbi+4)&7))return -ENODEV;
 return kl_shared_ready(found,scan_parent->of_node,scan_iommu,15);
}
static int hold_dma(struct pci_dev *ep)
{
 if(ep!=found || check_ep()) return -EXDEV;
 return -EAGAIN; /* No unguarded external DMA clients */
}
static int no_power(int action){return -EOPNOTSUPP;}
static int no_lp(bool enable){return -EOPNOTSUPP;}
static int no_hooks(int (*on)(void *),int (*off)(void *),void *data){return -EOPNOTSUPP;}
static int no_event(struct pcie_kport_register_event *r,bool add){return -EOPNOTSUPP;}
static u32 state(void){return readl(path->ctrl+0x410)&63;}
static const struct kl_rc1_ops port={
 .owner=THIS_MODULE,.enumerate=check_ep,.dma_ready=hold_dma,.pm=no_power,
 .lp=no_lp,.power_hooks=no_hooks,.event=no_event,.ltssm=state,
};
#include "own.h"
static int bridge_check(struct hw *x,struct pci_dev *ep)
{
 int irq,ref,rc;
 struct irq_data *data;
 u8 pin;
 if(pci_read_config_byte(ep,PCI_INTERRUPT_PIN,&pin) || pin!=1)return -ENODEV;
 irq=of_irq_parse_and_map_pci(ep,0,pin);
 ref=platform_get_irq_byname(to_platform_device(scan_parent),"INTa");
 if(irq<=0 || irq!=ref)return -ENXIO;
 data=irq_get_irq_data(irq);
 if(!data || irqd_to_hwirq(data)!=416 ||
    irqd_get_trigger_type(data)!=IRQ_TYPE_LEVEL_HIGH)return -EINVAL;
 pr_info("KL-IRQ INTA virq=%d GIC=%lu high, DT routes agree, no delivery tested\n",irq,(unsigned long)irqd_to_hwirq(data));
 if(pcie_kport_enumerate(1)!=-ENODEV)return -EBUSY;
 found=ep;
 path=x;
 rc=kl_rc1_publish(&port);
 if(!rc){
  if(pcie_kport_enumerate(1) || pcie_kport_enumerate(0)!=-EINVAL ||
     show_link_state(1)!=0x11 || pcie_kport_dma_check(ep)!=-EAGAIN)rc=-EIO;
  if(!rc)rc=kl_own(x,ep,irq);
  kl_rc1_withdraw(&port);
  if(pcie_kport_enumerate(1)!=-ENODEV || show_link_state(1))rc=-EIO;
 }
 path=NULL;
 found=NULL;
 pr_info("KL-API RC1 publish enumerate L0 DMA gated withdraw rc=%d\n",rc);
 return rc;
}
