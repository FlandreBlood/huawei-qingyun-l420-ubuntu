static u32 mb_get(void *v,u32 a) { return readl((void __iomem *)v+a); }
static void mb_put(void *v,u32 a,u32 x) { writel(x,(void __iomem *)v+a); }
static int mb_poll(void *v,u32 a,u32 mask,u32 x,unsigned int us)
{
	u32 s;
	return readl_poll_timeout((void __iomem *)v+a,s,(s&mask)==x,5,us);
}
static bool same(struct device_node *n,const char *name,u32 val)
{
	u32 v;
	return n && !of_property_read_u32(n,name,&v) && v==val;
}
static bool matches(struct device_node *n,u32 addr,u32 len)
{
	struct resource r;
	return n && of_device_is_available(n) && !of_address_to_resource(n,0,&r) &&
		r.start==addr && resource_size(&r)==len;
}
static bool board(void)
{
	struct device_node *ipc,*m,*gpu,*reg,*c;
	u32 tx[2],rx[2];
	bool ok;
	if (!dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
	    !of_machine_is_compatible("hisilicon,baltimore") ||
	    !same(of_root,"board_id",0x233d93))
		return false;
	ipc=of_find_node_by_path("/ipc@FED01000");
	m=of_find_node_by_path("/ipc@FED01000/mailbox-14");
	gpu=of_find_node_by_path("/mali@FED40000");
	c=of_find_node_by_path("/clk_crgctrl@0xFFF05000");
	reg=gpu?of_parse_phandle(gpu,"gpu-supply",0):NULL;
	ok=matches(ipc,0xfed01000,4096) && matches(gpu,0xfed40000,16384) &&
		matches(c,0xfff05000,4096) && m && reg &&
		of_device_is_compatible(ipc,"hisilicon,HiIPCV230") &&
		of_device_is_compatible(m,"HiIPCV230,tx-mailbox-fast") &&
		same(ipc,"capability",8) && !of_property_present(ipc,"ipc_version") &&
		same(ipc,"unlock_key",KEY) && same(m,"index",14) && same(m,"used",1) &&
		same(m,"src_bit",1) && same(m,"des_bit",3) && same(m,"timeout",300) &&
		of_property_match_string(m,"rproc","IPC_ACPU_LPM3_MBX_2")==0 &&
		of_device_is_compatible(reg,"ip-regulator-lpm") &&
		same(reg,"regulator-id",11) && same(reg,"regulator-is-fake",0) &&
		of_property_match_string(reg,"regulator-name","g3d")==0 &&
		!of_property_read_u32_array(reg,"ip_to_lpm_enable_step",tx,2) &&
		!of_property_read_u32_array(reg,"ip_to_lpm_disable_step",rx,2) &&
		tx[0]==0x30004 && !tx[1] && rx[0]==0x30104 && !rx[1];
	of_node_put(reg);of_node_put(c);of_node_put(gpu);of_node_put(m);of_node_put(ipc);
	return ok;
}
