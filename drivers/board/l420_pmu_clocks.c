// SPDX-License-Identifier: GPL-2.0-only
/* L420 ONLY. Explicit SID 9 clock bits, no access to voltage settings. */
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/module.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/of.h>
#include <linux/platform_device.h>
static int clock_read(void __iomem *p, unsigned int reg, u8 *data)
{
 u32 status;
 int ret;
 if (reg != 0x46 && reg != 0x4a) return -EINVAL;
 writel(BIT(31)|(6U<<24)|(9U<<16)|reg, p+0x700);
 ret=readl_poll_timeout_atomic(p+0x920,status,status&BIT(0),1,1000);
 if (ret) return ret;
 if (status&BIT(2)) return -EIO;
 *data=readl(p+0x924)>>24;
 return 0;
}
struct pmu_clk {
 struct clk_hw hw;
 void __iomem *p;
 unsigned int reg,rate;
 bool owned, observed;
};
#define to_gate(h) container_of(h,struct pmu_clk,hw)
static DEFINE_MUTEX(bus);
static int clock_set(struct pmu_clk *g,bool on)
{
 void __iomem *p=g->p;
 u8 val,after;
 int ret;
 u32 status;
 mutex_lock(&bus);
 ret=clock_read(p,g->reg,&val);
 if (ret) goto out;
 WRITE_ONCE(g->observed,!!(val & 1));
 if (!!(val & 1)==on) goto out;
 if (!on && !g->owned) goto out;
 if (on) g->owned=true;
 writel((u32)((val&~1)|on)<<24,p+0x704);
 writel(BIT(31)|(5U<<24)|(9U<<16)|g->reg,p+0x700);
 ret=readl_poll_timeout_atomic(p+0x920,status,status&1,1,1000);
 if (ret) goto out;
 if (status&4) {ret=-EIO; goto out;}
 ret=clock_read(p,g->reg,&after);
 if (!ret && after != ((val&~1)|on)) ret=-EIO;
 if (!ret) { g->owned=on; WRITE_ONCE(g->observed,on); }
out:
 mutex_unlock(&bus);
 return ret;
}
static int pmu_prepare(struct clk_hw *h)
{
 int ret=clock_set(to_gate(h),true);
 if (ret && to_gate(h)->owned) clock_set(to_gate(h),false);
 return ret;
}
static void pmu_unprepare(struct clk_hw *h)
{
 if (clock_set(to_gate(h),false))
  pr_err("L420 PMU gate release failed %x\n",to_gate(h)->reg);
}
static unsigned long pmu_rate(struct clk_hw *h,unsigned long p)
{
 return to_gate(h)->rate;
}
static int gate_state(struct clk_hw *h) { return READ_ONCE(to_gate(h)->observed); }
static void release_alias(void *arg) { clkdev_drop(arg); }
static bool check;
module_param(check,bool,0400);
static const struct clk_ops ops={
 .is_prepared=gate_state, .is_enabled=gate_state,
 .prepare=pmu_prepare,.unprepare=pmu_unprepare,.recalc_rate=pmu_rate
};
static int install_clk(struct device *dev,void __iomem *p,unsigned int reg,
                       const char *name,const char *consumer)
{
 struct clk_init_data init={.name=name,.ops=&ops,.flags=CLK_IGNORE_UNUSED};
 struct pmu_clk *g=devm_kzalloc(dev,sizeof(*g),GFP_KERNEL);
 int ret;
 if (!g) return -ENOMEM;
 g->hw.init=&init;
 g->reg=reg;
 g->rate=reg==0x46 ? 19200000:32764;
 g->p=p;
 {
  u8 val;
  ret=clock_read(p,reg,&val);
  if (ret) return ret;
  g->observed=!!(val&1);
 }
 ret=devm_clk_hw_register(dev,&g->hw);
 if (ret) return ret;
 ret=devm_clk_hw_register_clkdev(dev,&g->hw,name,consumer);
 if (ret) return ret;
 if (reg==0x46) {
  struct clk_lookup *cl=kzalloc(sizeof(*cl),GFP_KERNEL);
  if (!cl) return -ENOMEM;
  cl->clk_hw=&g->hw;
  cl->dev_id="fed3f000.codec_controller";
  cl->con_id=name;
  clkdev_add(cl);
  ret=devm_add_action_or_reset(dev,release_alias,cl);
  if (ret) return ret;
 }
 if (check && !g->observed) {
  struct clk *clk=clk_get_sys(reg==0x46?"fed3f000.codec_controller":consumer,name);
  u8 val;
  if (IS_ERR(clk)) return PTR_ERR(clk);
  ret=clk_prepare_enable(clk);
  if (!ret) {
   usleep_range(1000,1500);
   ret=clock_read(p,reg,&val);
   if (!ret && !(val&1)) ret=-EIO;
   clk_disable_unprepare(clk);
  }
  clk_put(clk);
  if (!ret) ret=clock_read(p,reg,&val);
  if (ret) return ret;
  if (val&1) return -EIO;
  dev_info(dev,"%s checked 0->1->0 via SPMI readback\n",name);
 }
 return 0;
}
static int check_probe(struct platform_device *pdev)
{
 struct device *d=&pdev->dev;
 struct device_node *np=d->of_node, *pm;
 struct resource *r=platform_get_resource(pdev, IORESOURCE_MEM,0);
 void __iomem *p;
 u32 channel,nr,sid,board;
 u8 a,b;
 int i,ret;
 if (!r || r->start!=0xfa890000 || resource_size(r)!=0x1000 ||
     of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93 ||
     of_property_read_u32(np,"spmi-channel",&channel) || channel!=2 ||
     of_property_read_u32(np,"spmi-nr",&nr) || nr ||
     of_property_present(np,"spmi-always-sec")) return -ENODEV;
 pm=of_find_node_by_path("/spmi@FA890000/pmic@0");
 if (!pm) return -ENODEV;
 ret=of_property_read_u32(pm,"slave_id",&sid);
 of_node_put(pm);
 if (ret || sid!=9) return -ENODEV;
 p=devm_ioremap_resource(d,r);
 if (IS_ERR(p)) return PTR_ERR(p);
 for (i=0;i<2;i++) {
  ret=clock_read(p,0x46,&a);
  if (ret) return ret;
  ret=clock_read(p,0x4a,&b);
  if (ret) return ret;
  dev_info(d,"gate sample %d PMUAUDIO=%02x 32KB=%02x\n",i,a,b);
 }
 ret=install_clk(d,p,0x46,"clk_pmuaudioclk","codec_bus");
 if (ret) return ret;
 return install_clk(d,p,0x4a,"clk_pmu32kb","hi110x");
}
static const struct of_device_id ids[]={{.compatible="hisilicon,spmi-controller"},{}};
static struct platform_driver pmu_clocks={
 .driver={.name="l420_pmu_clocks",.of_match_table=ids,.suppress_bind_attrs=true},
 .probe=check_probe,
};
module_platform_driver(pmu_clocks);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 dedicated audio and WLAN PMIC clocks");
