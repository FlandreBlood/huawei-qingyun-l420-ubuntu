// SPDX-License-Identifier: GPL-2.0
#include <linux/platform_device.h>
#include <linux/module.h>
#include <linux/delay.h>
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
static int read_hid(struct device *child,void *data)
{
 struct i2c_adapter *adap = i2c_verify_adapter(child);
 struct device_node *np=data;
 struct device_node *hid;
 if (!adap) return 0;
 for_each_available_child_of_node(np,hid) {
  u32 addr,reg;
  u8 tx[2]={1,0},rx[30]={};
  struct i2c_msg msgs[2]={{.len=2,.buf=tx},{.flags=I2C_M_RD,.len=sizeof(rx),.buf=rx}};
  int ret;
  if (!of_device_is_compatible(hid,"hid-over-i2c") ||
      of_property_read_u32(hid,"reg",&addr) || (addr!=0x3a) ||
      of_property_read_u32(hid,"hid-descr-addr",&reg) || reg!=1) continue;
  msgs[0].addr=msgs[1].addr=addr;
  ret=i2c_transfer(adap,msgs,2);
  pr_info("L420-DW7 hid=%02x result=%d length=%u version=%04x vid=%04x pid=%04x report_len=%u\n",
   addr,ret,get_unaligned_le16(rx),get_unaligned_le16(rx+2),get_unaligned_le16(rx+20),
   get_unaligned_le16(rx+22),get_unaligned_le16(rx+4));
  if (ret==2 && get_unaligned_le16(rx)==30 && get_unaligned_le16(rx+2)==0x100) {
   of_node_put(hid);
   break;
  }
 }
 return 0;
}
static void __iomem *crg;
static bool enabled;
static void cleanup(void)
{
 if (!IS_ERR_OR_NULL(dw)) platform_device_unregister(dw);
 if (lookup) clkdev_drop(lookup);
 if (!IS_ERR_OR_NULL(clk)) clk_unregister_fixed_rate(clk);
 if (crg) {
  if (enabled) {writel(BIT(31),crg+0x14);readl(crg+0x1c);}
  iounmap(crg);
 }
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
 np=of_find_node_by_path("/amba/i2c@FA04F000");
 if (!np) return -ENODEV;
 if (!of_device_is_available(np) || !of_device_is_compatible(np,"hisilicon,designware-i2c") ||
     of_address_to_resource(np,0,&res) || res.start!=0xfa04f000 || resource_size(&res)!=4096 ||
     of_property_read_u64(np,"clock-rate",&rate) || rate!=0x69db9c0) goto out;
 old=of_find_device_by_node(np);
 if (!old) goto out;
 idle=!device_is_bound(&old->dev);put_device(&old->dev);
 if (!idle) goto out;
 p=checked("hisilicon,clk-cs-extreme-crgctrl",0xfff05000,4096);
 if (!p) goto out;
 crg=p;gate=readl(p+0x1c);rst=readl(p+0x68);
 if (gate==~0U || (rst&BIT(14))) goto fail;
 if (!(gate&BIT(31))) {
  if (readl(p+0x18)&BIT(31)) goto fail;
  writel(BIT(31),p+0x10);
  enabled=true;
  usleep_range(100,200);
  gate=readl(p+0x1c);
 }
 pr_info("L420-DW7 gate=%08x rst=%08x\n",gate,rst);
 if (gate==~0U || !(gate&BIT(31)) || (rst&BIT(14))) goto fail;
 p=ioremap(res.start,4096);
 if (!p) goto fail;
 idle=readl(p+0xfc)==0x44570140 && readl(p+0x70)==6 && readl(p+0x9c)==0;
 iounmap(p);
 if (!idle) goto fail;
 clk=clk_register_fixed_rate(NULL,"l420-i2c7-boot",NULL,0,rate);
 if (IS_ERR(clk)) goto fail;
 lookup=clkdev_create(clk,NULL,"i2c_designware.4207");
 if (!lookup) goto fail;
 dw=platform_device_register_simple("i2c_designware",4207,&res,1);
 if (IS_ERR(dw)||!device_is_bound(&dw->dev)) goto fail;
 pr_info("L420-DW7 registered rate=%llu using polling\n",rate);
 ret=device_for_each_child(&dw->dev,np,read_hid);
 if (!ret) goto out;
fail:
 cleanup();
out:
 of_node_put(np);
 return ret;
}
module_init(start);
module_exit(cleanup);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 I2C7 firmware clock handoff and HID descriptor check");
