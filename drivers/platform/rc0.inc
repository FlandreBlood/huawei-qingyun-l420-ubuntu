/* MAY PEREN1/PERDIS1 are set/clear aliases. Test only the TCU clock
 * while the TCU remains held in reset. Never touch TCU or endpoint DMA. */
static bool clocktest;
module_param(clocktest, bool, 0400);
static void check_rc0(struct device_node *np, u32 state)
{
 struct of_phandle_args a;
 struct resource r;
 void __iomem *b;
 u32 id, idr0, idr1, idr5, gate, reset, tmp, aw, ar;
 int ret;
 if ((state & 0x8020) != 0x8020 || state == ~0U ||
     of_parse_phandle_with_args(np,"iommus","#iommu-cells",0,&a)) return;
 if (!of_device_is_compatible(a.np,"mm,smmu-v3") || a.args_count!=2 ||
     a.args[0]!=14 || a.args[1]!=0 || of_address_to_resource(a.np,0,&r) ||
     r.start!=0xf8100000 || resource_size(&r)!=0x60000 ||
     of_property_read_u32(a.np,"smmuid",&id) || id!=3 ||
     of_property_read_u32(a.np,"smmu-idr0",&idr0) ||
     of_property_read_u32(a.np,"smmu-idr1",&idr1) ||
     of_property_read_u32(a.np,"smmu-idr5",&idr5)) goto out;
 pr_info("L420-RC0 DT smmuid=%u sid=%u IDRs=%x,%x,%x\n",id,a.args[0],idr0,idr1,idr5);
 if (of_property_match_string(np,"reg-names","hsdt_sctrl")!=4 ||
     of_address_to_resource(np,4,&r) || r.start!=0xf80c1000 || resource_size(&r)!=4096) goto out;
 b=ioremap(r.start,4096);
 if (!b) goto out;
 aw=readl(b+0x604);ar=readl(b+0x608);
 iounmap(b);
 pr_info("L420-RC0 SCTRL AW=%08x AR=%08x sid_match=%d\n",aw,ar,
         (aw&0x100ff00)==0x1000e00 && (ar&0x100ff00)==0x1000e00);
 if (!clocktest || aw==~0U || ar==~0U) goto out;
 b=map_checked("hisilicon,clk-cs-extreme-hsdt-crg",0xf80c0000);
 if (!b) goto out;
 gate=readl(b+0x1c);reset=readl(b+0x68);
 if (gate==0x10293e && reset==0xfc0a && !(readl(b+0x18)&BIT(10))) {
  writel(BIT(10),b+0x10);
  ret=readl_poll_timeout(b+0x1c,tmp,tmp&BIT(10),5,1000);
  pr_info("L420-RC0 TCU gate test rc=%d stat=%08x reset=%08x\n",ret,tmp,readl(b+0x68));
  writel(BIT(10),b+0x14);
  ret=readl_poll_timeout(b+0x1c,tmp,!(tmp&BIT(10)),5,1000);
  pr_info("L420-RC0 TCU restored=%d stat=%08x\n",!ret && tmp==gate && reset==readl(b+0x68),tmp);
 } else pr_info("L420-RC0 clock test skipped: different handoff\n");
 iounmap(b);
out:
 of_node_put(a.np);
}
