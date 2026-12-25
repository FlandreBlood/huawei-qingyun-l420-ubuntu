// SPDX-License-Identifier: GPL-2.0
#include <linux/platform_device.h>
#include <linux/module.h>
#include <linux/of_address.h>
#include <linux/io.h>
#include <linux/screen_info.h>
static void __iomem *checked(const char *compat, u32 start, u32 size)
{
 struct device_node *n=of_find_compatible_node(NULL,NULL,compat);
 struct resource r;
 bool valid=n && of_device_is_available(n) && !of_address_to_resource(n,0,&r)
  && r.start==start && resource_size(&r)==size;
 of_node_put(n);
 return valid ? ioremap(start,size) : NULL;
}
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/of_platform.h>
#include <linux/i2c.h>
#include <linux/unaligned.h>
static struct clk *clk;
static struct clk_lookup *lookup;
static struct platform_device *dw;
/* Bind only the controller. No automatic discovery of unrelated clients. */
static void __iomem *crg;
static bool took_gate;
static void restore_gate(void)
{
 if (!crg) return;
 if (took_gate) {
  writel(BIT(27),crg+0x24);
  readl(crg+0x28);
 }
 iounmap(crg);
 crg=NULL;
}
static void cleanup(void)
{
 if (!IS_ERR_OR_NULL(dw)) platform_device_unregister(dw);
 if (lookup) clkdev_drop(lookup);
 if (!IS_ERR_OR_NULL(clk)) clk_unregister_fixed_rate(clk);
 restore_gate();
}
static int __init start(void)
{
 struct device_node *np;
 struct platform_device *old;
 struct resource res={};
 u32 board,gate,rst;
 u64 rate;
 void __iomem *p;
 bool idle;
 int ret=-ENODEV;
 if (!of_machine_is_compatible("hisilicon,baltimore") ||
     of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93) return -ENODEV;
 np=of_find_node_by_path("/amba/i2c@FA04D000");
 if (!np) return -ENODEV;
 if (!of_device_is_available(np) || !of_device_is_compatible(np,"hisilicon,designware-i2c") ||
     of_address_to_resource(np,0,&res) || res.start!=0xfa04d000 || resource_size(&res)!=4096 ||
     of_property_read_u64(np,"clock-rate",&rate) || rate!=0x69db9c0) goto out;
 old=of_find_device_by_node(np);
 if (!old) goto out;
 idle=!device_is_bound(&old->dev);put_device(&old->dev);
 if (!idle) goto out;
 p=checked("hisilicon,clk-cs-extreme-crgctrl",0xfff05000,4096);
 if (!p) goto out;
 crg=p;
 gate=readl(p+0x28);rst=readl(p+0x80);
 if (gate==~0U || rst==~0U || (rst&BIT(27))) goto out;
 if (!(gate&BIT(27))) {
  took_gate=true;
  writel(BIT(27),crg+0x20);
  if (!(readl(crg+0x28)&BIT(27)) || !(readl(crg+0x2c)&BIT(27))) goto out;
 }
 p=ioremap(res.start,4096);
 if (!p) goto out;
 pr_info("L420-DW4 id=%x status=%x enable=%x\n",readl(p+0xfc),readl(p+0x70),readl(p+0x9c));
 idle=readl(p+0xfc)==0x44570140 && readl(p+0x70)==6 && readl(p+0x9c)==0;
 iounmap(p);
 if (!idle) goto out;
 clk=clk_register_fixed_rate(NULL,"l420-i2c4-boot",NULL,0,rate);
 if (IS_ERR(clk)) goto out;
 lookup=clkdev_create(clk,NULL,"i2c_designware.4204");
 if (!lookup) goto fail;
 dw=platform_device_register_simple("i2c_designware",4204,&res,1);
 if (IS_ERR(dw)||!device_is_bound(&dw->dev)) goto fail;
 pr_info("L420-DW4 registered rate=%llu using polling\n",rate);
 ret=0;
 if (!ret) goto out;
fail:
 cleanup();
out:
 if (ret) restore_gate();
 of_node_put(np);
 return ret;
}
module_init(start);
module_exit(cleanup);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 I2C4 firmware clock handoff");
