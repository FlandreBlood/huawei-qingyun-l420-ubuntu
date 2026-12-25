static int worker(void *unused)
{
 int ret=stage_entry();
 put_device(&tcu4->dev);
 tcu4=NULL;
 pr_info("KL-CYCLE rail rollback rc=%d\n",ret);
 module_put_and_kthread_exit(ret);
}
static bool optin;
module_param(optin,bool,0400);
static int __init combined(void)
{
 struct device_node *n;
 struct task_struct *task;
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
static void __exit leave(void){}
module_init(combined);module_exit(leave);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KLVV rc20 BFGX HCI with serialized WLAN power lease");
