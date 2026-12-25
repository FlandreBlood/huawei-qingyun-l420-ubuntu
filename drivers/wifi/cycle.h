#include <linux/kthread.h>
#include "host.h"
#include <linux/platform_device.h>
#include <linux/of_platform.h>
extern int klvv_tcu4_start(struct platform_device *,struct module *,int (*)(struct platform_device *));
extern int klvv_tcu4_stop(struct platform_device *,struct module *,int (*)(struct platform_device *));
static struct platform_device *tcu4;
static struct hw *live;
static int idle_check(struct platform_device *p)
{
 struct hw *h=live;
 int i;
 if (!h || !p || p!=tcu4 || (readl(h->lp+4)&0x11)!=0x11 ||
     readl(h->ctrl+0x1c)!=0x400 || readl(h->ctrl+0x400)&0x8020 ||
     readl(h->dbi)!=0x36a019e5 || (readl(h->dbi+4)&7) ||
     readl(h->tbu)!=0x10100f02 || (tbu_done ? (readl(h->tbu+4)&3)!=1 : readl(h->tbu+4)) ||
     readl(h->hs+0x604) || readl(h->hs+0x608) ||
     readl(h->id+0x44)!=BIT(20)) return -EBUSY;
 for(i=0;i<16;i++)
  if((readl(h->atu+0x200*i+4)|readl(h->atu+0x200*i+0x104))&BIT(31))
   return -EBUSY;
 return 0;
}
static int run_cycle(struct hw *h)
{
 int ret,stop,tries=0;
 u32 val,cr,ack;
 if(readl(h->id+0x44) || readl(h->id+0x20) || readl(h->id+0x24)) return -EBUSY;
 writel(BIT(31)|BIT(20),h->id+0x44);
 if(readl_poll_timeout_atomic(h->id+0x44,val,val==BIT(20),1,1000)) return -ETIMEDOUT;
 live=h; tbu_live=h;
 ret=klvv_tcu4_start(tcu4,THIS_MODULE,idle_check);
 cr=readl(h->id+0x20);ack=readl(h->id+0x24);
 pr_info("KL-CYCLE register=%d cr=%x ack=%x\n",ret,cr,ack);
 if(!ret) {
  if(!(cr&1) || cr!=ack || idle_check(tcu4)) ret=-EIO;
  if(!ret) ret=exercise_and_drop();
  do {
   stop=klvv_tcu4_stop(tcu4,THIS_MODULE,idle_check);
   if(stop) {
    if (!tries++) pr_err("KL-CYCLE stop=%d retaining isolated power and ownership\n",stop);
    msleep(3000);
   }
  } while(stop);
 }
 /* Never release clock/reset while queues or a bound consumer remain live. */
 while(tcu4->dev.driver || readl(h->id+0x20) || readl(h->id+0x24)) {
  pr_err_once("KL-CYCLE holding resources, CR0 or binding active\n");
  msleep(3000);
 }
 live=NULL;
 pr_info("KL-CYCLE detached, CR0=ACK=0 retries=%d rc=%d\n",tries,ret);
 return ret;
}
