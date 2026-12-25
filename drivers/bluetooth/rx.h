/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/skbuff.h>
/* HI1105 19e5:1105 -> chip_info_init_hi1103 -> EDMA D2H.
 * pcie_edma_host.c rx_ringbuf_supply. Hold one 32-buffer burst of
 * 64+1560 bytes in the native sk_buff queue. Reserve a private page per
 * buffer so the 32 KiB IOVA slots never share a physical data page.
 * No radio IOVA publication, producer update, doorbell or bus mastering. */
enum { KL_RX_LEN=64+1560, KL_RX_N=32 };
struct rx_burst {
 struct sk_buff_head q;
 __le64 shadow[KL_RX_N];
};
static int rx_return(struct pci_dev *ep,struct rx_burst *b,int rc)
{
 struct iommu_domain *d=iommu_get_domain_for_dev(&ep->dev);
 struct sk_buff *skb;
 unsigned int count=0;
 while((skb=skb_dequeue(&b->q))){
  dma_addr_t a=le64_to_cpu(b->shadow[count]);
  dma_unmap_single(&ep->dev,a,KL_RX_LEN,DMA_FROM_DEVICE);
  if(!d || iommu_iova_to_phys(d,a) || memchr_inv(skb->data,0,KL_RX_LEN))rc=-EIO;
  b->shadow[count++]=0;
  kfree_skb(skb);
 }
 pr_info("KL-RX withdrawn=%u pending=%u rc=%d\n",count,skb_queue_len(&b->q),rc);
 return rc;
}
static int rx_prepare(struct hw *h,struct pci_dev *ep,struct rx_burst *b)
{
 struct device *dev=&ep->dev;
 struct iommu_domain *d=iommu_get_domain_for_dev(dev);
 unsigned int i,j;
 skb_queue_head_init(&b->q);
 if(!d || d!=iommu_get_domain_for_dev(scan_parent) ||
    !up_now(h) || (readw(h->cfg+4)&7) || (readw(h->dbi+4)&7) ||
    ep->vendor!=0x19e5 || ep->device!=0x1105 || PAGE_SIZE!=4096)return -ENODEV;
 for(i=0;i<KL_RX_N;i++){
  struct sk_buff *s;
  dma_addr_t a;
  phys_addr_t pa;
  void *data=(void *)get_zeroed_page(GFP_KERNEL);
  if(!data)return -ENOMEM;
  s=build_skb(data,PAGE_SIZE);
  if(!s){free_page((unsigned long)data);return -ENOMEM;}
  if(skb_tailroom(s)<KL_RX_LEN || s->data!=data){kfree_skb(s);return -ENOSPC;}
  skb_put(s,KL_RX_LEN);
  pa=virt_to_phys(data);
  a=dma_map_single(dev,s->data,KL_RX_LEN,DMA_FROM_DEVICE);
  if(dma_mapping_error(dev,a)){kfree_skb(s);return -ENOMEM;}
  b->shadow[i]=cpu_to_le64(a);
  skb_queue_tail(&b->q,s);
  if(a<0x40000000 || a>0xbfff8000 || (a&0x7fff) ||
     iommu_iova_to_phys(d,a)!=pa || iommu_iova_to_phys(d,a+KL_RX_LEN-1)!=pa+KL_RX_LEN-1 ||
     iommu_iova_to_phys(d,a+PAGE_SIZE) || iommu_iova_to_phys(d,a+0x7000))return -ERANGE;
  for(j=0;j<i;j++)if(b->shadow[i]==b->shadow[j])return -EEXIST;
 }
 pr_info("KL-RX prepared=%u bytes=%u IOVA=strict private=1 BME=0\n",skb_queue_len(&b->q),KL_RX_LEN);
 return 0;
}
