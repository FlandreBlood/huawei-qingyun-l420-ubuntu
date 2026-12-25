// SPDX-License-Identifier: GPL-2.0-only
/* Preserve the firmware-owned shared codecssi/pclk_codecssi gate.
 * Both selectable parents are clk_sys_ini. No CRG writes. */
#include <linux/module.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/of_address.h>
#include <linux/io.h>
#include "../codec/klvv.h"
static struct clk_hw *hw;
static struct clk_lookup *alias;
static int __init ssi_clk_init(void)
{
 struct device_node *np=of_find_node_by_path("/codec_controller@e82b9000");
 bool compatible=klvv_no_codec_rails(np);
 struct resource r;
 void __iomem *p;
 u32 gates;
 of_node_put(np);
 if (!compatible) return -ENODEV;
 np=of_find_node_by_path("/codecssi");
 if (!np) return -ENODEV;
 compatible=of_device_is_compatible(np,"hisilicon,codecssi") &&
           of_device_is_available(np) && !of_address_to_resource(np,0,&r) &&
           r.start==0xfed3f000 && resource_size(&r)==0x800;
 of_node_put(np);
 if (!compatible) return -ENODEV;
 p=ioremap(0xfff05028,4);
 if (!p) return -ENOMEM;
 gates=readl(p);
 iounmap(p);
 if (gates==~0U || !(gates&BIT(26))) return -EHOSTDOWN;
 hw=clk_hw_register_fixed_rate(NULL,"clk_codecssi",NULL,0,19200000);
 if (IS_ERR(hw)) return PTR_ERR(hw);
 alias=clkdev_hw_create(hw,"clk_codecssi","fed3f000.codecssi");
 if (!alias) {clk_hw_unregister_fixed_rate(hw);return -ENOMEM;}
 pr_info("L420 SSI: firmware clock active, no gate writes\n");
 return 0;
}
static void __exit ssi_clk_exit(void)
{
 clkdev_drop(alias);
 clk_hw_unregister_fixed_rate(hw);
}
module_init(ssi_clk_init);
module_exit(ssi_clk_exit);
MODULE_DESCRIPTION("KLVV firmware enabled SSI clock alias");
MODULE_LICENSE("GPL");
