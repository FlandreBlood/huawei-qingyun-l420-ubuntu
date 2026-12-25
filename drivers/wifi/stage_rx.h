/* SPDX-License-Identifier: GPL-2.0-only */
/* Hi1105 V100, PCI MASTER starts cleared on both sides. Share only valid
 * queue slots. Once the producer moves, never rewind live EP state.
 * Power off the EP after close and before reuse. No data doorbell at this stage.
 * See pcie_edma_host.c oal_pcie_rx_ringbuf_supply. */
static bool rx_idle(struct wi *w,void __iomem *q)
{
 return w_up(w) && readl(w->pci+0x2e4)==0x20038168 &&
  !readl(q+8) && !readl(q+12) && readl(q+16)==1024 && readl(q+20)==0x30008 &&
  readl(q+24)==0x20038328 && !readl(q+28);
}
static int rx_shadow(struct wi *w,void __iomem *q)
{
 struct rx_burst *b=w->h->burst;
 void __iomem *slot=w_ram(w,0x20038328,1024);
 u32 old[KL_RX_N*2],v[KL_RX_N*2];
 int i,rc=-EIO;
 if(!b || !slot || b->num!=N_SLOTS || !rx_idle(w,q))return -EINVAL;
 for(i=0;i<KL_RX_N;i++){
  u64 a=le64_to_cpu(b->shadow[i]);
  if((a&0x7fff)||a<0x40000000 || a>0xbfff8000)return -ERANGE;
  v[2*i]=lower_32_bits(a);
  v[2*i+1]=upper_32_bits(a);
 }
 for(i=0;i<ARRAY_SIZE(old);i++)old[i]=readl(slot+i*4);
 if(!rx_idle(w,q))return -ENOLINK;
 for(i=0;i<ARRAY_SIZE(old);i++)if(readl(slot+i*4)!=old[i])return -EBUSY;
 if(!rx_idle(w,q))return -ENOLINK;
 for(i=0;i<ARRAY_SIZE(v);i++)writel(v[i],slot+i*4);
 if(!rx_idle(w,q))return -ENOLINK;
 for(i=0;i<ARRAY_SIZE(v);i++)if(readl(slot+i*4)!=v[i])break;
 if(i==ARRAY_SIZE(v)){
  if(!rx_idle(w,q))return -EIO;
  wmb();
  writel(sizeof(v),q+12);
  if(!w_up(w) || readl(q+12)!=sizeof(v))return -EIO;
  pr_info("KL-D2H posted=%u width=8 wr=%u BME=0\n",KL_RX_N,readl(q+12));
  return 0;
 }
 if(!rx_idle(w,q))return -ENOLINK;
 for(i=0;i<ARRAY_SIZE(old);i++)writel(old[i],slot+i*4);
 if(!rx_idle(w,q))return -ENOLINK;
 for(i=0;i<ARRAY_SIZE(old);i++)if(readl(slot+i*4)!=old[i])return -EIO;
 pr_info("KL-D2H paired=%d width=8 restored=1 rd=wr=0 BME=0 rc=%d\n",KL_RX_N,rc);
 return rc;
}
