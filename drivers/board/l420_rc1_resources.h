// SPDX-License-Identifier: GPL-2.0-only
/* Facts about the factory tree only. Do not map an aperture until powered. */
#ifndef L420_RC1_RESOURCES_H
#define L420_RC1_RESOURCES_H
#include <linux/dmi.h>
#include <linux/of.h>
#include <linux/of_address.h>
struct klvv_rc1 {
 struct resource dbi, apb, phy, cfg, ctrl, tcu;
 u32 sid, smmuid, ref_perst[2], perst_access[2], perst_reset[2], spi;
 u64 iova_base, iova_size, align;
};
static int klvv_window(struct device_node *n, const char *name,
                       struct resource *r, u64 base, u64 size)
{
 int i = name ? of_property_match_string(n, "reg-names", name) : 0;
 if (i < 0 || of_address_to_resource(n, i, r) ||
     r->start != base || resource_size(r) != size)
  return -EINVAL;
 return 0;
}
static int klvv_rc1_read(struct klvv_rc1 *r)
{
 struct device_node *rc, *phy, *pool;
 struct of_phandle_args io = {}, rst = {};
 u32 id, irq[3], lanes;
 int ret = -ENODEV;

 if (!dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
     of_property_read_u32(of_root,"board_id",&id) || id != 0x233d93)
  return ret;
 rc = of_find_node_by_path("/pcie_kport_rc@0xefc00000");
 if (!rc) return ret;
 phy = of_get_child_by_name(rc,"pcie_kport_phy");
 pool = of_get_child_by_name(rc,"iova_info");
 if (!pool || !phy || !of_device_is_compatible(phy,"pcie,xw-phy") ||
     !of_device_is_compatible(rc,"pcie-kport,rc") ||
     of_property_read_u32(rc,"rc-id",&id) || id != 1 ||
     of_property_read_u32(rc,"num-lanes",&lanes) || lanes != 1 ||
     of_property_present(rc,"iommu-map"))
  goto done;
 ret = -EINVAL;
 if (of_parse_phandle_with_args(rc,"iommus","#iommu-cells",0,&io))
  goto done;
 if (io.args_count != 2 || io.args[0] != 15 || io.args[1] != 0 ||
     !of_device_is_compatible(io.np,"mm,smmu-v3") ||
     of_property_read_u32(io.np,"smmuid",&r->smmuid) || r->smmuid != 4)
  goto put_io;
 r->sid = io.args[0];
 if (of_parse_phandle_with_args(rc,"reset-gpio","#gpio-cells",0,&rst))
  goto put_io;
 if (rst.args_count != 2 || rst.args[0] != 6 || rst.args[1] ||
     !of_node_name_eq(rst.np,"gpio") ||
     of_property_read_u32_index(rst.np,"reg",1,&id) || id != 0xfec1a000)
  goto put_rst;
 if (klvv_window(rc,"dbi",&r->dbi,0xefc00000,0x400000) ||
     klvv_window(rc,"apb",&r->apb,0xf8486000,0x1000) ||
     klvv_window(rc,"phy",&r->phy,0xf8580000,0x80000) ||
     klvv_window(rc,"config",&r->cfg,0xec400000,0x2000) ||
     klvv_window(rc,"hsdt_sctrl",&r->ctrl,0xf8482000,0x1000) ||
     klvv_window(io.np,NULL,&r->tcu,0xf8500000,0x60000))
  goto put_rst;
 if (of_property_read_u64(pool,"start-addr",&r->iova_base) ||
     of_property_read_u64(pool,"size",&r->iova_size) ||
     of_property_read_u64(pool,"iova-align",&r->align) ||
     r->iova_base != 0x40000000 || r->iova_size != 0x80000000 ||
     r->align != 0x8000) goto put_rst;
 if (of_property_read_u32_array(rc,"interrupts",irq,3) ||
     irq[0] || irq[1] != 384 || irq[2] != 4 ||
     of_property_match_string(rc,"interrupt-names","INTa") != 0 ||
     of_property_read_u32_array(rc,"t_ref2perst",r->ref_perst,2) ||
     of_property_read_u32_array(rc,"t_perst2access",r->perst_access,2) ||
     of_property_read_u32_array(rc,"t_perst2rst",r->perst_reset,2))
  goto put_rst;
 r->spi=irq[1];
 ret=0;
put_rst:
 of_node_put(rst.np);
put_io:
 of_node_put(io.np);
done:
 of_node_put(phy);
 of_node_put(pool);
 of_node_put(rc);
 return ret;
}
#endif
