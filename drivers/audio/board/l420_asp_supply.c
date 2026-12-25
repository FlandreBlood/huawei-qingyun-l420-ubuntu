// SPDX-License-Identifier: GPL-2.0-only
/* Only L420 ip@10. Mirrors kr9a0 ip_power_set for the no-hwlock case.
 * No power transition during probe or teardown. Never touch other domains.
 */
#include <linux/arm-smccc.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
static bool power;
module_param(power,bool,0400);
MODULE_PARM_DESC(power,"Allow ASP supply transitions by regulator consumers");
static int asp_power(struct regulator_dev *r, bool on)
{
 struct arm_smccc_res res;
 bool *state = rdev_get_drvdata(r);
 if (!power) return -EACCES;
 if (*state == on) return 0;
 arm_smccc_smc(0xc500fff0UL,10,on,0,0,0,0,0,&res);
 if ((int)res.a0) return -EIO;
 *state = on;
 return 0;
}
static int asp_enable(struct regulator_dev *r) { return asp_power(r,true); }
static int asp_disable(struct regulator_dev *r) { return asp_power(r,false); }
static int asp_status(struct regulator_dev *r) { return *(bool *)rdev_get_drvdata(r); }
static const struct regulator_ops ops = {
 .enable=asp_enable,.disable=asp_disable,.is_enabled=asp_status,
};
static const struct regulator_desc desc = {
 .name="l420-asp", .id=10, .type=REGULATOR_VOLTAGE, .owner=THIS_MODULE, .ops=&ops,
};
static int asp_probe(struct platform_device *pdev)
{
 struct device *dev=&pdev->dev;
 struct regulator_config c = {.dev=dev};
 struct regulator_init_data *init;
 struct regulator_dev *r;
 struct device_node *np;
 const char *name;
 u32 id, n, fake;
 if (!of_machine_is_compatible("hisilicon,baltimore")) return -ENODEV;
 np=of_find_node_by_path("/regulator_ip@0xFFF05000/ip@10");
 if (!np) return -ENODEV;
 if (np->parent != dev->of_node || !of_device_is_compatible(np,"ip-regulator-atf") ||
     of_property_read_string(np,"regulator-name",&name) || strcmp(name,"asp") ||
     of_property_read_u32(np,"regulator-id",&id) || id != 10 ||
     of_property_read_u32(np,"regulator-clk-num",&n) || n ||
     of_property_read_u32(np,"regulator-is-fake",&fake) || fake ||
     of_property_read_bool(np,"need-to-hwlock")) {
  of_node_put(np);
  return -ENODEV;
 }
 c.driver_data = devm_kzalloc(dev,sizeof(bool),GFP_KERNEL);
 init = devm_kzalloc(dev,sizeof(*init),GFP_KERNEL);
 if (!c.driver_data || !init) { of_node_put(np); return -ENOMEM; }
 init->constraints.name="asp";
 init->constraints.valid_ops_mask=REGULATOR_CHANGE_STATUS;
 c.init_data=init;
 c.of_node=np;
 r=devm_regulator_register(dev,&desc,&c);
 of_node_put(np);
 if (IS_ERR(r)) return dev_err_probe(dev,PTR_ERR(r),"ASP supply\\n");
 dev_info(dev,"registered ASP only, transitions allowed=%d\n",power);
 return 0;
}
static const struct of_device_id ids[]={{.compatible="hisilicon,regulator_ip_atf_core"},{}};
static struct platform_driver asp_supply_driver = {
 .driver={.name="l420_asp_supply",.of_match_table=ids,.suppress_bind_attrs=true},
 .probe=asp_probe,
};
module_platform_driver(asp_supply_driver);
MODULE_DESCRIPTION("Kirin 9006C firmware ASP supply");
MODULE_LICENSE("GPL");
