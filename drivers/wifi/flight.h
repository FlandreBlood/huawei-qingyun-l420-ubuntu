/* SPDX-License-Identifier: GPL-2.0-only */
#include "match.h"
/* One fixed EP behind a strict isolated Kport. No changes to the normal
 * off-only enumeration, BAR and teardown guards. The root is opened last
 * before the endpoint, closed before returning to normal PIO checks. */
static bool data_l0(struct hw *h)
{
 return (readl(h->ctrl+0x400)&0x8020)==0x8020 &&
  (readl(h->ctrl+0x410)&63)==0x11 && (readw(h->dbi+0x82)&0x2bff)==0x2012;
}
static bool data_guard(struct hw *h)
{
 return readl(h->id+0x44)==BIT(20) && readl(h->id+0x20)==0x1d && readl(h->id+0x24)==0x1d &&
    readl(h->id+0x60)==readl(h->id+0x64) && readl(h->tbu)==0x10100f03 &&
    readl(h->tbu+4)==0xf03 && readl(h->hs+0x604)==0x1000f00 &&
    readl(h->hs+0x608)==0x1000f00 && !(readl(h->phy+0x400)&BIT(19)) &&
    !(readl(h->xw+0xaa0)&15) && (readl(h->crg+0x208)&1) &&
    readl(h->crg+0x28)==0x01ff9809 && !(readl(h->noc+8)&BIT(11)) &&
    data_l0(h) && readl(h->cfg)==0x110519e5;
}
static bool moving(struct wi *w)
{
 struct hw *h=w->h;
 return data_guard(h) && readw(h->dbi+4)==6 && readw(h->cfg+4)==6 &&
  readl(w->pci+0x2e4)==0x20038168;
}
static int drain_pair(struct wi *w,bool rx)
{
 struct rx_burst *b=w->h->burst;
 void __iomem *p=w->pci+(rx?0x800:0x818);
 unsigned int j=rx?rx_index(b->rx):tx_index(b->tx,samples);
 u32 n[2];u64 a[2],expect;
 int i;
 if(b->configuring && !rx){if(b->tx>=b->limit)return -EPROTO;j=0;}
 if(rx?(b->configuring?!capacity(b->rx,b->valid):b->rx>b->base+samples):(b->configuring?b->tx>=b->limit:b->tx>samples+1))return -EOVERFLOW;
 expect=le64_to_cpu(b->shadow[rx?j:KL_RX_N+j]);
 for(i=0;i<2;i++,p+=12){
  if(!moving(w))return -ENOLINK;
  n[i]=readl(p);
  a[i]=readl(p+4);
  a[i]|=(u64)readl(p+8)<<32;
 }
 if(b->configuring && rx){
  int count=batch_count(n[0],n[1],b->rx-b->valid);
  if(b->rx<48)pr_info("KL-BATCH prior=%u descriptors=%u/%u count=%d\n",b->rx,n[0],n[1],count);
  if(count<1 || !capacity(b->rx+count,b->valid))return -EOVERFLOW;
  for(i=0;i<2;i++){
   unsigned int first=b->rx+(i?n[0]/2:0);
   if(n[i] && a[i]!=le64_to_cpu(b->shadow[rx_index(first)])){
    int k;for(k=0;k<KL_RX_N;k++)if(a[i]==le64_to_cpu(b->shadow[k]))break;
    pr_err("KL-BATCH channel=%d expect=%u got=%d\n",i,rx_index(first),k);return -EPROTO;
   }
  }
  b->rx+=count;
  return 0;
 }
 if(!b->configuring && (b->tx<=3 || b->tx>=samples+1 || !(b->tx%32)))pr_info("KL-PAIR rx=%u j=%u count=%u/%u match=%d\n",rx,j,n[0],n[1],
         account(n[0],a[0],n[1],a[1],expect));
 if(!account(n[0],a[0],n[1],a[1],expect))return -EPROTO;
 if(rx)b->rx++;else b->tx++;
 return 0;
}
static int kl_reap(struct wi *w,void __iomem *r);
#include "rx_budget.h"
static bool kl_data_online(void);
static unsigned int rx_slices,rx_fifo_events;
module_param(rx_slices,uint,0400);
module_param(rx_fifo_events,uint,0400);
static int service_data(struct wi *w,unsigned int need_tx,unsigned int need_rx)
{
 struct rx_burst *b=w->h->burst;
 u32 st=0,f=0;
 int j,rc=0;
 const unsigned int initial_rx=b->rx;
 for(j=0;j<250;j++){
  const unsigned int previous_rx=b->rx;
  struct events e;
  enum cause c;
  if(!moving(w))return -ENOLINK;
  st=readl(w->pci+0x2ec);f=readl(w->pci+0x478);
  /* msg_fifo_stat exposes only 16 status bits. Bits 16/17 can
   * be nonzero while the EP pushes consecutive RX completions.
   * Keep the unplug, abort, impossible FIFO and full idle checks. */
  if((f&0x30000) && !(f>>18) && b->configuring && (f&10)==0){
   rx_fifo_events++;f&=0xffff;
  }
  c=decode(st,f,&e);
  if(c>=ABORT || !data_status(st)){rc=-EIO;break;}
  if(e.done){
   writel(e.done,w->pci+0x2f0);
   readl(w->pci+0x2e4);
  }
  if(e.pairs&2){rc=drain_pair(w,false);if(rc)break;}
  if(e.pairs&1){
   rc=drain_pair(w,true);if(rc)break;
   if(b->configuring){
    rc=kl_reap(w,w_ram(w,0x200381b8,160));if(rc)break;
   }
  }
  if(c==IDLE && !st && f==0xaaaa){
   if(atomic_read(&b->line->gated)){
    synchronize_irq(b->irq);
    atomic_set(&b->line->gated,0);enable_irq(b->irq);
   }
   if(b->tx==need_tx && (b->configuring || b->rx==b->base+need_rx))break;
  }
  if(atomic_read(&b->line->count)>0x3fffffff){rc=-EOVERFLOW;break;}
  if(c==COMPLETION && e.pairs==1 && !e.half &&
     kl_rx_slice(b->configuring && kl_data_online(),
       j+1,st,f,b->tx,need_tx,initial_rx,previous_rx,b->rx,b->valid)){
   rx_slices++;
   cond_resched();
   return 0;
  }
  usleep_range(250,400);
 }
 if(j==250)rc=-ETIMEDOUT;
 if(rc || (!b->configuring && need_tx<=3) || (!b->configuring && need_tx>samples) || (!b->configuring && !(need_tx%32)))pr_info("KL-DONE loops=%d st=%x fifo=%x irq=%d tx=%u rx=%u rc=%d\n",
  j,st,f,atomic_read(&b->line->count),b->tx,b->rx,rc);
 return rc;
}
static int stop_data(struct wi *w)
{
 struct hw *h=w->h;
 struct rx_burst *b=h->burst;
 int tries;
 u16 pending=0xffff;
 /* Keep mappings and the host domain pinned on a failed drain. */
 if(data_l0(h) && readl(h->cfg)==0x110519e5){
  writew(2,h->cfg+4);
  if(readw(h->cfg+4)==2)
   for(tries=0;tries<200 && data_l0(h);tries++){
    pending=readw(h->cfg+0x7a);
    if(!(pending&0x20))break;
    usleep_range(200,300);
   }
 }
 writew(2,h->dbi+4);
 readw(h->dbi+4);
 usleep_range(2000,3000);
 if(!w_up(w) || (pending&0x20) || (readw(h->cfg+0x7a)&0x20)){
  b->unsafe=true;
  pr_err("KL-HCC cannot prove drain, pages retained\n");
  return -EBUSY;
 }
 b->driving=false;
 if(b->configuring){
  dma_addr_t a=le64_to_cpu(b->shadow[KL_RX_N]);
  dma_sync_single_for_cpu(b->dev,a,PAGE_SIZE,DMA_TO_DEVICE);
  memzero_explicit(b->page[KL_RX_N],PAGE_SIZE);
  dma_sync_single_for_device(b->dev,a,PAGE_SIZE,DMA_TO_DEVICE);
 }
 dma_rmb();
 pr_info("KL-HCC stopped root=%u ep=%u outstanding=0 devsta=%x\n",
  readw(h->dbi+4),readw(h->cfg+4),pending);
 return 0;
}
#include "configure.h"
static bool kl_data_online(void)
{
 return READ_ONCE(air_state)==1 &&
       READ_ONCE(armed)==6 && READ_ONCE(notified) && READ_ONCE(active_keys[0]) &&
       !READ_ONCE(ended) && !READ_ONCE(stop_air) && !READ_ONCE(pending_join);
}
static int exchange(struct wi *w,void __iomem *r)
{
 void __iomem *q=r+32,*slot=w_ram(w,0x20038728,1024);
 struct hw *h=w->h;
 struct rx_burst *b=h->burst;
 void __iomem *post=w_ram(w,0x20038328,1024);
 unsigned int rounds=58;
 int rc=-EIO;
 if(!w_up(w) || !post || readl(r+12)!=256 || !slot || !data_guard(h) || !b || !b->line ||
   atomic_read(&b->line->count) || readl(q+8) || readl(q+12) || readl(r+8) ||
   readl(q+24)!=0x20038728 || readl(q+20)!=0x40010 ||
   readl(w->pci+0x2e8)!=0xc053 || readl(w->pci+0x478)!=0xaaaa ||
   readl(w->pci+0x2ec) || (readw(h->cfg+0x7a)&0x20))return -EBUSY;
 pr_info("KL-HCC mode=%u descriptors=%u stride=16 pending=0\n",transfer,rounds);
 if(!transfer)return 0;
 dma_wmb();
 b->driving=true;
 writew(6,h->dbi+4);
 if(readw(h->dbi+4)!=6 || !data_guard(h))goto stop;
 writew(6,h->cfg+4);
 if(!moving(w))goto stop;
 rc=configure(w,r,slot);
stop:
 if(stop_data(w))return -EIO;
 /* Avoid printk between the final empty sample and BME clear. */
 pr_info("KL-WMM ADDBA requests=%u declined=%u\n",ba_requests,ba_responses);
 pr_info("KL-WMM arp=%u/%u icmp=%u/%u ipv4=%u uni=%u group=%u dropped=%u fmt=%u opaque=%u\n",tx_arp,rx_arp,tx_icmp,rx_icmp,rx_ip,unicast_rx,group_rx,rx_drops,rx_fmt,opaque_rx);
 pr_info("KL-MANAGED summary port=%u pae=%u/%u network=%u/%u\n",active_keys[0],sent_pae,pae_rx,sent_ip,got_ip);
 pr_info("KL-AIR exit tx=%u rx=%u seen=%u scans=%u completions=%u rc=%d\n",
         b->tx,b->rx,b->valid,ks.round,b->complete,rc);
 pr_info("KL-HCC pointers h2d=%u/%u d2h=%u/%u rc=%d\n",readl(q+8),readl(q+12),readl(r+8),readl(r+12),rc);
 if(readl(q+8)!=16*b->tx || readl(q+12)!=16*b->tx || readl(r+8)!=8*b->rx || readl(r+12)!=8*(KL_RX_N+b->valid))return rc?:-EPROTO;
 return rc;
}
