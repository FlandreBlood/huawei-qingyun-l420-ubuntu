// SPDX-License-Identifier: GPL-2.0-only
/* Dedicated RC1 leaves only. Neither the shared USB parent, nor reference
 * PLL/PHY gates, nor isolation/reset registers belong to this driver. */
#include <linux/module.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/of_address.h>
#include <linux/dmi.h>
#include <linux/io.h>
#include <linux/iopoll.h>
struct leaf {
 const char *name;
 u8 bit;
 unsigned long rate;
 struct clk_hw hw;
 struct clk_lookup *alias;
};
static struct leaf gates[] = {
 {"pcie_apb_phy",12,237142857}, {"pcie_apb_sys",13,237142857},
 {"pcie_aclk",14,237142857}, {"pcie_tcu_clk",21,237142857},
 {"pcie_tbu_clk",22,237142857}, {"pcie_aux",9,19200000}
};
static void __iomem *regs;
static bool allow;
module_param(allow,bool,0400);
MODULE_PARM_DESC(allow,"Permit only RC1 leaf gate requests; default read-only");
#define LEAF(h) container_of(h,struct leaf,hw)
static unsigned long rc_rate(struct clk_hw *h,unsigned long unused)
{
 return LEAF(h)->rate;
}
static int rc_enabled(struct clk_hw *h)
{
 return !!(readl(regs+0xc)&BIT(LEAF(h)->bit));
}
static int rc_on(struct clk_hw *h)
{
 u32 val,mask=BIT(LEAF(h)->bit);
 if (!allow) return -EACCES;
 if (rc_enabled(h)) return -EBUSY;
 writel(mask,regs);
 if (!readl_poll_timeout_atomic(regs+0xc,val,val&mask,1,100)) return 0;
 writel(mask,regs+4);
 return -ETIMEDOUT;
}
static void rc_off(struct clk_hw *h)
{
 u32 val,mask=BIT(LEAF(h)->bit);
 if (!allow) return;
 writel(mask,regs+4);
 if (readl_poll_timeout_atomic(regs+0xc,val,!(val&mask),1,100))
  pr_warn("L420 RC1: gate %s did not close\n",LEAF(h)->name);
}
static const struct clk_ops ops={
 .recalc_rate=rc_rate,.enable=rc_on,.disable=rc_off,.is_enabled=rc_enabled,
};
#include "rc1-check.inc"
static unsigned int installed;
static void cleanup(void)
{
 while (installed) {
  struct leaf *g=&gates[--installed];
  if (g->alias) clkdev_drop(g->alias);
  clk_hw_unregister(&g->hw);
 }
 iounmap(regs);
}
static int __init rc_init(void)
{
 struct device_node *rc,*crg;
 struct resource r;
 u32 id,i,v,mask=0;
 int ret=-ENODEV;
 if (!dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
     of_property_read_u32(of_root,"board_id",&id) || id!=0x233d93) return -ENODEV;
 rc=of_find_node_by_path("/pcie_kport_rc@0xefc00000");
 crg=of_find_node_by_path("/clk_hsdt1_crgctrl@0xF8481000");
 if (!rc || !crg || !of_device_is_compatible(crg,"hisilicon,clk-cs-extreme-hsdt1-crg") ||
     of_address_to_resource(crg,0,&r) || r.start!=0xf8481000 ||
     resource_size(&r)!=0x1000 || of_property_read_u32(rc,"rc-id",&id) || id!=1) goto out;
 for (i=0;i<ARRAY_SIZE(gates);i++) {
  struct of_phandle_args a;
  int index=of_property_match_string(rc,"clock-names",gates[i].name);
  static const u32 indices[]={5,4,26,24,23,22};
  bool ok;
  if (index<0 || of_parse_phandle_with_args(rc,"clocks","#clock-cells",index,&a)) goto out;
  ok=a.np==crg && a.args_count==1 && a.args[0]==indices[i];
  of_node_put(a.np);
  if (!ok) goto out;
  mask|=BIT(gates[i].bit);
 }
 if (mask!=0x607200) goto out;
 regs=ioremap(r.start,16);
 if (!regs) {ret=-ENOMEM; goto out;}
 v=readl(regs+0xc);
 if (v&mask || (v&0x60)!=0x60) {ret=-EBUSY;goto fail;}
 for (i=0;i<ARRAY_SIZE(gates);i++) {
  struct leaf *g=&gates[i];
  char name[48];
  struct clk_init_data init={.ops=&ops,.flags=CLK_IGNORE_UNUSED,.name=name};
  snprintf(name,sizeof(name),"l420-rc1-%s",g->name);
  g->hw.init=&init;
  ret=clk_hw_register(NULL,&g->hw);
  if (ret) goto fail;
  installed++;
  g->alias=clkdev_hw_create(&g->hw,g->name,"l420-rc1");
  if (!g->alias) {ret=-ENOMEM;goto fail;}
 }
 if (check) {ret=leaf_test(); if (ret) goto fail;}
 pr_info("L420 RC1: 6 leaf clocks registered, allow=%d, no reset/PHY/PLL changes\n",allow);
 ret=0;
 goto out;
fail:
 cleanup();
out:
 of_node_put(crg);
 of_node_put(rc);
 return ret;
}
module_init(rc_init);
module_exit(cleanup);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KLVV HSDT1 PCIe1 restricted leaf clocks");
