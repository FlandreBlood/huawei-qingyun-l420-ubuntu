/* SPDX-License-Identifier: GPL-2.0-only */
/* This routine is invoked only with the sole live host domain verified,
 * no children, Link Disable/idle and both device locks held. */
static bool tbu_done;
static int tbu_step(struct hw *x)
{
 u32 a,cr;
 int rc=-EIO;
 bool requested=false;
 if(readl(x->id+0x20)!=0x1d || readl(x->id+0x24)!=0x1d ||
    readl(x->id+0x44)!=BIT(20) || readl(x->tbu)!=0x10100f02 ||
    readl(x->tbu+4) || readl(x->hs+0x604) || readl(x->hs+0x608) ||
    (readl(x->dbi+4)&7) || (readl(x->ctrl+0x400)&0x8020)) return -EBUSY;
 writel(0x01000f00,x->hs+0x604);
 if(readl(x->hs+0x604)!=0x01000f00) goto restore;
 writel(0x01000f00,x->hs+0x608);
 if(readl(x->hs+0x608)!=0x01000f00) goto restore;
 requested=true;
 writel(0x10100f03,x->tbu);
 cr=readl(x->tbu);
 if(!readl_poll_timeout_atomic(x->tbu+4,a,(a&3)==3,1,1000) &&
    a==0xf03 && cr==0x10100f03 && !(readl(x->dbi+4)&7)) rc=0;
 pr_info("KL-TBU sid=%x:%x req=%x ack=%x rc=%d\n",readl(x->hs+0x604),readl(x->hs+0x608),cr,a,rc);
 if(!rc) rc=train_once(x);
 /* Do not disconnect if controller teardown did not complete. */
 while((readl(x->dbi+4)&7) || (readl(x->ctrl+0x400)&0x8020) ||
       readl(x->ctrl+0x1c)!=0x400 || (readl(x->atu+4)&BIT(31)) ||
       (readl(x->atu+0x204)&BIT(31))) {
  pr_err_once("KL-TBU holding domain, link or BAR window still live\n");
  msleep(500);
 }
restore:
 if(requested) {
  writel(0x10100f02,x->tbu);
  /* Missing disconnect ACK is never a reason to take down power. */
  while(readl_poll_timeout(x->tbu+4,a,(a&3)==1,1,1000) || readl(x->tbu)!=0x10100f02) {
   pr_err_once("KL-TBU hold domain, disconnect ack=%x\n",a);
   msleep(500);
  }
  tbu_done=true;
  pr_info("KL-TBU disconnected ack=%x\n",a);
 }
 writel(0,x->hs+0x608);
 writel(0,x->hs+0x604);
 if(readl(x->hs+0x604) || readl(x->hs+0x608)) rc=-EIO;
 return rc;
}
