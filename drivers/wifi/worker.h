/* SPDX-License-Identifier: GPL-2.0-only */
static int kl_read_matrix(void)
{
 void *raw=NULL;
 u8 expected[32],got[32];
 const size_t size=sizeof(kl_matrix_data);
 ssize_t n;
 int rc=-EBADMSG;
 if(hex2bin(expected,"24817754ed5758c2ac687e0eecc4e42701e862e0de0ac149f3ea128afad90650",32))return -EINVAL;
 n=kernel_read_file_from_path_initns("/vendor/firmware/hi1105/pilot/kl-matrix.bin",
                                    0,&raw,size,NULL,READING_FIRMWARE);
 if(n<0)return n;
 if(n==size){
  sha256(raw,size,got);
  if(!memcmp(expected,got,32)){
   memcpy(kl_matrix_data,raw,size);
   rc=0;
  }
 }
 vfree(raw);
 return rc;
}
static int worker(void *unused)
{
 int ret=kl_read_matrix();
 if(ret)goto finish;
 if(initial>=54){
  void *raw=NULL;
  ssize_t bytes=kernel_read_file_from_path_initns("/run/lab12/klvv-nv/pa605",0,&raw,544,NULL,READING_FIRMWARE);
  int j;
  if(bytes!=544){if(bytes>0)memzero_explicit(raw,bytes);vfree(raw);ret=-EBADMSG;goto finish;}
  memcpy(kl_pa_pair,raw,544);memzero_explicit(raw,544);vfree(raw);
  for(j=0;j<30;j++)
   if(!get_unaligned_le32(kl_pa_pair+272*(j/15)+12*(j%15))){ret=-EBADMSG;goto finish;}
  if(kl_pa_pair[270] || kl_pa_pair[271] || kl_pa_pair[542]!=1 || kl_pa_pair[543]){ret=-EINVAL;goto finish;}
 }
 if(initial==61){
  void *raw=NULL;
  ssize_t size=kernel_read_file_from_path_initns("/run/lab12/klvv-nv/MACWLAN.bin",0,&raw,12,NULL,READING_FIRMWARE);
  if(size!=12 || hex2bin(kl_sta_mac,raw,6) || (kl_sta_mac[0]&1) || !memchr_inv(kl_sta_mac,0,6))ret=-EBADMSG;
  if(size>0)memzero_explicit(raw,size);
  vfree(raw);if(ret)goto finish;
 }

 ret=kl_scan_open();if(ret)goto finish;
 /* Check before creating an IOMMU master. Never publish net children on RC1. */
 {
  struct device_node *node=of_find_node_by_path("/pcie_kport_rc@0xefc00000");
  struct platform_device *rc1=node?of_find_device_by_node(node):NULL;
  of_node_put(node);
  if(!rc1){ret=-ENODEV;goto finish;}
  if(rc1==ks.pdev || rc1->dev.driver || device_for_each_child(&rc1->dev,NULL,child))ret=-EBUSY;
  put_device(&rc1->dev);
  if(ret)goto finish;
 }
 ret=pci_register_driver(&kl_pci);
 if(!ret){
  ret=stage_entry();
  pci_unregister_driver(&kl_pci);
 }
finish:
 WRITE_ONCE(air_state,4);
 kl_scan_close(ret);
 memzero_explicit(kl_aps,sizeof(kl_aps));
 memzero_explicit(air_pair,sizeof(air_pair));memzero_explicit(air_ssid,sizeof(air_ssid));
 memzero_explicit(sta_bssid,sizeof(sta_bssid));
 memzero_explicit(kl_sta_mac,sizeof(kl_sta_mac));
 memzero_explicit(kl_pa_pair,sizeof(kl_pa_pair));
 put_device(&tcu4->dev);
 tcu4=NULL;
 pr_info("KL-CYCLE peer released rc=%d\n",ret);
 module_put_and_kthread_exit(ret);
}
static bool optin;
module_param(optin,bool,0400);
static int __init combined(void)
{
 struct device_node *n;
 struct task_struct *task;
 if(ac149 && (ac149>2 || rf149!=2 || retry_mode || init_rates))return -EINVAL;
 if(rf149>2 || (rf149 && (stock_scan!=2 || !join_rates || rateplan || chain_mode!=3)))return -EINVAL;
 if(stock_scan>2 || ap_profile || join_sync || ht20 || wmm_trial || rateplan>1 || sta_channel!=6 || !sta_valid(sta_channel))return -EINVAL;
 if(monitor!=1 && monitor!=6)return -EINVAL;
 if(initial!=61 || bind_test!=2 || transfer!=2 || !samples || samples>260)return -EINVAL;
 if((bind_test!=1 && bind_test!=2) || (bind_test==1 && (transfer || boot_wifi)) ||
    (bind_test==2 && (boot_wifi!=4 || transfer>2)))return -EINVAL;
 if (rom!=2 || window!=1 || cfgstage!=3 || train!=2 || !optin || fabric!=2 || tcuid!=2 || config_check!=1 || phase!=2 ||
     !tune || !por || !endpoint || !cycle || !inspect || !trial || !lock_only) return -EINVAL;
 n=of_find_node_by_path("/smmuv3_hsdt1");
 if(!n) return -ENODEV;
 tcu4=of_find_device_by_node(n);
 of_node_put(n);
 if (!tcu4) return -ENODEV;
 if(tcu4->dev.driver || strcmp(dev_name(&tcu4->dev),"f8500000.smmuv3_hsdt1")) {
  put_device(&tcu4->dev);
  return -EBUSY;
 }
 __module_get(THIS_MODULE);
 task=kthread_run(worker,NULL,"kl-tcu-test");
 if(IS_ERR(task)) {
  put_device(&tcu4->dev);
  module_put(THIS_MODULE);
  return PTR_ERR(task);
 }
 return 0;
}
static void __exit leave(void){memzero_explicit(kl_pa_pair,sizeof(kl_pa_pair));}
module_init(combined);module_exit(leave);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KLVV rc21 guarded PCI binding test and optional bounded HCC");
