// SPDX-License-Identifier: GPL-2.0-only
/* L420 only. Expose just ASP lock 6. Same command as 5.4 kr9a0. */
#include <linux/delay.h>
#include <linux/hwspinlock.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include "hwspinlock_internal.h"
#define CMD (3u << 24)
static int asp_try(struct hwspinlock *l)
{
 void __iomem *p = (void __iomem *)l->priv;
 writel(CMD, p);
 return (readl(p+8) & (0xfu << 24)) == CMD;
}
static void asp_unlock(struct hwspinlock *l)
{
 writel(CMD, (void __iomem *)l->priv + 4);
}
static void asp_relax(struct hwspinlock *l) { ndelay(50); }
static const struct hwspinlock_ops ops = {
 .trylock=asp_try, .unlock=asp_unlock, .relax=asp_relax,
};
static int asp_probe(struct platform_device *pd)
{
 struct device *dev = &pd->dev;
 struct device_node *np = dev->of_node;
 struct hwspinlock_device *bank;
 struct resource res;
 u32 bits, width, off;
 void __iomem *p;
 int ret;
 if (of_property_read_u32(np,"hwlock,bits-per-single",&bits) || bits != 4 ||
     of_property_read_u32(np,"hwlock,register-width",&width) || width != 32 ||
     of_property_read_u32_index(np,"hwlock,offset",0,&off) || off != 0x400)
  return -ENODEV;
 np = of_find_compatible_node(NULL,NULL,"hisilicon,pctrl");
 if (!np) return -ENODEV;
 ret = of_address_to_resource(np,0,&res);
 of_node_put(np);
 if (ret || res.start != 0xfec3e000 || resource_size(&res) < off+12)
  return -ENODEV;
 bank = devm_kzalloc(dev,struct_size(bank,lock,1),GFP_KERNEL);
 if (!bank) return -ENOMEM;
 if (!devm_request_mem_region(dev,res.start+off,12,"L420 ASP lock")) return -EBUSY;
 p = devm_ioremap(dev,res.start+off,12);
 if (!p) return -ENOMEM;
 bank->lock[0].priv = (void *)p;
 ret = devm_pm_runtime_enable(dev);
 if (ret) return ret;
 ret = devm_hwspin_lock_register(dev, bank, &ops, 6, 1);
 if (!ret) dev_info(dev,"L420 ASP lock 6 registered (not acquired)\n");
 return ret;
}
static const struct of_device_id ids[]={{.compatible="hisilicon,hwspinlock"},{}};
static struct platform_driver drv = {
 .driver={.name="l420_asp_lock",.of_match_table=ids,.suppress_bind_attrs=true},
 .probe=asp_probe,
};
module_platform_driver(drv);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Kirin 9006C dedicated ASP DMAC hardware semaphore");
