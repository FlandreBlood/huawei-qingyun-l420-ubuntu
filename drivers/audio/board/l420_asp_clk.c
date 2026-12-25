// SPDX-License-Identifier: GPL-2.0-only
/* Kirin 9006C SCTRL, leave the firmware PLL selector untouched. */
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#define ACPU BIT(4)
struct asp_gate { struct clk_hw hw; void __iomem *base; };
#define gate(h) container_of(h,struct asp_gate,hw)
static unsigned long asp_rate(struct clk_hw *h,unsigned long unused)
{
 return (readl(gate(h)->base+0x280)&15)==1 ? 1572864000UL : 0;
}
static int asp_on(struct clk_hw *h)
{
 return !!(readl(gate(h)->base+0x178)&ACPU);
}
static int asp_enable(struct clk_hw *h)
{
 if (!asp_rate(h,0)) return -EINVAL;
 writel(ACPU,gate(h)->base+0x170);
 if (asp_on(h)) return 0;
 writel(ACPU,gate(h)->base+0x174);
 return -EIO;
}
static void asp_disable(struct clk_hw *h)
{
 writel(ACPU,gate(h)->base+0x174);
}
static const struct clk_ops ops={
 .enable=asp_enable,.disable=asp_disable,.is_enabled=asp_on,.recalc_rate=asp_rate,
};
static int asp_probe(struct platform_device *pdev)
{
 static const char * const ids[]={"fa54e000.asp_cfg","fa54b000.asp_dmac","codec_bus"};
 struct clk_init_data init={.name="clk_asp_subsys",.ops=&ops,
                            .flags=CLK_IGNORE_UNUSED|CLK_GET_RATE_NOCACHE};
 struct device *d=&pdev->dev;
 struct resource *r=platform_get_resource(pdev,IORESOURCE_MEM,0);
 struct asp_gate *g;
 int i,ret;
 if (!of_machine_is_compatible("hisilicon,baltimore") || !r ||
     r->start!=0xfa89b000 || resource_size(r)<0x284) return -ENODEV;
 g=devm_kzalloc(d,sizeof(*g),GFP_KERNEL);
 if (!g) return -ENOMEM;
 g->base=devm_ioremap(d,r->start,0x284);
 if (!g->base) return -ENOMEM;
 if (!asp_rate(&g->hw,0) || asp_on(&g->hw)) return -EBUSY;
 g->hw.init=&init;
 ret=devm_clk_hw_register(d,&g->hw);
 if (ret) return ret;
 for (i=0;i<ARRAY_SIZE(ids);i++) {
  ret=devm_clk_hw_register_clkdev(d,&g->hw,init.name,ids[i]);
  if (ret) return ret;
 }
 dev_info(d,"ASP clk registered selector=1 initially gated\n");
 return 0;
}
static const struct of_device_id ids[]={{.compatible="hisilicon,clk-cs-extreme-sctrl"},{}};
static struct platform_driver asp_clk_driver={
 .driver={.name="l420_asp_clk",.of_match_table=ids,.suppress_bind_attrs=true},
 .probe=asp_probe,
};
module_platform_driver(asp_clk_driver);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Kirin 9006C ACPU ASP gate");
