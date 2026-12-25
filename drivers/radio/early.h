/* SPDX-License-Identifier: GPL-2.0-only */
/* Only the cold, isolated RC1 configuration. Never release the datapath. */
static int early_config(struct hw *h)
{
 static const u32 cold[]={0x639e,0x10119,0x20003,0,0x40200000,0x2005,0x10119};
 u32 save[ARRAY_SIZE(cold)],seen[ARRAY_SIZE(cold)];
 int i,j,n=0,ret=0;
 for(i=0;i<ARRAY_SIZE(cold);i++){
  const struct kl_apb_op *op=&kl_may_apb[i];
  if(op->phase!=EARLY_APB || readl((op->phy?h->phy:h->ctrl)+op->off)!=cold[i])
   return -EBUSY;
 }
 for(i=0;i<ARRAY_SIZE(cold);i++){
  const struct kl_apb_op *op=&kl_may_apb[i];
  void __iomem *reg=(op->phy?h->phy:h->ctrl)+op->off;
  u32 prev=cold[i];
  for(j=0;j<i;j++)
   if(op->phy==kl_may_apb[j].phy && op->off==kl_may_apb[j].off) prev=seen[j];
  save[i]=readl(reg);
  if(save[i]!=prev){ret=-EBUSY; break;}
  seen[i]=kl_apb_value(op,prev);
  if(seen[i]!=prev) writel(seen[i],reg);
  n++;
  if(readl(reg)!=seen[i]){ret=-EIO;break;}
 }
 while(n){
  const struct kl_apb_op *op=&kl_may_apb[--n];
  void __iomem *reg=(op->phy?h->phy:h->ctrl)+op->off;
  u32 v=readl(reg);
  if(v!=save[n]) writel((v&~op->mask)|(save[n]&op->mask),reg);
  if(readl(reg)!=save[n]) ret=-EIO;
 }
 pr_info("KL-EARLY RC1 completed=%d rollback rc=%d\n",i,ret);
 return ret;
}
