/* SPDX-License-Identifier: GPL-2.0-only */
/* The same invariants as the KVM fixture, with a real EP DMA device
 * and without exposing an IOVA to the radio or enabling bus mastering. */
static int kl_group_pages(struct hw *x,struct pci_dev *rp,struct pci_dev *ep)
{
 struct device *v[]={scan_parent,&rp->dev,&ep->dev};
 struct iommu_domain *d=iommu_get_domain_for_dev(scan_parent);
 struct device *dev=&ep->dev;
 int i,j;
 void *buf;
 if(!dev->dma_iommu || !d || !up_now(x) || readl(x->cfg+4)&7 ||
    readl(x->dbi+4)&7 || dma_set_mask_and_coherent(dev,DMA_BIT_MASK(32))) return -ENODEV;
 buf=(void *)get_zeroed_page(GFP_KERNEL);
 if(!buf)return -ENOMEM;
 for(i=0;i<64;i++){
  dma_addr_t a=dma_map_single(dev,buf,PAGE_SIZE,DMA_TO_DEVICE);
  if(dma_mapping_error(dev,a)) break;
  for(j=0;j<3;j++)
   if(iommu_iova_to_phys(iommu_get_domain_for_dev(v[j]),a)!=virt_to_phys(buf))break;
  if((a&0x7fff) || a<0x40000000 || a>0xbfff8000 ||
     iommu_iova_to_phys(d,a+PAGE_SIZE) || iommu_iova_to_phys(d,a+0x7000)) j=-1;
  dma_unmap_single(dev,a,PAGE_SIZE,DMA_TO_DEVICE);
  if(j!=3 || iommu_iova_to_phys(d,a) || !up_now(x) || readl(x->cfg+4)&7 || readl(x->dbi+4)&7)break;
 }
 free_page((unsigned long)buf);
 pr_info("KL-GROUP EP DMA API pages=%d members=3 sid=15 padding=unmapped BME=0\n",i);
 return i==64?0:-EIO;
}
