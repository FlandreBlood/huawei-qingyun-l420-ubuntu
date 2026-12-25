// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/dma-mapping.h>
#include <linux/iommu.h>
#include "../share/native.h"
bool kl_rc1_enabled;
static int only(struct device *dev,void *data){return dev==data?0:-EXDEV;}
static int child(struct device *dev,void *data){return -EBUSY;}
#include "action.h"
static struct hw *tbu_live;
#include "test.h"
static int host_check(struct device *h,struct device *t)
{
 struct iommu_fwspec *f=dev_iommu_fwspec_get(h);
 struct iommu_group *g;
 struct iommu_domain *d;
 int ret=-EXDEV;
 if (h->driver || !t->driver || strcmp(t->driver->name,"klvv-tcu4") ||
     strcmp(dev_name(h),"efc00000.pcie_kport_rc") ||
     strcmp(dev_name(t),"f8500000.smmuv3_hsdt1") ||
     !kl_host(h->of_node) || !kl_tcu(t->of_node) ||
     !f || f->num_ids!=1 || f->ids[0]!=15 || f->iommu_fwnode!=of_fwnode_handle(t->of_node) ||
     device_for_each_child(h,NULL,child) || !device_iommu_mapped(h) ||
     h->iommu->require_direct) return -ENODEV;
 g=iommu_group_get(h);
 if(!g) return -ENODEV;
 d=iommu_get_domain_for_dev(h);
 if(!d || d->type!=IOMMU_DOMAIN_DMA || iommu_group_for_each_dev(g,h,only)) goto out;
 pr_info("KL-HOST single unbound RC1 sid=%u group=%d claimed=%d dma=%d mask=%llx aperture=%llx..%llx force=%d\n",
         f->ids[0],iommu_group_id(g),iommu_group_dma_owner_claimed(g),h->dma_iommu,
         dma_get_mask(h),d->geometry.aperture_start,d->geometry.aperture_end,d->geometry.force_aperture);
 ret=0;

 if(iommu_group_dma_owner_claimed(g) || !h->dma_iommu || dma_get_mask(h)!=DMA_BIT_MASK(32) ||
    d->geometry.aperture_start!=0x40000000 || d->geometry.aperture_end!=0xbfffffff ||
    !d->geometry.force_aperture) {ret=-EBUSY;goto out;}
 ret=page_test(h,d);
 scan_parent=h;scan_iommu=f->iommu_fwnode;
 if(!ret) ret=tbu_step(tbu_live);
 scan_parent=NULL;scan_iommu=NULL;
 if(device_for_each_child(h,NULL,child) || iommu_group_for_each_dev(g,h,only)){ret=-EBUSY;goto out;}
 {
  /* Last unbound member only. Kernel IOMMU core blocks the STE,
   * removes the master and frees the domain before TCU teardown. */
  iommu_group_remove_device(h);
  if(h->iommu_group || h->iommu || h->dma_iommu) ret=-EIO;
  pr_info("KL-HOST RC1 released rc=%d\n",ret);
 }
out:
 iommu_group_put(g);
 return ret;
}
static int exercise_and_drop(void)
{
 struct device_node *hn,*tn;
 struct platform_device *h,*t;
 int rc=-ENODEV;

 kl_rc1_enabled=true;
 hn=of_find_node_by_path("/pcie_kport_rc@0xefc00000");
 tn=of_find_node_by_path("/smmuv3_hsdt1");
 h=hn?of_find_device_by_node(hn):NULL;
 t=tn?of_find_device_by_node(tn):NULL;
 if(h && t && device_trylock(&t->dev)){
  if(device_trylock(&h->dev)){
   rc=host_check(&h->dev,&t->dev);
   device_unlock(&h->dev);
  }
  device_unlock(&t->dev);
 }
 if(h) put_device(&h->dev);
 if(t) put_device(&t->dev);
 of_node_put(tn);of_node_put(hn);
 return rc;
}
