// SPDX-License-Identifier: GPL-2.0-only
/* ABI bridge for the HI1105 native Kport branch. Never claim link success
 * or permit use of the wired controller when RC1 has not been published. */
#include <linux/srcu.h>
#include <linux/of.h>
#include <linux/dmi.h>
#include "kport_rc1.h"
#include "../share/ready.h"
static DEFINE_MUTEX(reg_lock);
DEFINE_STATIC_SRCU(readers);
static const struct kl_rc1_ops __rcu *active;
int kl_rc1_publish(const struct kl_rc1_ops *op)
{
 int ret=0;
 if (!op || !op->dma_ready || !op->owner || !op->enumerate || !op->pm || !op->lp ||
     !op->power_hooks || !op->event || !op->ltssm) return -EINVAL;
 mutex_lock(&reg_lock);
 if (rcu_access_pointer(active)) ret=-EBUSY;
 else rcu_assign_pointer(active,op);
 mutex_unlock(&reg_lock);
 return ret;
}
EXPORT_SYMBOL_GPL(kl_rc1_publish);
void kl_rc1_withdraw(const struct kl_rc1_ops *op)
{
 mutex_lock(&reg_lock);
 if (op && rcu_access_pointer(active)==op) RCU_INIT_POINTER(active,NULL);
 mutex_unlock(&reg_lock);
 synchronize_srcu(&readers);
}
EXPORT_SYMBOL_GPL(kl_rc1_withdraw);
enum call { ENUMERATE, POWER, LP, HOOKS, EVENT, STATE, DMA_READY };
struct arg {
 int value;
 int (*on)(void *);
 int (*off)(void *);
 void *data;
};
static int invoke(u32 id,enum call call,struct arg a)
{
 const struct kl_rc1_ops *ops;
 int key,ret=-ENODEV;
 if (id!=1) return -EINVAL;
 key=srcu_read_lock(&readers);
 ops=srcu_dereference(active,&readers);
 if (!ops || !try_module_get(ops->owner)) goto out;
 switch (call) {
 case ENUMERATE: ret=ops->enumerate();break;
 case POWER: ret=ops->pm(a.value);break;
 case LP: ret=ops->lp(a.value);break;
 case HOOKS: ret=ops->power_hooks(a.on,a.off,a.data);break;
 case EVENT: ret=ops->event(a.data,a.value);break;
 case DMA_READY: ret=ops->dma_ready(a.data);break;
 case STATE: ret=ops->ltssm();break;
 }
 module_put(ops->owner);
out:
 srcu_read_unlock(&readers,key);
 return ret;
}
int pcie_kport_dma_check(struct pci_dev *ep)
{
 struct device_node *tcu, *ctrl;
 u16 cmd;
 struct pci_dev *rp;
 int rc;
 if (!ep || !ep->bus || ep->vendor!=0x19e5 || ep->device!=0x1105 ||
     ep->revision!=2 || pci_domain_nr(ep->bus)!=1 ||
     ep->bus->number!=1 || ep->devfn!=0) return -ENODEV;
 rp=pci_upstream_bridge(ep);
 if (!rp || rp->vendor!=0x19e5 || rp->device!=0x36a0 ||
     rp->devfn || rp->bus->number || !pci_is_root_bus(rp->bus)) return -ENODEV;
 tcu=of_find_node_by_path("/smmuv3_hsdt1");
 if (!tcu) return -ENODEV;
 ctrl=of_find_node_by_path("/pcie_kport_rc@0xefc00000");
 rc=kl_shared_ready(ep,ctrl,of_fwnode_handle(tcu),15);
 of_node_put(ctrl);
 of_node_put(tcu);
 if (rc) return rc;
 if (pci_read_config_word(ep,PCI_COMMAND,&cmd) || (cmd & PCI_COMMAND_MASTER))
  return -EBUSY;
 return invoke(1,DMA_READY,(struct arg){.data=ep});
}
EXPORT_SYMBOL_GPL(pcie_kport_dma_check);
int pcie_kport_enumerate(u32 id)
{
 return invoke(id,ENUMERATE,(struct arg){});
}
EXPORT_SYMBOL_GPL(pcie_kport_enumerate);
int pcie_kport_pm_control(int action,u32 id)
{
 if (action<0 || action>3) return -EINVAL;
 return invoke(id,POWER,(struct arg){.value=action});
}
EXPORT_SYMBOL_GPL(pcie_kport_pm_control);
int pcie_kport_lp_ctrl(u32 id,u32 enable)
{
 if (enable>1) return -EINVAL;
 return invoke(id,LP,(struct arg){.value=enable});
}
EXPORT_SYMBOL_GPL(pcie_kport_lp_ctrl);
int pcie_kport_power_notifiy_register(u32 id,int (*on)(void *),int (*off)(void *),void *data)
{
 return invoke(id,HOOKS,(struct arg){.on=on,.off=off,.data=data});
}
EXPORT_SYMBOL_GPL(pcie_kport_power_notifiy_register);
static int notify(struct pcie_kport_register_event *reg,bool add)
{
 struct pci_dev *ep;
 if (!reg || !reg->user) return -EINVAL;
 ep=reg->user;
 if (ep->vendor!=0x19e5 || ep->device!=0x1105 || !ep->bus ||
     pci_domain_nr(ep->bus)!=1 || ep->bus->number!=1 || ep->devfn) return -ENODEV;
 if (add && (reg->mode!=PCIE_KPORT_TRIGGER_CALLBACK ||
             reg->events!=PCIE_KPORT_EVENT_LINKDOWN || !reg->callback)) return -EINVAL;
 return invoke(1,EVENT,(struct arg){.value=add,.data=reg});
}
int pcie_kport_register_event(struct pcie_kport_register_event *r) {return notify(r,true);}
int pcie_kport_deregister_event(struct pcie_kport_register_event *r) {return notify(r,false);}
EXPORT_SYMBOL_GPL(pcie_kport_register_event);
EXPORT_SYMBOL_GPL(pcie_kport_deregister_event);
u32 show_link_state(u32 id)
{
 int state=invoke(id,STATE,(struct arg){});
 return state<0 ? 0 : state;
}
EXPORT_SYMBOL_GPL(show_link_state);
static int __init init_kl(void)
{
 struct device_node *wifi;
 u32 id;
 int ret;
 /* The isolated QEMU fixture has no board buses or MMIO. */
 if (of_machine_is_compatible("linux,dummy-virt") &&
     of_property_read_bool(of_root,"l420,rc1-selftest")) goto check_api;
 if (!dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
     of_property_read_u32(of_root,"board_id",&id) || id!=0x233d93) return -ENODEV;
 wifi=of_find_node_by_path("/hisi_wifi");
 if (!wifi) return -ENODEV;
 ret=of_property_read_u32(wifi,"hi110x,pcie_rc_idx",&id);
 of_node_put(wifi);
 if (ret || id!=1) return -ENODEV;
check_api:
 if (pcie_kport_enumerate(0)!=-EINVAL || pcie_kport_enumerate(1)!=-ENODEV ||
     pcie_kport_register_event(NULL)!=-EINVAL || show_link_state(1)!=0) return -EINVAL;
 pr_info("KLVV Kport API: RC1 only; no host bound, no RF or DMA\n");
 return 0;
}
static void __exit end_kl(void) {}
module_init(init_kl);module_exit(end_kl);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 RC1 only Kport interface for HI1105");
