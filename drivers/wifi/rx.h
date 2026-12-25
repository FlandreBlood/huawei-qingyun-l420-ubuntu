/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/kernel_read_file.h>
#include <linux/vmalloc.h>
static u8 kl_pa_pair[544];
#include "passive.h"
static u8 kl_sta_mac[6];
static unsigned int transfer,samples,initial,monitor;
static bool stop_air;
module_param(stop_air,bool,0600);
static unsigned int air_state;
module_param(air_state,uint,0400);
#include "packet.h"
#include "batch.h"
#include <linux/unaligned.h>
enum { KL_RX_LEN=64+1560, KL_RX_N=32, N_SLOTS=35 };
static_assert(KL_RX_N==32);

module_param(monitor,uint,0400);
module_param(initial,uint,0400);
module_param(samples,uint,0400);
module_param(transfer,uint,0400);
/* Private pages only. No skb metadata or other objects in these pages. */
struct rx_burst {
 void *page[N_SLOTS];
 __le64 shadow[N_SLOTS];
 struct device *dev;
 unsigned int nbatches,base,num,tx,rx,valid,results,last_tx[3],limit;
 unsigned int cal_count,cal_bytes,nonzero_chains,beacons,complete;
 bool ready_again,driving,unsafe,configuring;
 struct kl_intx *line;
 int irq;
};
static int rx_return(struct pci_dev *ep,struct rx_burst *b,int rc)
{
 struct iommu_domain *d=iommu_get_domain_for_dev(&ep->dev);
 unsigned int i,got=0,results=0;
 if(b->driving || b->unsafe){
  pr_err("KL-HCC quarantine: retaining pages until hardware quiesces\n");
  return -EBUSY;
 }
 for(i=0;i<b->num;i++){
  dma_addr_t a=le64_to_cpu(b->shadow[i]);
  u8 *p=b->page[i];
  dma_unmap_single(&ep->dev,a,PAGE_SIZE,i<KL_RX_N?DMA_FROM_DEVICE:DMA_TO_DEVICE);
  if(!d || iommu_iova_to_phys(d,a))rc=-EIO;
  if(i<KL_RX_N){
   if(memchr_inv(p+KL_RX_LEN,0,PAGE_SIZE-KL_RX_LEN))rc=-ERANGE;
   if(i<b->rx){
    unsigned int seq=last_rx(i,b->rx);
    int r=seq<b->base?(envelope(p,KL_RX_LEN)<0?-1:0):decode_one(p,KL_RX_LEN,seq-b->base,samples);
    if(r<0)rc=-EPROTO;
    else results|=r;
    got++;
   }else if(memchr_inv(p,0,KL_RX_LEN))rc=-EPROTO;
  }else if(i==KL_RX_N && b->configuring){
   if(memchr_inv(p,0,PAGE_SIZE))rc=-EIO;
  }else{
   u8 expect[128]={};
   encode(expect,b->last_tx[i-KL_RX_N],samples);
   if(memcmp(p,expect,sizeof(expect)) || memchr_inv(p+128,0,PAGE_SIZE-128))rc=-EIO;
  }
  memzero_explicit(p,PAGE_SIZE);
  free_page((unsigned long)p);
 }
 if(got!=min_t(unsigned int,b->rx,KL_RX_N) || b->valid!=b->rx || results!=b->results)rc=-EPROTO;
 pr_info("KL-HCC withdrawn=%u pending=0 tx=%u rx=%u seen=%u results=%x rc=%d\n",b->num,b->tx,b->rx,b->valid,results,rc);
 return rc;
}
static int rx_prepare(struct hw *h,struct pci_dev *ep,struct rx_burst *b)
{
 struct device *dev=&ep->dev;
 struct iommu_domain *d=iommu_get_domain_for_dev(dev);
 unsigned int i,j;
 if(!d || d!=iommu_get_domain_for_dev(scan_parent) || d->type!=IOMMU_DOMAIN_DMA ||
    !d->geometry.force_aperture || d->geometry.aperture_start!=0x40000000 ||
    d->geometry.aperture_end!=0xbfffffff || !up_now(h) || (readw(h->cfg+4)&7) ||
    (readw(h->dbi+4)&7) || ep->vendor!=0x19e5 || ep->device!=0x1105 ||
    PAGE_SIZE!=4096 || transfer>2)return -ENODEV;
 b->dev=dev;
 b->last_tx[1]=1;b->last_tx[2]=samples+1;
 for(i=0;i<N_SLOTS;i++){
  dma_addr_t a;
  phys_addr_t pa;
  void *data=(void *)get_zeroed_page(GFP_KERNEL);
  if(!data)return -ENOMEM;
  if(i>=KL_RX_N)encode(data,b->last_tx[i-KL_RX_N],samples);
  pa=virt_to_phys(data);
  a=dma_map_single(dev,data,PAGE_SIZE,i<KL_RX_N?DMA_FROM_DEVICE:DMA_TO_DEVICE);
  if(dma_mapping_error(dev,a)){free_page((unsigned long)data);return -ENOMEM;}
  b->shadow[i]=cpu_to_le64(a);b->page[i]=data;b->num++;
  if(a<0x40000000 || a>0xbfff8000 || (a&0x7fff) ||
     iommu_iova_to_phys(d,a)!=pa || iommu_iova_to_phys(d,a+4095)!=pa+4095)return -ERANGE;
  for(j=1;j<8;j++)if(iommu_iova_to_phys(d,a+j*PAGE_SIZE))return -ERANGE;
  for(j=0;j<i;j++)if(b->shadow[i]==b->shadow[j])return -EEXIST;
 }
 pr_info("KL-HCC private=%u IOVA=strict pad=7 BME=0\n",b->num);
 return 0;
}
