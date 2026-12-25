// SPDX-License-Identifier: GPL-2.0
/* Huawei L420 EC. Combined reads only, no charge control or EC writes. */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/i2c.h>
#include <linux/power_supply.h>
#include <linux/workqueue.h>
#include <linux/delay.h>
#include <linux/unaligned.h>
#define P(x) POWER_SUPPLY_PROP_##x
#define EC_ADDR 0x38
struct reading { int pct,mv,ma,temp,flags; };
static struct i2c_client *ec;
static struct power_supply *ac,*bat;
static DEFINE_MUTEX(lock);
static struct reading sample;
static unsigned long stamp;
static u8 pec(const u8 *p, size_t n)
{
 u8 v=0;
 int i;
 while (n--) {
  v ^= *p++;
  for(i=0;i<8;i++) v=(v<<1)^((v&0x80)?7:0);
 }
 return v;
}
static int query(u8 reg,int *val)
{
 bool byte = reg >= 0x80;
 u8 data[11]={EC_ADDR<<1,byte?2:4,byte?0x80:0x51,1,reg,(EC_ADDR<<1)|1};
 u8 *rx=data+6;
 int len=byte?4:5;
 struct i2c_msg msgs[]={
  {.addr=EC_ADDR,.len=4,.buf=data+1},
  {.addr=EC_ADDR,.flags=I2C_M_RD,.len=len,.buf=rx}
 };
 int ret=i2c_transfer(ec->adapter,msgs,2);
 if(ret!=2) return ret<0?ret:-EIO;
 if(rx[0] || rx[1]!=len-3 || pec(data,len+5)!=rx[len-1]) return -EBADMSG;
 *val=byte?rx[2]:get_unaligned_le16(rx+2);
 return 0;
}
static int collect(void)
{
 struct reading r={};
 int i,err;
 static const u8 regs[]={0x90,6,1,9,0x81};
 int *vals[]={&r.pct,&r.mv,&r.ma,&r.temp,&r.flags};
 for(i=0;i<ARRAY_SIZE(regs);i++){
  if(i) msleep(10);
  err=query(regs[i],vals[i]);
  if(err) return err;
 }
 r.temp-=2731;
 r.ma=(s16)r.ma;
 if(r.pct>100 || r.mv<4500 || r.mv>9500 || r.temp < -400 || r.temp>1000)
  return -ERANGE;
 mutex_lock(&lock);
 stamp=jiffies;
 sample=r;
 mutex_unlock(&lock);
 return 0;
}
static int get_prop(struct power_supply *psy,enum power_supply_property prop,
                    union power_supply_propval *v)
{
 struct reading r;
 mutex_lock(&lock);
 if(time_after(jiffies,stamp+30*HZ)) {
  mutex_unlock(&lock);
  return -ENODATA;
 }
 r=sample;
 mutex_unlock(&lock);
 switch(prop){
 case P(ONLINE): v->intval=r.flags&1; break;
 case P(PRESENT): v->intval=!!(r.flags&2);break;
 case P(CAPACITY): v->intval=r.pct;break;
 case P(VOLTAGE_NOW): v->intval=r.mv*1000;break;
 case P(CURRENT_NOW): v->intval=r.ma*1000;break;
 case P(TEMP): v->intval=r.temp;break;
 case P(STATUS):
  if(!(r.flags&1) || r.ma<0) v->intval=POWER_SUPPLY_STATUS_DISCHARGING;
  else if(r.pct==100) v->intval=POWER_SUPPLY_STATUS_FULL;
  else if(r.ma>0) v->intval=POWER_SUPPLY_STATUS_CHARGING;
  else v->intval=POWER_SUPPLY_STATUS_NOT_CHARGING;
  break;
 default:return -EINVAL;
 }
 return 0;
}
static const enum power_supply_property bp[]={P(PRESENT),P(STATUS),P(CAPACITY),
 P(VOLTAGE_NOW),P(CURRENT_NOW),P(TEMP)};
static const enum power_supply_property ap[]={P(ONLINE)};
static const struct power_supply_desc batt_desc={
 .name="BAT0",.type=POWER_SUPPLY_TYPE_BATTERY,
 .properties=bp,.num_properties=ARRAY_SIZE(bp),.get_property=get_prop};
static const struct power_supply_desc ac_desc={
 .name="AC",.type=POWER_SUPPLY_TYPE_MAINS,
 .properties=ap,.num_properties=ARRAY_SIZE(ap),.get_property=get_prop};
static void refresh(struct work_struct *w);
static DECLARE_DELAYED_WORK(poll_ec,refresh);
static void refresh(struct work_struct *w)
{
 int prev=sample.flags,err=collect();
 if(err) pr_warn_ratelimited("L420-EC invalid sample %d\n",err);
 else {
  if(prev!=sample.flags) power_supply_changed(ac);
  power_supply_changed(bat);
 }
 schedule_delayed_work(&poll_ec,5*HZ);
}
static int __init start(void)
{
 struct i2c_adapter *a;
 struct device_node *np;
 u32 board;
 int i,ret;
 if(!of_machine_is_compatible("hisilicon,baltimore") ||
    of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93)
  return -ENODEV;
 np=of_find_compatible_node(NULL,NULL,"huawei,echub_i2c");
 if(!np) return -ENODEV;
 ret=of_property_read_u32(np,"reg",&board);
 of_node_put(np);
 if(ret || board!=EC_ADDR) return -ENODEV;
 for(i=0;i<32;i++){
  a=i2c_get_adapter(i);
  if(!a) continue;
  if(a->dev.parent && !strcmp(dev_name(a->dev.parent),"i2c_designware.4207")) break;
  i2c_put_adapter(a);
 }
 if(i==32) return -ENODEV;
 ec=i2c_new_dummy_device(a,EC_ADDR);
 i2c_put_adapter(a);
 if(IS_ERR(ec)) return PTR_ERR(ec);
 ret=collect();
 if(ret) goto release;
 ac=power_supply_register(&ec->dev,&ac_desc,NULL);
 if(IS_ERR(ac)){ret=PTR_ERR(ac);goto release;}
 bat=power_supply_register(&ec->dev,&batt_desc,NULL);
 if(IS_ERR(bat)){ret=PTR_ERR(bat);power_supply_unregister(ac);goto release;}
 pr_info("L420-EC verified PEC, battery %d%% AC %d\n",sample.pct,sample.flags&1);
 schedule_delayed_work(&poll_ec,5*HZ);
 return 0;
release:
 i2c_unregister_device(ec);
 return ret;
}
static void __exit stop(void)
{
 cancel_delayed_work_sync(&poll_ec);
 power_supply_unregister(bat);
 power_supply_unregister(ac);
 i2c_unregister_device(ec);
}
module_init(start);
module_exit(stop);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Huawei L420 EC battery and mains telemetry");
