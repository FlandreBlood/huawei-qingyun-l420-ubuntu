/* SPDX-License-Identifier: GPL-2.0-only */
/* 19e5:1105 firmware fe3923de, unwrapped 32-bit control queues.
 * Posted slots, no bus master enable or traffic. */
static int host_ready(struct wi *w,void __iomem *in,void __iomem *out,
                      void __iomem *rx,void __iomem *tx)
{
 int i,n=atomic_read(&falling);
 if(!w_up(w) || readl(out+8) || readl(out+12) ||
    readl(in+8)!=4 || readl(in+12)!=4)return -EPROTO;
 writel(17,tx);
 if(readl(tx)!=17 || !w_up(w))return -EIO;
 writel(4,out+12);
 if(readl(out+12)!=4 || !w_up(w))return -EIO;
 writel(BIT(4),w->pci+0x2d4);
 for(i=0;i<500;i++){
  usleep_range(800,1200);
  if(!w_up(w))return -ENOLINK;
  if(readl(in+12)!=4 && readl(out+8)==4)break;
 }
 pr_info("KL-READY tx=17 rd=%u rxwr=%u response=%u gpio_edges=%d polls=%d\n",
  readl(out+8),readl(in+12),readl(in+12)==8?readl(rx+4):~0U,atomic_read(&falling)-n,i);
 if(i==500 || readl(in+12)!=8 || readl(in+8)!=4 || readl(rx+4)!=17)return -EPROTO;
 writel(8,in+8);
 if(readl(in+8)!=8)return -EIO;
 for(i=0;i<100;i++){
  usleep_range(800,1200);
  if(!w_up(w))return -ENOLINK;
  if(!w_active())break;
 }
 pr_info("KL-READY host and device control acknowledged; wake=%d BME=0\n",w_active());
 return 0;
}
