// SPDX-License-Identifier: GPL-2.0-only
/* Permanent for this boot once attached. No attempt to power down an
 * owned SMMU with a live firmware link or published PCI devices. */
#include <linux/dma-mapping.h>
#include <linux/iommu.h>
#include <linux/kthread.h>
#include "../../bluetooth/action.h"
extern int klvv_tcu3_start(struct platform_device *,struct module *,int (*)(struct platform_device *));
static struct platform_device *host,*target;
static struct stage *working;
static int result=-EINPROGRESS;
module_param(result,int,0400);

static int isolated(struct platform_device *dev)
{
 struct stage *x=working;
 unsigned int i;
 if(!x || dev!=target || !stopped(x) || readl(x->lp)!=3 || (readl(x->lp+4)&0x11)!=0x11 ||
    readl(x->crg+0x68)!=0xfc02 || readl(x->crg+0x1c)!=0x102d3e ||
    readl(x->hs+0x604) || readl(x->hs+0x608) || readl(x->id+0x44)!=BIT(20) ||
    readl(x->tbu)!=0x10100f02 || readl(x->tbu+4))return -EBUSY;
 for(i=0;i<16;i++)if(readl(x->atu+0x104+i*0x200)&BIT(31))return -EBUSY;
 return 0;
}
static int other(struct device *d,void *data){return d==data?0:-EXDEV;}
static int attach(struct stage *x)
{
 struct device *h=&host->dev;
 struct iommu_domain *dom;
 struct iommu_fwspec *spec;
 struct iommu_group *group;
 int rc;
 u32 v;
 if(!stopped(x) || readl(x->id+0x44) || readl(x->id+0x20) ||
    readl(x->id+0x24) || readl(x->tbu)!=0x10100f02 || readl(x->tbu+4))return -EBUSY;
 writel(BIT(31)|BIT(20),x->id+0x44);
 if(readl_poll_timeout(x->id+0x44,v,v==BIT(20),1,3000))return -ETIMEDOUT;
 working=x;
 rc=klvv_tcu3_start(target,THIS_MODULE,isolated);
 pr_info("KL-E0 TCU3 register=%d CR0=%x ACK=%x\n",rc,readl(x->id+0x20),readl(x->id+0x24));
 if(rc)return rc;
 if(isolated(target) || readl(x->id+0x20)!=0x1d || readl(x->id+0x24)!=0x1d)return -EIO;
 dom=iommu_get_domain_for_dev(h);
 spec=dev_iommu_fwspec_get(h);
 if(!dom || dom->type!=IOMMU_DOMAIN_DMA || !spec || spec->num_ids!=1 || spec->ids[0]!=14 ||
    spec->iommu_fwnode!=dev_fwnode(&target->dev) || h->driver || !device_iommu_mapped(h) ||
    h->iommu->require_direct || !h->dma_iommu || dma_get_mask(h)!=DMA_BIT_MASK(32) ||
    dom->geometry.aperture_start!=0x40000000 || dom->geometry.aperture_end!=0xbfffffff ||
    !dom->geometry.force_aperture)return -EXDEV;
 group=iommu_group_get(h);
 if(!group)return -ENODEV;
 rc=-EBUSY;
 if(!iommu_group_dma_owner_claimed(group) && !iommu_group_for_each_dev(group,h,other)){
  pr_info("KL-E0 strict SID14 group=%d aperture=40000000-bfffffff\n",iommu_group_id(group));
  rc=page_test(h,dom);
 }
 iommu_group_put(group);
 if(rc || isolated(target))return rc?:-EBUSY;
 writel(0x01000e00,x->hs+0x604);
 if(readl(x->hs+0x604)!=0x01000e00)return -EIO;
 writel(0x01000e00,x->hs+0x608);
 if(readl(x->hs+0x608)!=0x01000e00 || !stopped(x))return -EIO;
 writel(0x10100f03,x->tbu);
 rc=readl_poll_timeout(x->tbu+4,v,v==0xf03,1,3000);
 pr_info("KL-E0 SID=%x/%x TBU=%x/%x idle=%d rc=%d\n",readl(x->hs+0x604),readl(x->hs+0x608),
         readl(x->tbu),v,stopped(x),rc);
 return rc || !stopped(x) || readl(x->tbu)!=0x10100f03 ? -EIO:0;
}
