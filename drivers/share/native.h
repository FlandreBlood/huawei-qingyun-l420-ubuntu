/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef KL_NATIVE
#define KL_NATIVE
#include <linux/dmi.h>
#include <linux/of_address.h>
#include <linux/pci.h>
extern bool kl_rc1_enabled;
static inline bool kl_board(void)
{
 u32 id;
 return kl_rc1_enabled && of_machine_is_compatible("hisilicon,baltimore") &&
  dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") &&
  !of_property_read_u32(of_root,"board_id",&id) && id==0x233d93;
}
static inline bool kl_tcu(struct device_node *n)
{
 struct resource r;
 u32 i[3],id,cells;
 return n && kl_board() && n->parent==of_root && !strcmp(of_node_full_name(n),"smmuv3_hsdt1") &&
  of_device_is_available(n) && of_device_is_compatible(n,"mm,smmu-v3") &&
  !of_property_read_u32(n,"smmuid",&id) && id==4 &&
  !of_property_read_u32(n,"#iommu-cells",&cells) && cells==2 &&
  !of_address_to_resource(n,0,&r) && r.start==0xf8500000 && resource_size(&r)==0x60000 &&
  !of_property_read_u32_array(n,"interrupts",i,3) && !i[0] && i[1]==440 && i[2]==4 &&
  of_property_match_string(n,"interrupt-names","combined")==0;
}
static inline bool kl_host(struct device_node *n)
{
 struct of_phandle_args a;
 bool ok;
 u32 rc;
 if (!n || !kl_board() ||  n->parent!=of_root || strcmp(of_node_full_name(n),"pcie_kport_rc@0xefc00000") ||
     !of_device_is_available(n) || !of_device_is_compatible(n,"pcie-kport,rc") ||
     of_property_read_u32(n,"rc-id",&rc) || rc!=1 || of_property_present(n,"iommu-map") ||
     of_property_count_u32_elems(n,"iommus")!=3 ||
     of_parse_phandle_with_args(n,"iommus","#iommu-cells",0,&a)) return false;
 ok=kl_tcu(a.np) && a.args_count==2 && a.args[0]==15 && !a.args[1];
 of_node_put(a.np);
 return ok;
}
#endif
