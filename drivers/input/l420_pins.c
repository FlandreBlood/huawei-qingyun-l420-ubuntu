// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/pinctrl/consumer.h>
#include <linux/of_address.h>
static unsigned int bus=6;
module_param(bus,uint,0400);
static struct platform_device *pd;
static struct pinctrl *pins;
static int __init start(void)
{
 struct device_node *np;
 struct resource r;
 u32 board;
 int ret=-ENODEV;
 if (!of_machine_is_compatible("hisilicon,baltimore") ||
     of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93 ||
     (bus!=6 && bus!=7)) return -ENODEV;
 np=of_find_node_by_path(bus==6?"/amba/i2c@FA04E000":"/amba/i2c@FA04F000");
 if (!np) return -ENODEV;
 if (!of_device_is_compatible(np,"hisilicon,designware-i2c") ||
     of_address_to_resource(np,0,&r) || r.start!=(bus==6?0xfa04e000:0xfa04f000)) goto out;
 pd=of_find_device_by_node(np);
 if (!pd) goto out;
 if (!device_is_bound(&pd->dev)) {
  pins=pinctrl_get_select_default(&pd->dev);
  ret=PTR_ERR_OR_ZERO(pins);
 }
 pr_info("L420-PINS I2C%u default=%d\n",bus,ret);
 if (ret) put_device(&pd->dev);
out:
 of_node_put(np);
 return ret;
}
static void __exit done(void)
{
 struct pinctrl_state *idle=pinctrl_lookup_state(pins,"idle");
 if (!IS_ERR(idle)) pinctrl_select_state(pins,idle);
 pinctrl_put(pins);
 put_device(&pd->dev);
}
module_init(start);module_exit(done);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 I2C6/7 pinctrl selection");
