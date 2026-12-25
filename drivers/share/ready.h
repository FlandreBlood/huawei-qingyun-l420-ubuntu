/* SPDX-License-Identifier: GPL-2.0-only */
/* Caller serializes removal. Host must independently verify HW stream,
 * translation, power and link before allowing any bus master operation. */
#include <linux/pci.h>
#include <linux/dma-mapping.h>
#include "rc1_group.h"
static int kl_shared_ready(struct pci_dev *ep, struct device_node *controller,
			   struct fwnode_handle *tcu, u32 sid)
{
	struct pci_host_bridge *hb;
	struct pci_dev *rp;
	struct device *devs[3];
	struct iommu_group *g;
	struct iommu_domain *d;
	int i, ret = -EXDEV;

	if (!ep || !ep->bus || !controller || !tcu)
		return -EINVAL;
	hb = pci_find_host_bridge(ep->bus);
	rp = pci_upstream_bridge(ep);
	if (!hb || !hb->dev.parent || hb->dev.parent->of_node != controller ||
	    !rp || !pci_is_root_bus(rp->bus) || ep->dev.parent != &rp->dev ||
	    !pci_is_pcie(rp) || pci_pcie_type(rp) != PCI_EXP_TYPE_ROOT_PORT)
		return -ENODEV;
	devs[0] = hb->dev.parent;
	devs[1] = &rp->dev;
	devs[2] = &ep->dev;
	g = iommu_group_get(devs[2]);
	if (!g)
		return -ENODEV;
	d = iommu_get_domain_for_dev(devs[2]);
	if (!d || d->type != IOMMU_DOMAIN_DMA ||
	    d->geometry.aperture_start != 0x40000000 ||
	    d->geometry.aperture_end != 0xbfffffff || !d->geometry.force_aperture ||
	    kl_membership(g, (struct kl_members){devs[0],devs[1],devs[2],0}))
		goto out;
	for (i = 0; i < ARRAY_SIZE(devs); i++) {
		struct iommu_fwspec *f = dev_iommu_fwspec_get(devs[i]);

		if (!f || f->num_ids != 1 || f->ids[0] != sid ||
		    f->iommu_fwnode != tcu || !device_iommu_mapped(devs[i]) ||
		    iommu_get_domain_for_dev(devs[i]) != d)
			goto out;
	}
	ret = 0;
out:
	iommu_group_put(g);
	return ret;
}
