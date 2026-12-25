// SPDX-License-Identifier: GPL-2.0-only
/* KLVV-W5821D. Read-only OEM tsens, no trip or regulator programming. */
#include <linux/module.h>
#include <linux/device.h>
#include <linux/arm-smccc.h>
#include <linux/dmi.h>
#include <linux/hwmon.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include "convert.h"

static const char *const names[] = {"cluster0", "cluster1", "cluster2", "gpu"};
static DEFINE_MUTEX(read_lock);
static struct device *parent, *mon;
static bool enable;
module_param(enable, bool, 0400);
MODULE_PARM_DESC(enable, "Explicit opt-in to the fixed four OEM read-only sensors");

static int temp_read(struct device *dev, enum hwmon_sensor_types type,
                     u32 attr, int ch, long *mc)
{
 struct arm_smccc_res res;
 if (type != hwmon_temp || attr != hwmon_temp_input || (unsigned int)ch >= ARRAY_SIZE(names))
  return -EOPNOTSUPP;
 mutex_lock(&read_lock);
 arm_smccc_smc(0xc5009900UL, (unsigned long)ch, 0, 0, 0, 0, 0, 0, &res);
 mutex_unlock(&read_lock);
 return adc_mc(res.a0, mc);
}

static int temp_name(struct device *dev, enum hwmon_sensor_types type,
                     u32 attr, int ch, const char **s)
{
 if (type != hwmon_temp || attr != hwmon_temp_label || (unsigned int)ch >= ARRAY_SIZE(names))
  return -EOPNOTSUPP;
 *s = names[ch];
 return 0;
}
static const struct hwmon_ops ops = {
 .visible = 0444, .read = temp_read, .read_string = temp_name
};
#define INPUT_LABEL (HWMON_T_INPUT | HWMON_T_LABEL)
static const struct hwmon_channel_info *const channels[] = {
 HWMON_CHANNEL_INFO(temp, INPUT_LABEL, INPUT_LABEL, INPUT_LABEL, INPUT_LABEL), NULL
};
static const struct hwmon_chip_info chip = {.ops = &ops, .info = channels};

static bool scalar(struct device_node *np, const char *key, u32 want)
{
 u32 v;
 return of_property_count_u32_elems(np,key)==1 &&
        !of_property_read_u32(np,key,&v) && v==want;
}
static bool matching_node(struct device_node *np)
{
 char prop[64];
 int i;
 const char *s;
 u32 mode[8];
 if (!np || !of_device_is_available(np) || !of_device_is_compatible(np,"ithermal,tsens") ||
     !scalar(np,"ithermal,sensors",8) || !scalar(np,"ithermal,tsensor_adc_start_value",464) ||
     !scalar(np,"ithermal,tsensor_adc_end_value",780) ||
     of_property_present(np,"ithermal,tsensor_adc_delta_value") ||
     of_property_count_strings(np,"ithermal,tsensor_name")!=8 ||
     of_property_count_u32_elems(np,"ithermal,tsensor_mode")!=8 ||
     of_property_read_u32_array(np,"ithermal,tsensor_mode",mode,8)) return false;
 for (i=0;i<ARRAY_SIZE(names);i++) {
  if (mode[i]!=1 || of_property_read_string_index(np,"ithermal,tsensor_name",i,&s) ||
      strcmp(s,names[i])) return false;
  snprintf(prop,sizeof(prop),"ithermal,detect_%s_regno",names[i]);
  if (!scalar(np,prop,i)) return false;
  snprintf(prop,sizeof(prop),"ithermal,detect_%s_sensortype",names[i]);
  if (of_property_present(np,prop) && !scalar(np,prop,0)) return false;
 }
 return true;
}
static int __init setup_tsens(void)
{
 struct device_node *np;
 const char *s;
 bool ok;
 int i,ret;
 long val;
 if (!enable || !dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
     !of_device_is_compatible(of_root,"hisilicon,baltimore") ||
     !scalar(of_root,"board_id",0x233d93)) return -ENODEV;
 np=of_find_node_by_path("/psci");
 ok=np && !of_property_read_string(np,"method",&s) && !strcmp(s,"smc");
 of_node_put(np);
 if (!ok) return -ENODEV;
 np=of_find_node_by_path("/tsens@0");
 ok=matching_node(np);
 of_node_put(np);
 if (!ok) return -ENODEV;
 for (i=0;i<ARRAY_SIZE(names);i++) {
  ret=temp_read(NULL,hwmon_temp,hwmon_temp_input,i,&val);
  if (ret) return ret;
  pr_info("KL-TSENS %s %ld mC\n",names[i],val);
 }
 parent=root_device_register("l420-tsens");
 if (IS_ERR(parent)) return PTR_ERR(parent);
 mon=hwmon_device_register_with_info(parent,"l420tsens",NULL,&chip,NULL);
 if (IS_ERR(mon)) {
  root_device_unregister(parent);
  return PTR_ERR(mon);
 }
 return 0;
}
static void __exit stop_tsens(void)
{
 hwmon_device_unregister(mon);
 root_device_unregister(parent);
}
module_init(setup_tsens);
module_exit(stop_tsens);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Read-only L420 CPU and Mali temperature monitor");
