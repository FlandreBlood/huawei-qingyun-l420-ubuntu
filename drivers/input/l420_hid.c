// SPDX-License-Identifier: GPL-2.0
/* L420: bridge the two firmware-configured PL061 lines to threaded HID IRQs.
 * Never change GPIO direction, interrupt configuration or shared bank state.
 */
#include <linux/module.h>
#include <linux/of_address.h>
#include <linux/irq.h>
#include <linux/irqdesc.h>
#include <linux/unaligned.h>
#include "i2c-hid.h"
struct port {
 const char *parent, *path;
 u32 gpio, bit, addr, vid, pid;
 void __iomem *base;
 struct i2c_client *client;
 struct delayed_work work;
 int irq;
 bool enabled;
};
static struct port ports[] = {
 {"i2c_designware.4206","/amba/gpio@fec1c000",0xfec1c000,7,0x5d,0x27c6,0x01e0},
 {"i2c_designware.4207","/amba/gpio@fa8ad000",0xfa8ad000,6,0x3a,0x14f3,0x1400}
};
static unsigned int devices=3;
module_param(devices,uint,0400);
static void mask(struct irq_data *d)
{
 struct port *p=irq_data_get_irq_chip_data(d);
 WRITE_ONCE(p->enabled,false);
}
static void unmask(struct irq_data *d)
{
 struct port *p=irq_data_get_irq_chip_data(d);
 WRITE_ONCE(p->enabled,true);
}
static int set_type(struct irq_data *d, unsigned int type)
{
 return type==IRQ_TYPE_LEVEL_LOW ? 0 : -EINVAL;
}
static struct irq_chip bridge={.name="l420-hid",.irq_mask=mask,.irq_unmask=unmask,.irq_set_type=set_type};
static void poll_line(struct work_struct *w)
{
 struct port *p=container_of(to_delayed_work(w),struct port,work);
 if (READ_ONCE(p->enabled) && !(readb(p->base+(4<<p->bit))&BIT(p->bit)))
  generic_handle_irq_safe(p->irq);
 schedule_delayed_work(&p->work,msecs_to_jiffies(4));
}
static struct i2chid_ops ops;
static int probe(struct i2c_client *c)
{
 return i2c_hid_core_probe(c,&ops,1,0);
}
static const struct i2c_device_id ids[]={{"l420_hid",0},{}};
static struct i2c_driver driver={
 .driver={.name="l420_hid"},.id_table=ids,.probe=probe,
 .remove=i2c_hid_core_remove,.shutdown=i2c_hid_core_shutdown
};
static void detach(struct port *p)
{
 if (p->irq>0) {
  cancel_delayed_work_sync(&p->work);
  if (!IS_ERR_OR_NULL(p->client)) i2c_unregister_device(p->client);
  irq_set_chip_and_handler(p->irq,NULL,NULL);
  irq_set_chip_data(p->irq,NULL);
  irq_free_descs(p->irq,1);
 }
 if (p->base) iounmap(p->base);
}
static bool clock_ok(struct port *p)
{
 bool ao=p->bit==6;
 struct device_node *n=of_find_compatible_node(NULL,NULL,ao?
    "hisilicon,clk-cs-extreme-sctrl":"hisilicon,clk-cs-extreme-crgctrl");
 struct resource r;
 u32 gate,reset,bit=ao?BIT(14):BIT(10);
 void __iomem *base;
 bool valid=n && !of_address_to_resource(n,0,&r) &&
   r.start==(ao?0xfa89b000:0xfff05000) && resource_size(&r)==4096;
 of_node_put(n);
 if (!valid) return false;
 base=ioremap(r.start,4096);
 if (!base) return false;
 gate=readl(base+(ao?0x16c:0x1c));
 reset=readl(base+(ao?0x208:0x74));
 iounmap(base);
 return gate!=~0U && (gate&bit) && !(reset&bit);
}
static int attach(struct port *p)
{
 int i,ret=-ENODEV;
 struct i2c_adapter *a;
 struct resource r;
 struct device_node *np;
 u8 tx[2]={1,0},rx[30]={};
 struct i2c_msg m[2]={{.addr=p->addr,.len=2,.buf=tx},
  {.addr=p->addr,.flags=I2C_M_RD,.len=sizeof(rx),.buf=rx}};
 struct i2c_board_info info={I2C_BOARD_INFO("l420_hid",p->addr)};
 for (i=0;i<32;i++) {
  a=i2c_get_adapter(i);
  if (!a) continue;
  if (a->dev.parent && !strcmp(dev_name(a->dev.parent),p->parent)) break;
  i2c_put_adapter(a);
 }
 if (i==32) return -ENODEV;
 if (i2c_transfer(a,m,2)!=2 || get_unaligned_le16(rx)!=30 ||
     get_unaligned_le16(rx+20)!=p->vid || get_unaligned_le16(rx+22)!=p->pid) goto out;
 np=of_find_node_by_path(p->path);
 if (np && of_device_is_compatible(np,"arm,pl061") &&
     !of_address_to_resource(np,0,&r) && r.start==p->gpio &&
     resource_size(&r)==4096 && clock_ok(p))
  p->base=ioremap(p->gpio,4096);
 of_node_put(np);
 if (!p->base || (readb(p->base+0x400)&BIT(p->bit))) goto out;
 p->irq=irq_alloc_descs(-1,1,1,NUMA_NO_NODE);
 if (p->irq<=0) goto out;
 irq_set_chip_data(p->irq,p);
 irq_set_chip_and_handler(p->irq,&bridge,handle_level_irq);
 irq_clear_status_flags(p->irq,IRQ_NOREQUEST);
 irq_set_noprobe(p->irq);
 info.irq=p->irq;
 INIT_DELAYED_WORK(&p->work,poll_line);
 schedule_delayed_work(&p->work,1);
 p->client=i2c_new_client_device(a,&info);
 if (!IS_ERR(p->client) && device_is_bound(&p->client->dev)) ret=0;
out:
 i2c_put_adapter(a);
 return ret;
}
static void finish(void)
{
 int i;
 for (i=0;i<ARRAY_SIZE(ports);i++) detach(ports+i);
 i2c_del_driver(&driver);
}
static int __init start(void)
{
 u32 board;
 int i,ret,count=0;
 if (!of_machine_is_compatible("hisilicon,baltimore") ||
     of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93) return -ENODEV;
 ret=i2c_add_driver(&driver);
 if (ret) return ret;
 for (i=0;i<ARRAY_SIZE(ports);i++) {
  if (!(devices&BIT(i))) continue;
  ret=attach(ports+i);
  pr_info("L420-HID %s status=%d irq=%d\n",ports[i].parent,ret,ports[i].irq);
  if (!ret) count++;
 }
 if (count) return 0;
 finish();
 return -ENODEV;
}
module_init(start);module_exit(finish);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 keyboard and touchpad firmware handoff");
