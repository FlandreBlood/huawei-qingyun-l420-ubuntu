/* SPDX-License-Identifier: GPL-2.0-only */
/* In this fixture the host has no driver or children, bus-mastering is
 * disabled, and the TBU is disconnected. No address reaches an endpoint. */
static int page_test(struct device *h, struct iommu_domain *d)
{
 struct page *page=alloc_page(GFP_KERNEL|__GFP_ZERO);
 phys_addr_t pa;
 int rc=0,i;
 if(!page) return -ENOMEM;
 pa=page_to_phys(page);
 for(i=0;i<64;i++){
  dma_addr_t a=dma_map_page(h,page,0,PAGE_SIZE,DMA_TO_DEVICE);
  if(dma_mapping_error(h,a)){rc=-ENOMEM;break;}
  if(a<0x40000000 || a>0xc0000000ULL-PAGE_SIZE ||
     iommu_iova_to_phys(d,a)!=pa ||
     iommu_iova_to_phys(d,a+PAGE_SIZE-1)!=pa+PAGE_SIZE-1) rc=-EIO;
  dma_unmap_page(h,a,PAGE_SIZE,DMA_TO_DEVICE);
  if(iommu_iova_to_phys(d,a)) rc=-EIO;
  if(rc) break;
 }
 __free_page(page);
 pr_info("KL-HOST page mappings checked=%d unmap rc=%d no endpoint traffic\n",i,rc);
 return rc;
}
