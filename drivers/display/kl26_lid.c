// SPDX-License-Identifier: GPL-2.0-only
/* KLVV EC lid switch. Read only the masked PL061 data line owned by
 * firmware. Never change direction, interrupt masks or the shared clock. */
#include <linux/module.h>
#include <linux/input.h>
#include <linux/dmi.h>
#include <linux/of_address.h>
#include <linux/workqueue.h>
#include <linux/backlight.h>
static void __iomem *bank;
static struct input_dev *lid;
static struct backlight_device *bd;
static struct delayed_work poll;
static int prev,last=-1;
static bool blanked;
static unsigned int edges;
module_param(last,int,0400);
module_param(edges,uint,0400);
static int closed(void){return !(readb(bank+(4<<3)) & BIT(3));}
static void act(int state)
{
 int rc=0;
 if(state==last)return;
 if(state){
  if(!backlight_is_blank(bd)){
   rc=backlight_disable(bd);
   blanked=true;
  }
 }else if(blanked){
  rc=backlight_enable(bd);
  blanked=false;
 }
 if(last!=-1)edges++;
 last=state;
 input_report_switch(lid,SW_LID,state);
 input_sync(lid);
 pr_info("kl26-lid: closed=%d edges=%u power=%d status=%d\n",last,edges,bd->props.power,rc);
}
static void watch(struct work_struct *work)
{
 int now=closed();
 if(now==prev)act(now);
 prev=now;
 queue_delayed_work(system_freezable_wq,&poll,msecs_to_jiffies(120));
}
static int __init begin(void)
{
 struct device_node *np;
 struct resource r;
 u32 id;
 int rc=-ENODEV;
 if(!of_machine_is_compatible("hisilicon,baltimore") ||
    of_property_read_u32(of_root,"board_id",&id) || id!=0x233d93 ||
    !dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D"))return rc;
 np=of_find_node_by_path("/echub_lid");
 if(np && of_device_is_compatible(np,"huawei,echub-lid") &&
    !of_property_read_u32(np,"gpio-key-lid",&id) && id==195)rc=0;
 of_node_put(np);
 if(rc)return rc;
 np=of_find_node_by_path("/amba/gpio@fa8ac000");
 if(np && of_device_is_compatible(np,"arm,pl061") &&
    !of_address_to_resource(np,0,&r) && r.start==0xfa8ac000 && resource_size(&r)==4096)
  bank=ioremap(r.start,4096);
 of_node_put(np);
 if(!bank)return -ENODEV;
 rc=-ENODEV;
 if(readb(bank+0x400)&BIT(3))goto err;
 bd=backlight_device_get_by_name("l420_panel");
 if(!bd)goto err;
 if(bd->props.max_brightness!=760)goto err;
 lid=input_allocate_device();
 if(!lid){rc=-ENOMEM;goto err;}
 lid->name="L420 EC Lid Switch";lid->phys="l420/lid0";lid->id.bustype=BUS_HOST;
 input_set_capability(lid,EV_SW,SW_LID);
 rc=input_register_device(lid);
 if(rc){input_free_device(lid);goto err;}
 prev=closed();
 INIT_DELAYED_WORK(&poll,watch);
 queue_delayed_work(system_freezable_wq,&poll,msecs_to_jiffies(120));
 return 0;
err:
 if(bd)put_device(&bd->dev);
 iounmap(bank);
 return rc;
}
static void __exit finish(void)
{
 cancel_delayed_work_sync(&poll);
 if(blanked)backlight_enable(bd);
 input_unregister_device(lid);put_device(&bd->dev);iounmap(bank);
}
module_init(begin);module_exit(finish);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("QingYun L420 EC lid switch and backlight blanking");
