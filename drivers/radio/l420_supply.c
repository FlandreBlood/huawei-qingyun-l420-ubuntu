// SPDX-License-Identifier: GPL-2.0-only
/* Matched KLVV main power enable only. No rail voltage changes, WLAN and
 * BFGX stay low. Never take the literal 5.4 GPIO numbers. */
#include <linux/module.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/of_address.h>
#include <linux/dmi.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/delay.h>
static bool cycle;
module_param(cycle,bool,0400);
struct guard {const char *node,*property;u32 base,line;int num;};
static struct guard pins[]={
 {"/hi110x","hi110x,gpio_power_on",0xfec1b000,2},
 {"/hi110x","hi110x,gpio_bfgx_power_on",0xfec17000,6},
 {"/hi110x","hi110x,gpio_wlan_power_on",0xfec13000,0},
 {"/hisi_wifi","hi110x,gpio_host_wakeup_wlan",0xfec17000,7},
 {"/hisi_bfgx","hi110x,gpio_bfgx_wakeup_host",0xfa8ac000,7},
 {"/hisi_wifi","hi110x,gpio_wlan_wakeup_host",0xfa8ad000,4},
};
static int get_line(struct guard *p)
{
 struct device_node *np=of_find_node_by_path(p->node);
 struct of_phandle_args a={};
 struct resource r;
 int ret;
 if (!np) return -ENODEV;
 ret=of_parse_phandle_with_args(np,p->property,"#gpio-cells",0,&a);
 p->num=of_get_named_gpio(np,p->property,0);
 of_node_put(np);
 if (ret) return ret;
 ret=of_address_to_resource(a.np,0,&r);
 of_node_put(a.np);
 if (ret || a.args_count!=2 || a.args[0]!=p->line || a.args[1] ||
    r.start!=p->base || p->num<0) return -EINVAL;
 return gpio_request(p->num,"l420-check");
}
static int verify(int on)
{
 int i;
 for (i=0;i<ARRAY_SIZE(pins);i++) {
  struct gpio_desc *d=gpio_to_desc(pins[i].num);
  if (!d || gpiod_get_direction(d)!=(i>=4) ||
      gpiod_get_raw_value_cansleep(d)!=((i==0 && on) || i==5)) return -EBUSY;
 }
 return 0;
}
static int __init check(void)
{
 struct clk *c;
 struct gpio_desc *enable;
 int i,n=0,ret=-ENODEV,restored;
 u32 id;
 if (!dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
     of_property_read_u32(of_root,"board_id",&id) || id!=0x233d93) return -ENODEV;
 c=clk_get_sys("hi110x","clk_pmu32kb");
 if (IS_ERR(c)) return PTR_ERR(c);
 if (clk_get_rate(c)!=32764 || __clk_is_enabled(c)) goto done;
 for (i=0;i<ARRAY_SIZE(pins);i++) {
  ret=get_line(&pins[i]);
  if (ret) goto done;
  n++;
 }
 ret=verify(0);
 if (ret) goto done;
 if (!cycle) {pr_info("KLVV supply: ready; four outputs low, BFGX wake low, WLAN wake high, 32764 Hz off\n");goto done;}
 enable=gpio_to_desc(pins[0].num);
 ret=clk_prepare_enable(c);
 if (ret) goto done;
 msleep(10);
 if (!__clk_is_enabled(c) || verify(0)) {ret=-EBUSY;goto off;}
 ret=gpiod_direction_output_raw(enable,1);
 if (!ret) {
  msleep(20);
  ret=verify(1);
 }
 restored=gpiod_direction_output_raw(enable,0);
 msleep(5);
 if (restored || verify(0)) ret=-EIO;
off:
 clk_disable_unprepare(c);
 if (__clk_is_enabled(c) || verify(0)) ret=-EIO;
 pr_info("KLVV supply: main and clock cycle, WLAN/BFGX held low, rc=%d\n",ret);
done:
 while(n) gpio_free(pins[--n].num);
 clk_put(c);
 return ret;
}
static void __exit leave(void){}
module_init(check);module_exit(leave);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 HI1105 main enable and 32k clock preflight");
