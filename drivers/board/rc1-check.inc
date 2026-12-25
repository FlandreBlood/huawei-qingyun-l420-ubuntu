/* Do not deassert any resets or touch the link during the gate test.
 * Require exact preflight for this boot profile including live USB.
 * Always release the same clock references in reverse order. */
static bool check;
module_param(check,bool,0400);
MODULE_PARM_DESC(check,"Test and release RC1 leaves while RC1 is reset");
static int leaf_test(void)
{
 struct clk *held[ARRAY_SIZE(gates)]={};
 void __iomem *reset, *noc;
 u32 before=readl(regs+0xc),mask=0,live=0;
 int ret=-EBUSY,i,n=0;
 if (allow || before!=0x048601f3) return -EBUSY;
 reset=ioremap(0xf8481028,4);
 if (!reset) return -ENOMEM;
 noc=ioremap(0xfff01380,12);
 if (!noc) {iounmap(reset);return -ENOMEM;}
 if (readl(reset)!=0x01fffb89 ||
   !(readl(noc)&readl(noc+4)&readl(noc+8)&BIT(11))) goto out;
 for (i=0;i<ARRAY_SIZE(gates);i++) {
  held[i]=clk_get_sys("l420-rc1",gates[i].name);
  if (IS_ERR(held[i])) {ret=PTR_ERR(held[i]);held[i]=NULL;goto out;}
 }
 allow=true;
 for (i=0;i<ARRAY_SIZE(gates);i++) {
  ret=clk_prepare_enable(held[i]);
  if (ret) break;
  n++;
  mask|=BIT(gates[i].bit);
  live=readl(regs+0xc);
  if (live!=(before|mask)) {ret=-EIO;break;}
 }
 /* pcie-may.c pcie_hp_debounce_clk_gt() uses dedicated W1S/W1C bits.
  * Compare with the complete working 5.4 gate status without touching the PHY. */
 if (!ret && live==0x04e673f3) {
  const u32 hp_debounce=BIT(10)|BIT(11);
  u32 seen;
  writel(hp_debounce,regs);
  if (readl_poll_timeout_atomic(regs+0xc,seen,seen==0x04e67ff3,1,100)) ret=-EIO;
  writel(hp_debounce,regs+4);
  if (readl_poll_timeout_atomic(regs+0xc,mask,mask==live,1,100)) ret=-EIO;
  pr_info("L420 RC1 HP/debounce: full=%08x target=04e67ff3 returned=%08x status=%d\n",
          seen,mask,ret);
  mask=live^before;
 }
 while (n) clk_disable_unprepare(held[--n]);
 allow=false;
 if (readl(regs+0xc)!=before || readl(reset)!=0x01fffb89 ||
    !(readl(noc)&readl(noc+4)&readl(noc+8)&BIT(11))) ret=-EIO;
 pr_info("L420 RC1 leaves: mask=%08x before=%08x on=%08x restored=%08x status=%d\n",
         mask,before,live,readl(regs+0xc),ret);
out:
 for (i=0;i<ARRAY_SIZE(gates);i++) if (held[i]) clk_put(held[i]);
 iounmap(noc);
 iounmap(reset);
 return ret;
}
