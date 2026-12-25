// SPDX-License-Identifier: GPL-2.0-only
/* L420 PC transport for the Huawei fingerprint HAL. The TEE owns SPI.
 * No template access, no authentication decisions, no reset writes. */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/dmi.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/gpio/driver.h>
#include <linux/gpio/consumer.h>
#include <linux/gpio/machine.h>
#include <linux/miscdevice.h>
#include <linux/pm_wakeup.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/compat.h>
#include <linux/capability.h>
#include <linux/ratelimit.h>

struct kl_fp {
 struct device *dev;
 struct gpio_device *bank;
 struct gpio_desc *pin;
 struct miscdevice misc;
 int irq;
 bool enabled, wake;
 u32 sensor;
 atomic_t edges;
};
static DEFINE_MUTEX(lock);
static struct kl_fp *active;

static int pin_level(struct kl_fp *p)
{
 return gpiod_get_raw_value_cansleep(p->pin);
}
static ssize_t irq_show(struct device *dev,struct device_attribute *a,char *b)
{
 int v=pin_level(dev_get_drvdata(dev));
 return v<0 ? v : sysfs_emit(b,"%d\n",v);
}
static ssize_t irq_store(struct device *dev,struct device_attribute *a,const char *b,size_t n)
{
 return n; /* vendor ACK, read clears the poll event */
}
static DEVICE_ATTR(irq,0600,irq_show,irq_store);
static ssize_t fingerprint_chip_info_show(struct device *dev,struct device_attribute *a,char *b)
{
 struct kl_fp *p=dev_get_drvdata(dev);
 u32 id=READ_ONCE(p->sensor);
 if (!id) return -ENODATA;
 return sysfs_emit(b,"%x--NN\n",id);
}
static DEVICE_ATTR(fingerprint_chip_info,0440,fingerprint_chip_info_show,NULL);
static ssize_t edges_show(struct device *dev,struct device_attribute *a,char *b)
{
 struct kl_fp *p=dev_get_drvdata(dev);
 return sysfs_emit(b,"%d\n",atomic_read(&p->edges));
}
static DEVICE_ATTR_RO(edges);
static struct attribute *fp_attrs[]={
 &dev_attr_irq.attr,&dev_attr_fingerprint_chip_info.attr,&dev_attr_edges.attr,NULL
};
ATTRIBUTE_GROUPS(fp);
static irqreturn_t edge(int n,void *cookie)
{
 struct kl_fp *p=cookie;
 atomic_inc(&p->edges);
 if (READ_ONCE(p->wake)) pm_wakeup_event(p->dev,1000);
 sysfs_notify(&p->dev->kobj,NULL,"irq");
 return IRQ_HANDLED;
}
static void set_enabled(struct kl_fp *p,bool on)
{
 if(p->enabled==on)return;
 if(on) enable_irq(p->irq);
 else disable_irq(p->irq);
 p->enabled=on;
}
static int fp_open(struct inode *i,struct file *f)
{
 if(!capable(CAP_SYS_ADMIN))return -EPERM;
 return nonseekable_open(i,f);
}
static long fp_ioctl(struct file *f,unsigned int cmd,unsigned long arg)
{
 struct kl_fp *p;
 u32 val;
 int result=0;
 void __user *ptr=(void __user *)arg;
 if(!capable(CAP_SYS_ADMIN))return -EPERM;
 mutex_lock(&lock);
 p=active;
 if(!p || f->private_data!=&p->misc){result=-ENODEV;goto out;}
 switch(cmd){
 case _IO('f',1): set_enabled(p,true);break;
 case _IO('f',2): set_enabled(p,false);break;
 case _IO('f',4):
  result=pin_level(p);
  if(result>=0)result=put_user(result,(int __user *)ptr);
  break;
 case _IO('f',5):
 case _IO('f',6):
  if(get_user(val,(u32 __user *)ptr)){result=-EFAULT;break;}
  if(cmd==_IO('f',5)) WRITE_ONCE(p->wake,!!val);
  else WRITE_ONCE(p->sensor,val);
  break;
 default:result=-ENOTTY;
 }
out:
 mutex_unlock(&lock);
 return result;
}
static const struct file_operations fp_ops={
 .owner=THIS_MODULE,.open=fp_open,.unlocked_ioctl=fp_ioctl,
#ifdef CONFIG_COMPAT
 .compat_ioctl=compat_ptr_ioctl,
#endif
};
static bool prop(struct device_node *n,const char *name,u32 expected)
{
 u32 v;
 return !of_property_read_u32(n,name,&v)&&v==expected;
}
static void drop_pin(void *p){gpiochip_free_own_desc(p);}
static void drop_bank(void *b){gpio_device_put(b);}
static int fp_probe(struct platform_device *pdev)
{
 struct device *dev=&pdev->dev;
 struct device_node *n=dev->of_node,*bn;
 struct resource res;
 struct gpio_chip *gc;
 struct kl_fp *p;
 int ret;
 if(!dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D")||
    !n || !of_node_name_eq(n,"fingerprint") || !of_device_is_compatible(n,"fpc,fingerprint") ||
    !prop(n,"fingerprint,is_pc_product",1)||!prop(n,"fingerprint,sensor_type",0x204)||
    !prop(n,"fingerprint,spi_num",1)||!prop(n,"fingerprint,irq_gpio",208)||
    !prop(n,"fingerprint,reset_gpio",27)||!prop(n,"fingerprint,cs_gpio",7)||
    !prop(n,"fingerprint,force_storage_type",1)||!prop(n,"spi-max-frequency",5000000))return -ENODEV;
 p=devm_kzalloc(dev,sizeof(*p),GFP_KERNEL);
 if(!p)return -ENOMEM;
 p->dev=dev;
 bn=of_find_node_by_path("/amba/gpio@fa8ae000");
 if(!bn)return -ENODEV;
 if(of_address_to_resource(bn,0,&res)||res.start!=0xfa8ae000||resource_size(&res)!=4096||
    !of_device_is_compatible(bn,"arm,pl061")){of_node_put(bn);return -ENODEV;}
 p->bank=gpio_device_find_by_fwnode(of_fwnode_handle(bn));of_node_put(bn);
 if(!p->bank)return -EPROBE_DEFER;
 ret=devm_add_action_or_reset(dev,drop_bank,p->bank);
 if(ret)return ret;
 gc=gpio_device_get_chip(p->bank);
 if(!gc||gc->ngpio!=8||gpiochip_line_is_irq(gc,0))return -EBUSY;
 p->pin=gpiochip_request_own_desc(gc,0,"klvv-fp",GPIO_ACTIVE_HIGH,GPIOD_ASIS);
 if(IS_ERR(p->pin))return PTR_ERR(p->pin);
 ret=devm_add_action_or_reset(dev,drop_pin,p->pin);
 if(ret)return ret;
 if(gpiod_get_direction(p->pin)!=1)return -EBUSY;
 p->irq=gpiod_to_irq(p->pin);
 if(p->irq<=0||irq_has_action(p->irq))return -EBUSY;
 ret=devm_device_init_wakeup(dev);
 if(ret)return ret;
 p->wake=true;
 platform_set_drvdata(pdev,p);
 ret=devm_request_threaded_irq(dev,p->irq,NULL,edge,IRQF_TRIGGER_RISING|IRQF_ONESHOT|IRQF_NO_AUTOEN,"klvv-fp",p);
 if(ret)return ret;
 p->misc=(struct miscdevice){.minor=MISC_DYNAMIC_MINOR,.name="fingerprint",.mode=0600,.fops=&fp_ops,.parent=dev};
 ret=misc_register(&p->misc);
 if(ret)return ret;
 mutex_lock(&lock);active=p;mutex_unlock(&lock);
 dev_info(dev,"L420 fingerprint IRQ %d, PC control only, awaiting enable\n",p->irq);
 return 0;
}
static void fp_remove(struct platform_device *pdev)
{
 struct kl_fp *p=platform_get_drvdata(pdev);
 mutex_lock(&lock);
 active=NULL;set_enabled(p,false);
 mutex_unlock(&lock);
 misc_deregister(&p->misc);
}
static const struct of_device_id match[]={{.compatible="fpc,fingerprint"},{}};
static struct platform_driver fp_drv={
 .driver={.name="klvv-fp",.of_match_table=match,.suppress_bind_attrs=true,.dev_groups=fp_groups},
 .probe=fp_probe,.remove=fp_remove,
};
module_platform_driver(fp_drv);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 integrated PC fingerprint interrupt and status transport");
