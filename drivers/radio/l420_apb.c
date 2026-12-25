// SPDX-License-Identifier: GPL-2.0-only
/* L420 test of just the two PCIe APB reset bits. Both are already
 * held in reset at probe. Leave PERST, POR, TCU, TBU and NoC alone. Optional PLL lock-only probe. */
#include <linux/module.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/delay.h>
#include "../board/l420_rc1_resources.h"
#include "apb_cycle.h"
#include "may_apb.h"
static bool inspect;
module_param(inspect,bool,0400);
MODULE_PARM_DESC(inspect,"Read RC1 controller and PHY APB values during guarded APB cycle");
static bool cycle;
module_param(cycle,bool,0400);
struct hw { void __iomem *crg,*noc,*peri,*ctrl,*phy; u32 mid; };
static int gate(void *v, unsigned int bits, int up)
{
 struct hw *h=v;
 u32 s;
 if (bits!=RC1_PHY_CLK && bits!=RC1_SYS_CLK) return -EINVAL;
 writel(bits,h->crg+(up?0:4));
 return readl_poll_timeout_atomic(h->crg+0xc,s,!!(s&bits)==up,1,100);
}
static int reset(void *v,unsigned int bits,int asserted)
{
 struct hw *h=v;
 u32 s;
 if (bits!=0x300) return -EINVAL;
 writel(bits,h->crg+(asserted?0x20:0x24));
 return readl_poll_timeout_atomic(h->crg+0x28,s,(s&bits)==(asserted?bits:0),1,100);
}
static int expect(void *v,unsigned int g,unsigned int r)
{
 struct hw *h=v;
 if (readl(h->crg+8)!=g || readl(h->crg+0xc)!=g ||
     readl(h->crg+0x28)!=r || !(readl(h->peri+0x48)&BIT(3)) ||
     (readl(h->peri+0xd4)&0x1f)!=0x16 ||
     !(readl(h->noc)&readl(h->noc+4)&readl(h->noc+8)&BIT(11))) return -EBUSY;
 return 0;
}
static bool lock_only;
module_param(lock_only,bool,0400);
MODULE_PARM_DESC(lock_only,"Test the dedicated RC1 PLL while its output is gated, then restore");
#include "pll_probe.h"
#include "early.h"
static bool trial;
module_param(trial,bool,0400);
static int observe(void *v)
{
 struct hw *h=v;
 udelay(3);
 h->mid=readl(h->crg+0x28);
 if (expect(h,RC1_GATES|0x3000,RC1_RST&~0x300U)) return -EBUSY;
 if (trial) return (inspect && !lock_only) ? early_config(h) : -EINVAL;
 if (lock_only) return lock_test(h);
 if (inspect) {
  u32 values[ARRAY_SIZE(kl_may_apb)];
  int i,j;
  for (i=0;i<ARRAY_SIZE(kl_may_apb);i++) {
   const struct kl_apb_op *op=&kl_may_apb[i];
   u32 original=readl((op->phy?h->phy:h->ctrl)+op->off);
   u32 prev=original;
   for (j=i-1;j>=0;j--)
    if (op->off==kl_may_apb[j].off && op->phy==kl_may_apb[j].phy) {
     prev=values[j];
     break;
    }
   values[i]=kl_apb_value(op,prev);
   pr_info("KLVV APB plan step=%d phase=%u phy=%u off=%x raw=%08x projected=%08x no-write\n",
      i,op->phase,op->phy,op->off,original,values[i]);
  }
 }
 return expect(h,RC1_GATES|0x3000,RC1_RST&~0x300U);
}
static int __init start(void)
{
 struct hw h={};
 struct klvv_rc1 r={};
 struct device_node *np,*crg;
 u32 pair[2],layout[3];
 struct resource win;
 const struct seq_ops ops={gate,reset,expect,observe};
 int ret=klvv_rc1_read(&r);
 if (ret) return ret;
 np=of_find_node_by_path("/pcie_kport_rc@0xefc00000");
 crg=of_find_node_by_path("/clk_hsdt1_crgctrl@0xF8481000");
 ret=-ENODEV;
 if (!np || !crg || !of_device_is_compatible(crg,"hisilicon,clk-cs-extreme-hsdt1-crg") ||
     of_address_to_resource(crg,0,&win) || win.start!=0xf8481000 ||
     resource_size(&win)!=0x1000 ||
     of_property_read_u32_array(np,"assert_info",pair,2) ||
     pair[0]!=0x20 || pair[1]!=0x300 ||
     of_property_read_u32_array(np,"phy_layout_info",layout,3) ||
     layout[0]!=0 || layout[1]!=0x30000 || layout[2]!=0x40000) goto done;
 ret=-ENOMEM;
 h.crg=ioremap(win.start,0x1000);
 h.noc=ioremap(0xfff01380,12);
 h.peri=ioremap(0xfff05000,0x100);
 if (!h.crg || !h.noc || !h.peri) goto done;
 if (inspect) {
  if (!cycle) {ret=-EINVAL;goto done;}
  h.ctrl=ioremap(r.apb.start,0x100);
  h.phy=ioremap(r.phy.start+layout[2],0x100);
  if (!h.ctrl || !h.phy) goto done;
 }
 ret=expect(&h,RC1_GATES,RC1_RST);
 if (!ret && cycle) ret=apb_cycle(&ops,&h);
 pr_info("L420 APB: cycle=%u mid=%08x end=%08x gates=%08x rc=%d\n",
         cycle,h.mid,readl(h.crg+0x28),readl(h.crg+0xc),ret);
done:
 if (h.phy) iounmap(h.phy);
 if (h.ctrl) iounmap(h.ctrl);
 if (h.peri) iounmap(h.peri);
 if (h.noc) iounmap(h.noc);
 if (h.crg) iounmap(h.crg);
 of_node_put(crg);
 of_node_put(np);
 return ret;
}
static void __exit stop(void) {}
module_init(start);
module_exit(stop);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KLVV bounded PCIe APB reset cycle with rollback");
