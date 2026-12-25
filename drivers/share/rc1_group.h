/* SPDX-License-Identifier: GPL-2.0-only */
/* A membership check for the KLVV fixed topology. Caller owns references
 * and serializes removal. Never treat this as authorization to start DMA.
 * No SID programming. Does not replace the single-device test for QEMU. */
#include <linux/iommu.h>
struct kl_members {
 struct device *controller, *bridge, *endpoint;
 unsigned long seen;
};
static int kl_member(struct device *dev, void *data)
{
 struct kl_members *m=data;
 unsigned int bit;
 if (dev==m->controller) bit=0;
 else if (dev==m->bridge) bit=1;
 else if (dev==m->endpoint) bit=2;
 else return -EXDEV;
 if (test_and_set_bit(bit,&m->seen)) return -EEXIST;
 return 0;
}
static int kl_membership(struct iommu_group *group,struct kl_members m)
{
 int ret;
 if (!group || !m.controller || !m.bridge || !m.endpoint ||
     m.controller==m.bridge || m.controller==m.endpoint ||
     m.bridge==m.endpoint) return -EINVAL;
 m.seen=0;
 ret=iommu_group_for_each_dev(group,&m,kl_member);
 if (ret) return ret;
 return m.seen==7 ? 0:-ENODEV;
}
