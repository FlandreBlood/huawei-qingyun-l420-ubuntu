/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef KL_TOKEN_RC1
#define KL_TOKEN_RC1
#include <linux/module.h>
#include <linux/platform_drivers/pcie-kport-api.h>
/* Only a fully initialized host may publish this table. Never unregister it
 * from its own callbacks. Host removal must drain subscriber events first. */
struct pci_dev;
int pcie_kport_dma_check(struct pci_dev *ep);
struct kl_rc1_ops {
 int (*dma_ready)(struct pci_dev *ep); /* SID/TBU, link, apertures, endpoint only */
 struct module *owner;
 int (*enumerate)(void);
 int (*pm)(int action);
 int (*lp)(bool enable);
 int (*power_hooks)(int (*on)(void *),int (*off)(void *),void *data);
 int (*event)(struct pcie_kport_register_event *r,bool add);
 u32 (*ltssm)(void);
};
int kl_rc1_publish(const struct kl_rc1_ops *ops);
void kl_rc1_withdraw(const struct kl_rc1_ops *ops);
u32 show_link_state(u32 id);
#endif
