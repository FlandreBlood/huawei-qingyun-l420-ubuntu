/* SPDX-License-Identifier: GPL-2.0-only */
/* Only record envelope metadata during WLAN configuration. Never log
 * device payload bytes or calibration data. Retain ownership until IDLE. */
#include "receive.h"
#include "stats.h"
static int kl_reap(struct wi *w,void __iomem *r)
{
 struct rx_burst *b=w->h->burst;
 void __iomem *post=w_ram(w,0x20038328,1024);
 unsigned int i;
 if(!r || !post || !capacity(b->rx,b->valid))return -EPROTO;
 if(readl(r+8)<8*b->rx)return 0;
  if(b->valid<b->rx)b->nbatches++;
  for(i=b->valid;i<b->rx;i++){
   dma_addr_t a=le64_to_cpu(b->shadow[rx_index(i)]);
   u8 *p=b->page[rx_index(i)];
   int n;
   void __iomem *item=post+rx_offset(256+8*i);
   if(readl(r+12)!=256+8*i || readl(r+24)!=0x20038328 || readl(r+16)!=1024)return -EPROTO;
   dma_rmb();
   dma_sync_single_for_cpu(b->dev,a,PAGE_SIZE,DMA_FROM_DEVICE);
   n=envelope(p,KL_RX_LEN);
   /* Only decode known metadata. Returned calibration stays on the board. */
   if(n>=0 && !p[0] && p[2]<=56 && p[5+p[2]]==4 && p[6+p[2]]==4 && !p[7+p[2]])
    n=notice(p,KL_RX_LEN);
   if(memchr_inv(p+KL_RX_LEN,0,PAGE_SIZE-KL_RX_LEN))n=-ERANGE;
   if(i<48)pr_info("KL-REPORT idx=%u class=%02x seq=%u pad=%u n=%d\n",i,p[0],p[1],p[2],n);
   if(n>=0 && p[0] && armed>=6)control_rx++;
   if(n>=0 && !p[0] && p[2]<=56){
    const u8 *x=p+5+p[2];
    if(x[0]==4 && x[1]==4 && !(x[2]&15) && n>=4){
     const u8 *msg=p+64+((p[3]>>2)&3);
     if(x[2]==16 && get_unaligned_le16(msg)==483)kl_decode_stat(msg,n);
     pr_info("KL-SYNC id=%u bytes=%u hcc=%d\n",get_unaligned_le16(msg),get_unaligned_le16(msg+2),n);
    }
    if(sta_receive(b,x,p+64+((p[3]>>2)&3),n))n=-EPROTO;
    if(n>=8 && x[0]==13 && x[1]==2){
     const u8 *msg=p+64+((p[3]>>2)&3);
     u32 idx=get_unaligned_le32(msg);
     if(idx<512)pr_info("KL-FRAG event=%u sub=%u index=%u payload=%d\n",x[0],x[1],idx,n-4);
    }
    if(i<48)pr_info("KL-FRW event=%u sub=%u chip=%u dev=%u vap=%u len=%d\n",
     x[0],x[1],x[2]&3,(x[2]>>2)&3,x[2]>>4,n);
   }
   dma_sync_single_for_device(b->dev,a,PAGE_SIZE,DMA_FROM_DEVICE);
   if(n<0 || !moving(w))return -EBADMSG;
   writel(lower_32_bits(a),item);
   writel(upper_32_bits(a),item+4);
   if(readl(item)!=lower_32_bits(a) || readl(item+4))return -EIO;
   dma_wmb();
   writel(256+8*(i+1),r+12);
   if(readl(r+12)!=256+8*(i+1))return -EIO;
   b->valid++;
  }
 return 0;
}
static int reports(struct wi *w,void __iomem *r,unsigned int sent)
{
 struct rx_burst *b=w->h->burst;
 void __iomem *post=w_ram(w,0x20038328,1024);
 void __iomem *in=r+96,*rx=w_ram(w,0x20038ba8,128);
 unsigned int j,settle=0;
 int rc;
 if(!post || !rx)return -ENODEV;
 unsigned long deadline=jiffies+msecs_to_jiffies(monitor*1000);

 pr_info("KL-STREAM start seconds=%u posted=32\n",monitor);
 for(j=0;j<18000;j++){
  usleep_range(400,600);
  rc=service_data(w,sent,0);
  if(rc || !moving(w))return rc?:-EIO;
  if(!b->ready_again && readl(in+12)!=8){
   u32 id=readl(rx+8);
   pr_info("KL-CTRL after_ini wr=%u id=%u\n",readl(in+12),id);
   if(readl(in+8)!=8 || readl(in+12)!=12 || id || readl(in+24)!=0x20038ba8)return -EPROTO;
   writel(12,in+8);
   if(readl(in+8)!=12)return -EIO;
   b->ready_again=true;
  }
  if(!capacity(b->rx,b->valid))return -EOVERFLOW;
  if(readl(r+8)!=b->rx*8)continue; /* wait for matching completions */

  rc=kl_reap(w,r);if(rc)return rc;
  if(sent>=59 && ks.done==1)settle++;
  if((time_after_eq(jiffies,deadline) || settle>=180 || (sent==54 && initial>54 && b->ready_again && b->cal_count==30 && j>400)) && readl(r+8)==b->rx*8 && !w_active())break;
 }
 pr_info("KL-STREAM done recycled=%u batches=%u loops=%u\n",b->valid,b->nbatches,j);
 pr_info("KL-STA sent=%u reports=%u completion=%u cal=%u bytes=%u ready=%u\n",sent,b->beacons,b->complete,b->cal_count,b->cal_bytes,b->ready_again);
 if(sent>=59)pr_info("KL-REPORT idle rx=%u rd=%u wr=%u irq=%u ready=%u wake=%d\n",b->rx,readl(r+8),readl(r+12),atomic_read(&b->line->count),b->ready_again,w_active());
 if(j==18000 || readl(r+8)!=b->rx*8 || readl(r+12)!=256+b->valid*8 ||
    b->valid!=b->rx || !moving(w))return -EPROTO;
 b->base=b->rx;
 return 0;
}
