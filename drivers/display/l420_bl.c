// SPDX-License-Identifier: GPL-2.0
/* L420 PWM handoff. Never modify clocks, pinmux, divisor or output enable. */
#include <linux/module.h>
#include <linux/backlight.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/io.h>
#define PERIOD 800
#define MIN_TICKS 40
#define LEVELS (PERIOD-MIN_TICKS)
struct bl {void __iomem *p, *crg; u32 initial;};
static bool ready(struct bl *b)
{
 u32 gate=readl(b->crg+0x2c),cfg;
 if (gate==~0U || !(gate&BIT(4)) || (readl(b->crg+0x80)&BIT(4))) return false;
 if (readl(b->p+0x100)!=1 || readl(b->p+0x104)!=2) return false;
 cfg=readl(b->p+0x108);
 return (cfg>>16)+(cfg&0xffff)==PERIOD;
}
static int get(struct backlight_device *bd)
{
 struct bl *b=bl_get_data(bd);
 if (!ready(b)) return -ENODEV;
 return max_t(int,0,(int)(readl(b->p+0x108)>>16)-MIN_TICKS);
}
static int update(struct backlight_device *bd)
{
 struct bl *b=bl_get_data(bd);
 u32 high=clamp_t(int,bd->props.brightness,0,LEVELS)+MIN_TICKS;
 u32 cfg=backlight_is_blank(bd) ? PERIOD : (high<<16 | (PERIOD-high));
 if (!ready(b)) return -ENODEV;
 writel(cfg,b->p+0x108);
 return readl(b->p+0x108)==cfg?0:-EIO;
}
static const struct backlight_ops ops={.get_brightness=get,.update_status=update};
static int probe(struct platform_device *pd)
{
 struct device *dev=&pd->dev;
 struct backlight_properties props={.type=BACKLIGHT_RAW,.max_brightness=LEVELS};
 struct backlight_device *bd;
 struct resource *r=platform_get_resource(pd,IORESOURCE_MEM,0);
 struct bl *b;
 u32 board;
 if (!of_machine_is_compatible("hisilicon,baltimore") ||
     of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93 ||
     !r || r->start!=0xfa875000 || resource_size(r)!=4096) return -ENODEV;
 b=devm_kzalloc(dev,sizeof(*b),GFP_KERNEL);
 if (!b) return -ENOMEM;
 b->crg=devm_ioremap(dev,0xfff05000,4096);
 b->p=devm_ioremap_resource(dev,r);
 if (!b->crg || IS_ERR(b->p) || !ready(b)) return -ENODEV;
 b->initial=readl(b->p+0x108);
 if ((b->initial>>16)<MIN_TICKS) return -ENODEV;
 props.brightness=(b->initial>>16)-MIN_TICKS;
 platform_set_drvdata(pd,b);
 bd=devm_backlight_device_register(dev,"l420_panel",dev,b,&ops,&props);
 if (IS_ERR(bd)) return PTR_ERR(bd);
 dev_info(dev,"L420-PWM registered high=%u period=800\n",b->initial>>16);
 return 0;
}
static void remove_bl(struct platform_device *pd)
{
 struct bl *b=platform_get_drvdata(pd);
 if (ready(b)) writel(b->initial,b->p+0x108);
}
static const struct of_device_id match[]={{.compatible="hisilicon,dpublpwm"},{}};
static struct platform_driver l420_pwm={.driver={.name="l420-pwm",.of_match_table=match},
 .probe=probe,.remove=remove_bl};
module_platform_driver(l420_pwm);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 handoff of active display PWM");
