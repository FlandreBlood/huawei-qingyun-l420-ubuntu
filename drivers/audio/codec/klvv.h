// SPDX-License-Identifier: GPL-2.0-only
#ifndef L420_KLVV_H
#define L420_KLVV_H
#include <linux/of.h>
#include <linux/dmi.h>
/* Hardware observed on the L420 only. All three consumers are on
 * regulator-dummy in 5.4. Do not alias either of the two PMIC LDO8s.
 * A DT with an explicit supply must be reviewed separately. */
static inline bool klvv_no_codec_rails(struct device_node *np)
{
 u32 id,ldo;
 return np && dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") &&
  of_machine_is_compatible("hisilicon,baltimore") &&
  !of_property_read_u32(of_root,"board_id",&id) && id==0x233d93 &&
  of_device_is_compatible(np,"hisilicon,codec-controller") &&
  of_property_match_string(np,"codec-sel","da_combine_v5")==0 &&
  !of_property_read_u32(np,"ldo8_supply",&ldo) && ldo==1 &&
  !of_property_present(np,"codec_ldo8_set_voltage") &&
  !of_property_present(np,"codec_ldo8-supply") &&
  !of_property_present(np,"codec-main-supply") &&
  !of_property_present(np,"codec-anlg-supply");
}
#endif
