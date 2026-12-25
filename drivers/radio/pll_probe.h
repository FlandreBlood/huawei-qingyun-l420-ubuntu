/* SPDX-License-Identifier: GPL-2.0-only */
/* Frequency-lock diagnostic, NOT the full operational clock transition.
 * RC1 clocks downstream are held off, POR asserted, NoC idle. No isolation
 * or PLL output switch writes. The only live enable tested is FNPLL_EN.
 * Test the lock bit before PCIe can consume the clock, then restore. */
#include "may_pll.h"
static int lock_test(struct hw *h)
{
 static const u32 cold[]={0x02504e06,0x0e200000,0x20000004,0xb40000,
                           0x20101fa8,0x2404ff20,0x4013f,0x46};
 void __iomem *b=h->crg;
 u32 v,locked=0,observed=0,initial=readl(b+0x208);
 int i,rc=-EIO;
 if (initial!=0x4c || readl(b+0x304)!=0x0fce0c03 ||
     expect(h,RC1_GATES|0x3000,RC1_RST&~0x300U)) return -EBUSY;
 for (i=0;i<8;i++) if (readl(b+kl_pll_off[i])!=cold[i]) return -EBUSY;
 if (!lock_only) return 0;
 writel(cold[1]&~BIT(27),b+0x19c);
 if (readl(b+0x19c)!=(cold[1]&~BIT(27))) goto restore;
 /* Five of the six analogue tuning words already match. */
 writel(kl_pll_setup[2],b+0x224);
 writel(kl_pll_setup[0],b+0x198);
 writel(kl_pll_setup[1],b+0x19c);
 for (i=0;i<8;i++) if (readl(b+kl_pll_off[i])!=kl_pll_setup[i]) goto restore;
 udelay(5);
 writel(kl_pll_setup[0]|1,b+0x198);
 if (readl(b+0x198)!=(kl_pll_setup[0]|1)) goto restore;
 udelay(20);
 for (i=0;i<60 && locked<20;i++) {
  observed=readl(b+0x208);
  locked=(observed&1) ? locked+1:0;
  udelay(1);
 }
 rc=locked==20 ? 0 : -ETIMEDOUT;
restore:
 v=readl(b+0x198);
 if (v&1) {
  writel(v|2,b+0x198);
  writel((v|2)&~1U,b+0x198);
 }
 if ((readl(b+0x198)&1) ||
     readl_poll_timeout_atomic(b+0x208,v,!(v&1),1,200)) return -EBUSY;
 for (i=2;i>=0;i--) writel(cold[i],b+kl_pll_off[i]);
 for (i=0;i<8;i++) if (readl(b+kl_pll_off[i])!=cold[i]) return -EIO;
 pr_info("KLVV lock probe: state=%08x stable=%u output held off, 8 words restored, rc=%d\n",observed,locked,rc);
 return rc;
}
