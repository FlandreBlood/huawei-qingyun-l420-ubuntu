/* SPDX-License-Identifier: GPL-2.0-only */
/* May RC0; these belong exclusively to the first HS domain. */
#include <linux/arm-smccc.h>
#include <linux/delay.h>
struct stage {
 void __iomem *crg,*ctrl,*root,*cfg,*rtl,*hs,*atu,*tbu,*id,*lp;
};
static bool stopped(struct stage *x)
{
 return readl(x->ctrl+0x400)==0x8028 && readl(x->cfg)==0x816810ec &&
   kl_quiet(readw(x->root+4),readw(x->cfg+4),readw(x->root+0x7a),
            readw(x->cfg+0x7a),readb(x->rtl+0x37));
}
/* The NIC has not run. Change only the
 * command register I/O and bus master bits. No restore of pre-IOMMU BME. */
static int isolate(struct stage *x)
{
 int i;
 if(readl(x->ctrl+0x400)!=0x8028 || readl(x->cfg)!=0x816810ec ||
    readb(x->rtl+0x37) || readw(x->cfg+0x7a)!=16 || readw(x->root+0x7a)!=16 ||
    readl(x->cfg+0x50)!=0x00807005 || readl(x->cfg+0x3c)!=0x1ff ||
    (readw(x->root+4)!=0x107 && readw(x->root+4)!=0x102) ||
    (readw(x->cfg+4)!=7 && readw(x->cfg+4)!=2))return -EBUSY;
 for(i=0;i<16;i++)
  if(readl(x->atu+0x104+i*0x200)&BIT(31))return -EBUSY;
 writew(PCI_COMMAND_MEMORY,x->cfg+4);
 if(readw(x->cfg+4)!=2)return -EIO;
 usleep_range(2000,3000);
 if(readw(x->cfg+0x7a)!=16 || readb(x->rtl+0x37))return -EIO;
 writew(0x102,x->root+4);
 readw(x->root+4);
 usleep_range(2000,3000);
 pr_info("KL-E0 BME off RP=%x EP=%x idle=%d\n",readw(x->root+4),readw(x->cfg+4),stopped(x));
 return stopped(x)?0:-EBUSY;
}
static int power_up(struct stage *x)
{
 struct arm_smccc_res res;
 u32 v,a,b,c,cr,ack;
 if(!stopped(x) || !kl_gate_state(readl(x->crg+0x18),readl(x->crg+0x1c),readl(x->crg+0x68),0))
  return -EBUSY;
 writel(BIT(10),x->crg+0x10);
 if(readl_poll_timeout(x->crg+0x1c,v,v==0x102d3e,5,2000))return -ETIMEDOUT;
 writel(BIT(3),x->crg+0x64);
 if(readl_poll_timeout(x->crg+0x68,v,v==0xfc02,5,2000) || !stopped(x))return -EBUSY;
 /* Identical to the board's TCU4 sequence, with MAY's dedicated TCU3 ID. */
 arm_smccc_smc(0xc3001e00U,3,0,0,0,0,0,0,&res);
 pr_info("KL-E0 firmware TCU3 rc=%ld\n",(long)res.a0);
 if(res.a0)return -EPERM;
 pr_info("KL-E0 LP initial %x/%x\n",readl(x->lp),readl(x->lp+4));
 if(readl(x->lp) || (readl(x->lp+4)&0x11))return -EBUSY;
 writel(1,x->lp);
 if(readl_poll_timeout(x->lp+4,v,v&1,2,2000))return -ETIMEDOUT;
 writel(3,x->lp);
 if(readl_poll_timeout(x->lp+4,v,(v&0x11)==0x11,2,2000))return -ETIMEDOUT;
 a=readl(x->id);b=readl(x->id+4);c=readl(x->id+0x14);
 cr=readl(x->id+0x20);ack=readl(x->id+0x24);
 pr_info("KL-E0 LP=%x ID=%08x/%08x/%08x CR=%x/%x\n",v,a,b,c,cr,ack);
 if(!kl_ids(a,b,c,cr,ack) || !stopped(x))return -EXDEV;
 pr_info("KL-E0 TBU=%x/%x GBPA=%x SID=%x/%x\n",readl(x->tbu),readl(x->tbu+4),
         readl(x->id+0x44),readl(x->hs+0x604),readl(x->hs+0x608));
 return 0;
}
/* Only used for the isolated ID test with no SMMU driver, no translation
 * enabled and no endpoint DMA. Unknown active state must remain powered. */
static __maybe_unused int power_down(struct stage *x)
{
 u32 v;
 if(!stopped(x) || readl(x->lp)!=3 || (readl(x->lp+4)&0x11)!=0x11 ||
    readl(x->id+0x20) || readl(x->id+0x24) || readl(x->crg+0x68)!=0xfc02 ||
    (readl(x->tbu)&1) || (readl(x->tbu+4)&2))return -EBUSY;
 writel(1,x->lp);
 if(readl_poll_timeout(x->lp+4,v,!(v&0x10),1,2000))return -ETIMEDOUT;
 writel(0,x->lp);
 if(readl_poll_timeout(x->lp+4,v,!(v&0x11),1,2000))return -ETIMEDOUT;
 writel(BIT(3),x->crg+0x60);
 if(readl_poll_timeout(x->crg+0x68,v,v==0xfc0a,1,2000))return -EIO;
 writel(BIT(10),x->crg+0x14);
 if(readl_poll_timeout(x->crg+0x1c,v,v==0x10293e,1,2000))return -EIO;
 pr_info("KL-E0 clock restored, BME remains disabled idle=%d\n",stopped(x));
 return stopped(x)?0:-EIO;
}
