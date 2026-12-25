// SPDX-License-Identifier: GPL-2.0-only
/* Firmware-gated PL061 banks only. Provide the Baltimore 20MHz APB
 * clock via a per-device alias, without activating the global CRG. */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/io.h>
struct bank { u32 addr, gate, bit; struct clk_lookup *alias; };
#ifdef L420_BT_BANK
#define L420_GPIO_CLK "l420-gpio24-apb"
static struct bank banks[] = {{0xfa8ac000,0xfa89b16c,13}};
#elif defined(L420_PA_BANK)
#define L420_GPIO_CLK "l420-gpio26-apb"
static struct bank banks[] = {{0xfa8ae000,0xfa89b16c,21}};
#elif defined(L420_RC1_BANK)
#define L420_GPIO_CLK "l420-gpio8-apb"
static struct bank banks[] = {{0xfec1a000,0xfff0501c,8}};
#else
#define L420_GPIO_CLK "l420-gpio-apb"
static struct bank banks[] = {
 {0xfec13000,0xfff0501c,1}, {0xfec14000,0xfff0501c,2},
 {0xfec17000,0xfff0501c,5}, {0xfec19000,0xfff0501c,7},
 {0xfec1b000,0xfff0501c,9}, {0xfa8a9000,0xfa89b1bc,8},
 {0xfa8ad000,0xfa89b16c,14}
};
#endif
static struct of_changeset changes;
static struct clk_hw *apb;
static int setup(struct bank *b)
{
 char path[50];
 struct device_node *np;
 struct resource r;
 const char *first;
 int ret=-ENODEV;
 u32 val,id;
 void __iomem *p;
 snprintf(path,sizeof(path),"/amba/gpio@%x",b->addr);
 np=of_find_node_by_path(path);
 if (!np) return ret;
 if (!of_device_is_available(np) || !of_device_is_compatible(np,"arm,pl061") ||
     of_address_to_resource(np,0,&r) || r.start != b->addr ||
     resource_size(&r)!=4096 || of_property_match_string(np,"clock-names","apb_pclk")!=1 ||
     of_property_read_string_index(np,"clock-names",0,&first) ||
     of_property_read_u32_index(np,"clocks",3,&val) || val!=0x14) goto out;
 p=ioremap(b->gate,4);
 if (!p) goto out;
 val=readl(p);
 iounmap(p);
 if (val==~0U || !(val & BIT(b->bit))) goto out;
 p=ioremap(b->addr,4096);
 if (!p) goto out;
 id=readb(p+0xfe0)|(readb(p+0xfe4)<<8)|(readb(p+0xfe8)<<16);
 val=readb(p+0x410);
 iounmap(p);
 if (val || id!=0x41061) goto out;
 b->alias=clkdev_hw_create(apb,"apb_pclk","%x.gpio",b->addr);
 if (!b->alias) {ret=-ENOMEM; goto out;}
 ret=of_changeset_update_prop_string(&changes,np,"clock-names",first);
out:
 of_node_put(np);
 return ret;
}
static void drop(void)
{
 int i;
 of_changeset_destroy(&changes);
 for (i=0;i<ARRAY_SIZE(banks);i++) if (banks[i].alias) clkdev_drop(banks[i].alias);
 clk_hw_unregister_fixed_rate(apb);
}
static int __init start(void)
{
 u32 id;
 int i,ret;
 if (!of_machine_is_compatible("hisilicon,baltimore") ||
     of_property_read_u32(of_root,"board_id",&id) || id!=0x233d93) return -ENODEV;
 apb=clk_hw_register_fixed_rate(NULL,L420_GPIO_CLK,NULL,0,20000000);
 if (IS_ERR(apb)) return PTR_ERR(apb);
 of_changeset_init(&changes);
 for (i=0;i<ARRAY_SIZE(banks);i++) {
  ret=setup(&banks[i]);
  if (ret) {pr_err("L420 gpio APB %x error %d\n",banks[i].addr,ret);goto fail;}
 }
 ret=of_changeset_apply(&changes);
 if (!ret) return 0;
fail:
 drop();
 return ret;
}
static void __exit stop(void)
{
 of_changeset_revert(&changes);
 drop();
}
module_init(start);
module_exit(stop);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 PL061 targeted APB clock aliases");
