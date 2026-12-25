// SPDX-License-Identifier: GPL-2.0-only
/* KLVV-W5821D: firmware owns G3D voltage, clocks and resets as one domain.
 * No writes to CRG, HW_VOTE or PMIC. Report the effective clock sampled
 * during the firmware power-up. Never invent an OPP from a static rate. */
#include <linux/module.h>
#include <linux/dmi.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/delay.h>
#include <linux/iopoll.h>
#include <linux/ioport.h>
#include <linux/of_address.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include "mail.h"
#include "identity.h"
#include <linux/bitfield.h>
#include "panfrost_regs.h"
static bool power;
module_param(power, bool, 0400);
static struct platform_device *provider;
struct g3d {
 struct clk_hw hw;
 struct kl_g3d rail;
 struct kl_io io;
 void __iomem *crg,*gpu,*mb;
 unsigned long hz;
 bool fault;
};
static bool off_state(struct g3d *g)
{
 return !(readl(g->crg+0x3c)&0x40038) && (readl(g->crg+0x8c)&0x3c)==0x3c;
}
static bool on_state(struct g3d *g)
{
 return (readl(g->crg+0x3c)&0x40028)==0x40028 && !(readl(g->crg+0x8c)&0x2c);
}
static bool available(struct g3d *g)
{
 return (readl(g->crg+0x2c)&12)==12 && !(readl(g->crg+0x80)&12) &&
        readl(g->mb+M_MODE)==16 && !readl(g->mb+M_SRC) &&
        readl(g->mb+M_DST)==8 && !(readl(g->mb+M_RAW)&BIT(14)) && readl(g->mb+M_LOCK)<=1;
}
static int switch_to_state(struct g3d *g,enum kl_power target)
{
 u32 locked, val;
 int ret;
 if(!power || g->fault || !available(g))return -EBUSY;
 locked=readl(g->mb+M_LOCK);
 ret=kl_g3d_set(&g->rail,target);
 if(locked==1 && !readl(g->mb+M_LOCK) && available(g)){
  writel(1,g->mb+M_LOCK);
  if(readl(g->mb+M_LOCK)!=1 && !ret)ret=-EIO;
 }
 if(!ret && target==KL_OFF){
  ret=readl_poll_timeout(g->crg+0x8c,val,(val&0x3c)==0x3c,10,10000);
  if(!ret && !off_state(g))ret=-EIO;
 }
 if(!ret && (!available(g) || readl(g->mb+M_LOCK)!=locked))ret=-EIO;
 if(ret)g->fault=true;
 pr_info("KL-G3D-CCF target=%d issued=%u rc=%d clock=%x reset=%x idle=%d\n",
         target,g->io.issued,ret,readl(g->crg+0x3c)&0x40038,readl(g->crg+0x8c)&0x3c,available(g));
 return ret;
}
static int measure(struct g3d *g)
{
 void __iomem *m=g->gpu;
 u32 a,b,y,raw;
 u64 start,ns,hz;
 if(!on_state(g))return -EIO;
 if(readl(m+GPU_ID)!=0x92020010 || readl(m+GPU_MMU_FEATURES)!=0x2830 ||
    readl(m+GPU_AS_PRESENT)!=255 || readl(m+GPU_JS_PRESENT)!=7 ||
    readl(m+GPU_SHADER_PRESENT_LO)!=0x77777777 || readl(m+GPU_SHADER_PRESENT_HI) ||
    readl(m+GPU_STATUS)!=BIT(8) || readl(m+GPU_FAULT_STATUS) ||
    readl(m+SHADER_READY_LO) || readl(m+SHADER_READY_HI) ||
    readl(m+0x1000) || readl(m+MMU_INT_RAWSTAT))return -ENODEV;
 raw=readl(m+GPU_INT_RAWSTAT);
 if(raw & ~BIT(8))return -EBUSY;
 a=readl(m+GPU_CYCLE_COUNT_LO);
 udelay(10);
 if(readl(m+GPU_CYCLE_COUNT_LO)!=a)return -EBUSY;
 writel(GPU_CMD_CYCLE_COUNT_START,m+GPU_CMD);
 readl(m+GPU_STATUS);
 udelay(10);
 start=ktime_get_ns();
 a=readl(m+GPU_CYCLE_COUNT_LO);
 udelay(200);
 b=readl(m+GPU_CYCLE_COUNT_LO);
 ns=ktime_get_ns()-start;
 writel(GPU_CMD_CYCLE_COUNT_STOP,m+GPU_CMD);
 readl(m+GPU_STATUS);
 udelay(10);
 y=readl(m+GPU_CYCLE_COUNT_LO);
 udelay(10);
 if(!ns || ns>2000000 || y!=readl(m+GPU_CYCLE_COUNT_LO) ||
    readl(m+GPU_STATUS)!=BIT(8) || readl(m+GPU_FAULT_STATUS) ||
    readl(m+GPU_INT_RAWSTAT)!=raw)return -EIO;
 hz=div64_u64((u64)(b-a)*NSEC_PER_SEC,ns);
 if(hz<100000000 || hz>1200000000)return -ERANGE;
 WRITE_ONCE(g->hz,(unsigned long)hz);
 pr_info("KL-G3D-CCF id=92020010 cycles=%u elapsed=%llu ns sampled=%llu Hz\n",b-a,ns,hz);
 return 0;
}
static int rail_enable(struct regulator_dev *r)
{
 struct g3d *g=rdev_get_drvdata(r);
 int ret;
 if(!off_state(g) || g->rail.state!=KL_OFF)return -EBUSY;
 ret=switch_to_state(g,KL_ON);
 if(ret)return ret;
 ret=measure(g);
 if(ret && switch_to_state(g,KL_OFF))return -EIO;
 return ret;
}
static int rail_disable(struct regulator_dev *r)
{
 struct g3d *g=rdev_get_drvdata(r);
 int ret;
 if(g->rail.state!=KL_ON)return -EIO;
 ret=switch_to_state(g,KL_OFF);
 if(!ret)WRITE_ONCE(g->hz,0);
 return ret;
}
static int rail_status(struct regulator_dev *r)
{
 struct g3d *g=rdev_get_drvdata(r);
 if(g->fault)return -EIO;
 if(g->rail.state==KL_ON && on_state(g))return 1;
 if(g->rail.state==KL_OFF && off_state(g))return 0;
 return -EIO;
}
static const struct regulator_ops rops={.enable=rail_enable,.disable=rail_disable,.is_enabled=rail_status};
static const struct regulator_desc desc={.name="l420-g3d",.id=11,.type=REGULATOR_VOLTAGE,.owner=THIS_MODULE,.ops=&rops};
static unsigned long current_rate(struct clk_hw *hw,unsigned long parent)
{
 struct g3d *g=container_of(hw,struct g3d,hw);
 return READ_ONCE(g->hz);
}
static const struct clk_ops cops={.recalc_rate=current_rate};
static int __init start(void)
{
 struct platform_device *gpu;
 struct device_node *np,*reg;
 struct device *dev;
 struct regulator_dev *r;
 struct clk_init_data ci={.name="l420-g3d-fw",.ops=&cops,.flags=CLK_GET_RATE_NOCACHE};
 struct regulator_config cfg={};
 struct regulator_init_data *init;
 struct g3d *g;
 int ret=-EBUSY;
 if(!board())return -ENODEV;
 np=of_find_node_by_path("/mali@FED40000");
 gpu=of_find_device_by_node(np);
 reg=of_parse_phandle(np,"gpu-supply",0);
 of_node_put(np);
 if(!gpu || !reg || gpu->dev.driver || strcmp(dev_name(&gpu->dev),"fed40000.mali"))goto put;
 provider=platform_device_register_simple("l420-g3d-provider",PLATFORM_DEVID_NONE,NULL,0);
 if(IS_ERR(provider)){ret=PTR_ERR(provider);goto put;}
 dev=&provider->dev;
 if(!devres_open_group(dev,provider,GFP_KERNEL)){platform_device_unregister(provider);ret=-ENOMEM;goto put;}
 ret=-ENOMEM;
 g=devm_kzalloc(dev,sizeof(*g),GFP_KERNEL);
 init=devm_kzalloc(dev,sizeof(*init),GFP_KERNEL);
 if(!g || !init)goto fail;
 ret=-EBUSY;
 if(!devm_request_mem_region(dev,0xfed01000,4096,"l420-g3d-ipc"))goto fail;
 g->mb=devm_ioremap(dev,0xfed01000,4096);
 g->crg=devm_ioremap(dev,0xfff05000,4096);
 g->gpu=devm_ioremap(dev,0xfed40000,0x4000);
 if(!g->mb || !g->crg || !g->gpu){ret=-ENOMEM;goto fail;}
 if(!available(g) || !off_state(g))goto fail;
 g->io=(struct kl_io){.arg=g->mb,.get=mb_get,.put=mb_put,.poll=mb_poll};
 kl_config(&g->rail,&g->io);
 init->constraints.name="g3d";
 init->constraints.valid_ops_mask=REGULATOR_CHANGE_STATUS;
 cfg.driver_data=g;cfg.dev=dev;cfg.of_node=reg;cfg.init_data=init;
 r=devm_regulator_register(dev,&desc,&cfg);
 if(IS_ERR(r)){ret=PTR_ERR(r);goto fail;}
 g->hw.init=&ci;
 ret=devm_clk_hw_register(dev,&g->hw);
 if(ret)goto fail;
 ret=devm_clk_hw_register_clkdev(dev,&g->hw,NULL,"fed40000.mali");
 if(ret)goto fail;
 pr_info("KL-G3D-CCF registered power=%d idle=1\n",power);
 goto put;
fail:
 devres_release_group(&provider->dev,provider);
 platform_device_unregister(provider);
put:
 if(gpu)put_device(&gpu->dev);
 of_node_put(reg);
 return ret;
}
static void __exit finish(void)
{
 devres_release_group(&provider->dev,provider);
 platform_device_unregister(provider);
 pr_info("KL-G3D-CCF provider removed\n");
}
module_init(start);
module_exit(finish);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 firmware G3D regulator and sampled clock");
