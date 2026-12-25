// SPDX-License-Identifier: GPL-2.0-only
/* KLVV RC1-only PCI resources and interrupt test, no bus mastering. */
#include <linux/arm-smccc.h>
#include <linux/module.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/delay.h>
#include "../board/l420_rc1_resources.h"
#include "apb_cycle.h"
#include "may_apb.h"
static bool inspect;
module_param(inspect,bool,0400);
MODULE_PARM_DESC(inspect,"Read RC1 controller and PHY APB values during guarded APB cycle");
static bool cycle;
module_param(cycle,bool,0400);
struct hw { void __iomem *crg,*noc,*peri,*ctrl,*phy,*xw,*lp,*id,*dbi,*tbu,*hs,*atu,*cfg,*epatu,*itcm; u32 mid; };
static int gate(void *v, unsigned int bits, int up)
{
 struct hw *h=v;
 u32 s;
 if (bits!=RC1_PHY_CLK && bits!=RC1_SYS_CLK) return -EINVAL;
 writel(bits,h->crg+(up?0:4));
 return readl_poll_timeout_atomic(h->crg+0xc,s,!!(s&bits)==up,1,100);
}
static int reset(void *v,unsigned int bits,int asserted)
{
 struct hw *h=v;
 u32 s;
 if (bits!=0x300) return -EINVAL;
 writel(bits,h->crg+(asserted?0x20:0x24));
 return readl_poll_timeout_atomic(h->crg+0x28,s,(s&bits)==(asserted?bits:0),1,100);
}
static int expect(void *v,unsigned int g,unsigned int r)
{
 struct hw *h=v;
 if (readl(h->crg+8)!=g || readl(h->crg+0xc)!=g ||
     readl(h->crg+0x28)!=r || !(readl(h->peri+0x48)&BIT(3)) ||
     (readl(h->peri+0xd4)&0x1f)!=0x16 ||
     !(readl(h->noc)&readl(h->noc+4)&readl(h->noc+8)&BIT(11))) return -EBUSY;
 return 0;
}
static bool lock_only;
module_param(lock_only,bool,0400);
MODULE_PARM_DESC(lock_only,"Arm PLL lock check before the explicit reference test, then restore");
/* SPDX-License-Identifier: GPL-2.0-only */
/* Lock in bypass, test reference clock with POR held, restore. */
#include "may_pll.h"
// SPDX-License-Identifier: GPL-2.0-only
/* KLVV, MAY RC1 only. No isolation write, no user-supplied offsets.
 * Never release controller POR, TCU, TBU, NoC or enable either radio.
 * Phase 1: verify source and selectors. Phase 2 adds CLKREQ routing. */
static unsigned int phase;
module_param(phase, uint, 0400);
MODULE_PARM_DESC(phase,"1=internal reference, 2=also CLKREQ under controller reset");
static int ref_guard(struct hw *h,u32 gates,u32 pll)
{
 if (expect(h,gates,RC1_RST & ~RC1_APB) ||
     readl(h->crg+0x198)!=pll || !(readl(h->crg+0x208)&1))
  return -EBUSY;
 return 0;
}

/* SPDX-License-Identifier: GPL-2.0-only */
/* Derived from Huawei pcie-kport-phy-xw.c (2020), MAY branch.
 * Transport supplied by caller. No mutable or implicit global MMIO base. */
struct xw_reg { unsigned int offset, mask, bits; };
static const struct xw_reg xw_may_init[] = {
 {0x500,~0U,0}, {0x504,~0U,0}, {0xf18,~0U,0x3001},
 {0xf2c,0x300,0}, {0xf40,0xf0000000,0xd0000000},
 {0xf34,0x1f0000,0x100000}, {0xf30,0x700,0x200},
 {0xf44,0x70000,0x50000}, {0xa44,0xff0000,0x800000},
 {0xf14,3,0}, {0x214,0x3fffe,0x2fa04},
 {0x218,0x3fffe,0x3fa04}, {0x21c,0x3fffe,0x3fa04}
};
// SPDX-License-Identifier: GPL-2.0-only
static bool tune;
module_param(tune,bool,0400);
static int xw_ok(struct hw *h)
{
 if (!tune || !h->xw || phase!=2 ||
     ref_guard(h,0x04e67ff3,0x01f05305) ||
     readl(h->crg+0x304)!=0x0fce0400 ||
     readl(h->ctrl+0x54)!=0x20000003 ||
     readl(h->ctrl+0x30)!=0x2002 ||
     readl(h->phy+4)!=0x3001b || readl(h->phy)!=0x400060)
  return -EBUSY;
 return 0;
}
static const u32 boot_phy[]={0x1,0x2,0x8002500,0xe400173f,0x1,0x20170010,0x238bf020,0x5835500,0x400000,0x22,0x0,0x0,0x0};
static const u32 live_phy[]={0x0,0x0,0x3001,0xe400143f,0xd0000001,0x20100010,0x238bf220,0x5855500,0x800000,0x20,0x2fa04,0x3fa04,0x3fa04};
// SPDX-License-Identifier: GPL-2.0-only
static int b_wake(void);
static bool bt_live;
static int after_pci(int rc);
static int ep_line(int i,int hi);
static bool endpoint;
module_param(endpoint,bool,0400);
static int ep_guard(struct hw *h)
{
 return expect(h,0x04e67ff3,0x01fff809) || readl(h->ctrl+0x1c)!=0x400 ||
  readl(h->ctrl+0x30)!=0x2006 || readl(h->crg+0x304)!=0x0fce0400 ||
  readl(h->crg+0x198)!=0x01f05305 || !(readl(h->crg+0x208)&1);
}
// SPDX-License-Identifier: GPL-2.0-only
/* Read identity only after the OEM firmware call succeeds. */
// SPDX-License-Identifier: GPL-2.0-only
/* Only the RC1 TCU4 vendor operation used by both KLVV factory kernels. */
#define MM_SMMU_FID_TCUCTL_UNSEC 0xc3001e00U
#include "prepare.h"
static unsigned int tcuid;
module_param(tcuid,uint,0400);
static unsigned long oem_init(unsigned int fid,unsigned int id)
{
 struct arm_smccc_res r;
 if (fid!=MM_SMMU_FID_TCUCTL_UNSEC || id!=4) return ~0UL;
 arm_smccc_smc(MM_SMMU_FID_TCUCTL_UNSEC,4,0,0,0,0,0,0,&r);
 return r.a0;
}
// SPDX-License-Identifier: GPL-2.0-only
/* Strict SID15 enabled. Root and EP Bus Master stay off. */
static unsigned int train;
module_param(train,uint,0400);
static int blocked(struct hw *h)
{
 return readl(h->id+0x44)!=BIT(20) || readl(h->id+0x20)!=0x1d || readl(h->id+0x24)!=0x1d ||
        readl(h->tbu)!=0x10100f03 || readl(h->tbu+4)!=0xf03 ||
        readl(h->hs+0x604)!=0x1000f00 || readl(h->hs+0x608)!=0x1000f00 ||
        (readl(h->dbi+4)&5) || (readl(h->phy+0x400)&BIT(19)) ||
        (readl(h->xw+0xaa0)&15) || !(readl(h->crg+0x208)&1) ||
        readl(h->crg+0x28)!=0x01ff9809 || (readl(h->noc+8)&BIT(11));
}
// SPDX-License-Identifier: GPL-2.0-only
/* Diagnostic for a single soldered endpoint. No memory/IO windows or BME. */
static unsigned int cfgstage;
module_param(cfgstage,uint,0400);
static int up_now(struct hw *h)
{
 u32 ls;
 if (blocked(h) || (readl(h->ctrl+0x400)&0x8020)!=0x8020 ||
      (readl(h->ctrl+0x410)&63)!=0x11) return 0;
 ls=readl(h->dbi+0x80)>>16;
 return (ls&0x2bff)==0x2012;
}
/* SPDX-License-Identifier: GPL-2.0-only */
/* Only standard PCI headers of the fixed 1105. No configuration writes. */
static int cap_read(struct hw *h,u32 off,u32 *v)
{
 if (off>252 || (off&3) || !up_now(h)) return -EIO;
 *v=readl(h->cfg+off);
 if (*v==~0U || !up_now(h)) return -EIO;
 return 0;
}
static int cap_probe(struct hw *h)
{
 u32 p,v,t,kind,seen[2]={0,0};
 int msi=0,msix=0,pcie=0,pm=0;
 if (cap_read(h,8,&v) || v!=0x02800002 || cap_read(h,0x3c,&v)) return -ENODEV;
 pr_info("KL-CAPS INTpin=%u\n",(v>>8)&255);
 if (cap_read(h,0x34,&p)) return -EIO;
 p&=255;
 while(p) {
  if (p<64 || (p&3) || (seen[p>>7]&BIT((p>>2)&31))) return -EINVAL;
  seen[p>>7]|=BIT((p>>2)&31);
  if (cap_read(h,p,&v)) return -EIO;
  kind=v&255;
  pr_info("KL-CAPS offset=%02x type=%02x flags=%04x\n",p,kind,v>>16);
  if(kind==1) {
   if (pm++ || cap_read(h,p+4,&t) || (t&3)) return -EIO;
  } else if(kind==5) {
   if (msi++ || (v&BIT(16))) return -EBUSY;
  } else if(kind==17) {
   if (msix++ || (v&BIT(31))) return -EBUSY;
  } else if(kind==16) {
   if (pcie++ || (v&0xf00000)) return -EINVAL;
   if (cap_read(h,p+4,&t)) return -EIO;
   pr_info("KL-CAPS DevCap=%08x FLR=%u\n",t,(t>>28)&1);
   if (cap_read(h,p+12,&t)) return -EIO;
   pr_info("KL-CAPS LinkCap=%08x\n",t);
   if (cap_read(h,p+16,&t) || ((t>>16)&0x3ff)!=0x12) return -EIO;
   pr_info("KL-CAPS LinkCtlSta=%08x\n",t);
  }
  p=(v>>8)&255;
 }
 if(!pcie || cap_read(h,4,&v) || (v&7)) return -EIO;
 pr_info("KL-CAPS PM=%d MSI=%d MSI-X=%d PCIe=%d disabled IO/MEM/BME\n",pm,msi,msix,pcie);
 return 0;
}

/* SPDX-License-Identifier: GPL-2.0-only */
/* Standard PCI sizing, decode always disabled. Fixed 64-bit pairs only. */
static int bar_ok(struct hw *h)
{
 return up_now(h) && readl(h->cfg)==0x110519e5 && !(readl(h->cfg+4)&7);
}
static int measure_bar(struct hw *h,u32 off)
{
 u32 val[2]={},orig[2]={4,0},size;
 int i,j,loss=0;
 if((off!=16 && off!=24) || !bar_ok(h) || readl(h->cfg+off)!=4 ||
    readl(h->cfg+off+4)) return -ENODEV;
 for(i=0;i<2;i++) {
  void __iomem *r=h->cfg+off+4*i;
  if(!bar_ok(h)) return -EIO;
  writel(~0U,r);
  val[i]=readl(r);
  for(j=0;j<2;j++) {
   if(!bar_ok(h)) {loss=1; continue;}
   writel(orig[i],r);
   if(readl(r)==orig[i]) break;
  }
  if(loss || j==2 || !bar_ok(h) || readl(h->cfg+off)!=4 || readl(h->cfg+off+4)) return -EIO;
 }
 size=0U-(val[0]&~15U);
 pr_info("KL-BAR index=%u mask=%08x:%08x bytes=%u restored=1\n",(off-16)/4,val[1],val[0],size);
 if((val[0]&15)!=4 || val[1]!=~0U || !size || (size&(size-1)) ||
    size>0x3700000 || size<4096) return -EIO;
 return 0;
}

/* SPDX-License-Identifier: GPL-2.0-only */
/* 0xec800000-0xecffffff BAR0, 0xed000000-0xed003fff BAR2.
 * Fixed host + endpoint. Deactivate decode before reverting BARs.
 * No root or endpoint BME, no TBU connection, no inbound host mappings. */
static unsigned int window;
module_param(window,uint,0400);
struct regval { void __iomem *reg; u32 old,new; bool cmd; };
static u32 win_read(struct regval *p)
{
 return p->cmd ? readw(p->reg) : readl(p->reg);
}
static int win_write(struct regval *p,u32 v)
{
 if(p->cmd) writew(v,p->reg); else writel(v,p->reg);
 return win_read(p)==v?0:-EIO;
}
static int win_up(struct hw *h)
{
 return up_now(h) && readl(h->cfg)==0x110519e5 && !(readw(h->cfg+4)&~2U) &&
        !(readw(h->dbi+4)&~2U) && readl(h->id+0x44)==BIT(20);
}
/* SPDX-License-Identifier: GPL-2.0-only */
/* HI1105 r2, read only boot version, never write to firmware memory.
 * EP inbound iATU maps host PIO to EP ITCM. EP outbound stays disabled. */
static unsigned int rom;
module_param(rom,uint,0400);
static int rom_ready(struct hw *h)
{
 return win_up(h) && readw(h->cfg+4)==2 && readw(h->dbi+4)==2 &&
        readl(h->cfg+16)==0xec800004 && readl(h->cfg+24)==0xed000004 &&
        readl(h->atu+0x204)==BIT(31) && readl(h->dbi+32)==0xed00ec80;
}
static int stage_ready(void *p)
{
 struct hw *h=p;
 return rom_ready(h) && readl(h->epatu+0x104)==BIT(31) &&
        readl(h->epatu+0x108)==0xec800000 && readl(h->epatu+0x110)==0xec8bffff &&
        !readl(h->epatu+0x114) && !readl(h->epatu+0x118);
}
static int kl_copy_fw(struct hw *h);
static int boot_version(struct hw *h)
{
 void __iomem *a=h->epatu+0x100;
 u32 old[7],version[3]={};
 int i,k,j,n=0,rc=-EIO;
 const u32 reg[]={8,16,4},v[]={0xec800000,0xec8bffff,BIT(31)};
 if(!rom_ready(h) || !h->epatu || !h->itcm || rom<1 || rom>2) return -EINVAL;
 for(i=0;i<7;i++){
  if(!rom_ready(h)) return -ENOLINK;
  old[i]=readl(a+i*4);
 }
 pr_info("KL-ROM IB0=%08x:%08x:%08x:%08x:%08x:%08x:%08x\n",
         old[0],old[1],old[2],old[3],old[4],old[5],old[6]);
 if(old[0] || old[1] || old[2] || old[3] || old[5] || old[6] ||
    (old[4]!=0xfff && old[4]!=0xffff && old[4])) return -EBUSY;
 if(rom==1) return 0;
 for(i=0;i<ARRAY_SIZE(reg);i++){
  if(!rom_ready(h)) goto done;
  n++;
  writel(v[i],a+reg[i]);
  if(readl(a+reg[i])!=v[i]) goto done;
 }
 for(k=0;k<2;k++){
  for(i=0;i<3;i++){
   u32 value;
   if(!rom_ready(h) || readl(a+4)!=BIT(31)) goto done;
   value=readl(h->itcm+0x180+4*i);
   if(k && value!=version[i]) goto done;
   version[i]=value;
  }
 }
 if(version[0]==0x31316948 && version[1]==0x31563530 &&
    (version[2]&0xffff)==0x3030) {
  pr_info("KL-ROM boot=Hi1105V100 twice via BAR0 PIO, no BME\n");
  rc=kl_copy_fw(h);
 } else pr_info("KL-ROM unexpected version, firmware prohibited\n");
done:
 while(n) {
  --n;
  for(j=0;j<2;j++) {
   if(!rom_ready(h)) {rc=-ENOLINK;continue;}
   writel(old[reg[n]/4],a+reg[n]);
   if(readl(a+reg[n])==old[reg[n]/4]) break;
   rc=-EIO;
  }
  if(j==2) rc=-EIO;
 }
 pr_info("KL-ROM restore rc=%d\n",rc);
 return rc;
}

static int __maybe_unused win_probe(struct hw *h)
{
 void __iomem *a=h->atu+0x200;
 struct regval tab[]={

  {a+8,0,0xec800000,0},{a+16,0xffff,0xed0fffff,0},{a+20,0,0xec800000,0},
  {a+4,0,BIT(31),0},{h->dbi+4,0,2,1},{h->cfg+4,0,2,1}};
 int rc=-EIO,n=0,i,j;
 if(!win_up(h) || readl(h->cfg+20) || readl(h->cfg+28) ||
    readl(a) || readl(a+12) || readl(a+24)) return -EBUSY;
 pr_info("KL-WIN bridge=%08x index1=%08x:%08x:%08x:%08x\n",readl(h->dbi+0x20),readl(a+4),readl(a+8),readl(a+16),readl(a+20));
 for(i=0;i<ARRAY_SIZE(tab);i++)
  if(win_read(&tab[i])!=tab[i].old) return -EBUSY;
 for(i=0;i<ARRAY_SIZE(tab);i++) {
  if(!win_up(h)) goto out;
  n++;
  if(win_write(&tab[i],tab[i].new)) goto out;
 }
 if(!win_up(h)) goto out;
 for(i=0;i<ARRAY_SIZE(tab);i++)
  if(!win_up(h) || win_read(&tab[i])!=tab[i].new) goto out;
 pr_info("KL-WIN BAR0=%08x BAR2=%08x bridge=%08x root=%x ep=%x BME=0\n",
          readl(h->cfg+16),readl(h->cfg+24),readl(h->dbi+32),readw(h->dbi+4),readw(h->cfg+4));
 rc=boot_version(h);
out:
 while(n) {
  struct regval *p=&tab[--n];
  for(j=0;j<2;j++) {
   if(!win_up(h)) {rc=-ENOLINK;continue;}
   if(!win_write(p,p->old)) break;
   rc=-EIO;
  }
  if(j==2) rc=-EIO;
 }
 pr_info("KL-WIN restored rc=%d\n",rc);
 return rc;
}

#include "pci.h"
static int cfg_probe(struct hw *h)
{
 const u32 order[]={8,12,16,20,24,0,4};
 const u32 target[]={0xec400000,0,0xec400fff,0x01000000,0,4,BIT(31)};
 u32 old[7],buses,v,id=0,command=~0U;
 int i,n=0,rc=-EIO;
 if (!h->atu || !h->cfg || cfgstage<1 || cfgstage>3) return -EINVAL;
 for (i=0;i<150;i++) {
  usleep_range(1000,1200);
  if (!up_now(h)) return -ENOLINK;
 }
 for (i=0;i<16;i++)
  if ((readl(h->atu+i*0x200+4)|readl(h->atu+i*0x200+0x104))&BIT(31))
   return -EBUSY;
 buses=readl(h->dbi+0x18);
 for(i=0;i<7;i++) old[i]=readl(h->atu+order[i]);
 pr_info("KL-CFG L0=150 buses=%08x atu=%08x:%08x:%08x:%08x:%08x:%08x:%08x\n",
  buses,old[0],old[1],old[2],old[3],old[4],old[5],old[6]);
 if (cfgstage==1) return 0;
 if (buses || old[6] || old[0] || old[1] || old[3] || old[4] || old[5] ||
     (old[2]!=0xffff) || !up_now(h)) return -EBUSY;
 writel(0x10100,h->dbi+0x18);
 if (readl(h->dbi+0x18)!=0x10100) goto undo;
 for (i=0;i<7;i++){
  if (!up_now(h)) goto undo;
  ++n;
  writel(target[i],h->atu+order[i]);
  if (readl_poll_timeout_atomic(h->atu+order[i],v,v==(i==2 ? 0xec40ffff : target[i]),1,100)) goto undo;
 }
 if (!up_now(h)) goto undo;
 if (cfgstage==3) {
  id=readl(h->cfg);
  if (id!=0x110519e5 || !up_now(h)) goto undo;
  command=readl(h->cfg+4);
  if ((command&7) || !up_now(h)) goto undo;
  pr_info("KL-CFG class=%08x header=%08x cap=%02x BAR0=%08x BAR1=%08x BAR2=%08x\n",
    readl(h->cfg+8),readl(h->cfg+12),readl(h->cfg+0x34)&255,
    readl(h->cfg+16),readl(h->cfg+20),readl(h->cfg+24));
  if (cap_probe(h) || measure_bar(h,16) || measure_bar(h,24)) goto undo;
  if(readl(h->dbi+0x20) || readl(h->cfg+16)!=4 || readl(h->cfg+20) ||
     readl(h->cfg+24)!=4 || readl(h->cfg+28)) goto undo;
  writel(0xec800004,h->cfg+16);
  writel(0xed000004,h->cfg+24);
  writel(0xed00ec80,h->dbi+0x20);
  rc=-EIO;
  if(up_now(h) && readl(h->cfg+16)==0xec800004 && readl(h->cfg+24)==0xed000004 &&
     readl(h->dbi+0x20)==0xed00ec80) rc=kl_scan(h);
  if(!up_now(h)) {rc=-ENOLINK;goto undo;}
  writel(0,h->dbi+0x20);
  writel(4,h->cfg+24);
  writel(4,h->cfg+16);
  if(readl(h->dbi+0x20) || readl(h->cfg+16)!=4 || readl(h->cfg+24)!=4)rc=-EIO;
  if(rc) goto undo;
  rc=-EIO;
  for(i=0;i<100;i++){
   msleep(50);
   if (!up_now(h) || readl(h->cfg)!=id || !up_now(h) ||
       (readl(h->cfg+4)&7) || !up_now(h)) goto undo;
  }
  pr_info("KL-CFG 100 checks 50ms each, endpoint 19e5:1105, L0 Gen2 x1 BME off\n");
 }
 rc=0;
undo:
 while(n) {
  --n;
  writel(old[n],h->atu+order[n]);
  if (readl_poll_timeout_atomic(h->atu+order[n],v,v==old[n],1,100)) rc=-EIO;
 }
 writel(buses,h->dbi+0x18);
 if (readl(h->dbi+0x18)!=buses || !up_now(h)) rc=-EIO;
 pr_info("KL-CFG stage=%u id=%08x cmd=%08x restored=%08x rc=%d\n",
  cfgstage,id,command,readl(h->atu+4),rc);
 return rc;
}

static int train_once(struct hw *h)
{
 u32 v=0,s=0,state=0,ls=0,in=0,prev=~0U,log[12]={},count=0,was,off;
 int i,good=0,rc=-EIO;
 if(train!=2 || blocked(h) || readl(h->ctrl+0x1c)!=0x400 ||
    (readl(h->ctrl+0x400)&0x8020) || readl(h->dbi)!=0x36a019e5 ||
    readl(h->dbi+0x70)!=0x00420010 || (readl(h->dbi+4)&7)) return -EBUSY;
 was=readw(h->dbi+0xa0);
 if (was!=0x43 || readw(h->dbi+0x80)) return -EBUSY;
 v=readl(h->id+0x44);
 if(blocked(h)) goto done;
 writew(0x42,h->dbi+0xa0);
 if (readw(h->dbi+0xa0)!=0x42 || blocked(h)) goto speed;
 writel(0xc00,h->ctrl+0x1c);
 if (readl(h->ctrl+0x1c)!=0xc00) goto stop;
 rc=-ETIMEDOUT;
 for(i=0;i<200;i++) {
  if (blocked(h)) {rc=-EIO;break;}
  s=readl(h->ctrl+0x400);
  state=readl(h->ctrl+0x410)&63;
  ls=readl(h->dbi+0x80)>>16;
  in=readl(h->xw+0xaa0);
  if (state!=prev && count<ARRAY_SIZE(log)) log[count++]=(i<<8)|state;
  prev=state;
  if (s==~0U || (in&15) || ls==0xffff) {rc=-EIO;break;}
  if ((s&0x8020)==0x8020 && state==0x11 && (ls&BIT(13)) && ((ls>>4)&63)==1 &&
      ((ls&15)==1 || (ls&15)==2) && !(ls&BIT(11))) good++;
  else good=0;
  if (good>=10) {rc=cfg_probe(h);break;}
  usleep_range(1000,1200);
 }
stop:
 /* The LTSSM enable gate alone can freeze an active link. Request a
  * protocol link disable while training is still clocked. */
 writew(BIT(4),h->dbi+0x80);
 if (readl_poll_timeout_atomic(h->dbi+0x80,off,!(off&BIT(29)),10,10000)) rc=-EIO;
 pr_info("KL-LINK disable ctlsta=%08x apb=%08x ltssm=%02x\n",off,readl(h->ctrl+0x400),readl(h->ctrl+0x410)&63);
 writel(0x400,h->ctrl+0x1c);
 if (readl(h->ctrl+0x1c)!=0x400) {writel(0x400,h->ctrl+0x1c);rc=-EIO;}
 if (readl_poll_timeout_atomic(h->ctrl+0x400,off,!(off&0x8020),10,10000)) rc=-EIO;
 pr_info("KL-LINK stop control=%08x state=%08x ltssm=%02x rc=%d\n",readl(h->ctrl+0x1c),off,readl(h->ctrl+0x410)&63,rc);
 for(i=0;i<count;i++) pr_info("KL-LINK sample=%u LTSSM=%02x\n",log[i]>>8,log[i]&63);
 writew(0,h->dbi+0x80);
 if (readw(h->dbi+0x80) || (readl(h->dbi+0x80)&BIT(29)) ||
     (readl(h->ctrl+0x400)&0x8020)) rc=-EIO;
speed:
 writew(was,h->dbi+0xa0);
 pr_info("KL-LINK speed=%04x gbpa=%x TBU=%x:%x cmd=%x pipe=%x irq=%x rst=%x idle=%x\n",
  (unsigned int)readw(h->dbi+0xa0),readl(h->id+0x44),readl(h->tbu),readl(h->tbu+4),readl(h->dbi+4),readl(h->phy+0x400),readl(h->xw+0xaa0),readl(h->crg+0x28),readl(h->noc+8));
 if (readw(h->dbi+0xa0)!=was || blocked(h)) rc=-EIO;
done:
 /* Keep ABORT until hardware reset. Never switch to a bypass mode. */
 pr_info("KL-LINK mode=%u block=%08x state=%08x ltssm=%02x lnksta=%04x stable=%d intr=%08x rc=%d\n",
   train,v,s,state,ls,good,in,rc);
 return rc;
}
// SPDX-License-Identifier: GPL-2.0-only
/* Confirm DBI prior to registering the domain. */
static unsigned int config_check;
module_param(config_check,uint,0400);
#include "cycle.h"
static int dbi_stage(struct hw *h)
{
 u32 t,ta,aw,ar,gb,id,cmd,header,cap,flags=0,ls=0;
 int i;
 if (readl(h->ctrl+0x78)!=1 || readl(h->ctrl+0x1c)!=0x400 ||
     readl(h->crg+0x28)!=0x01ff9809 || (readl(h->noc+8)&BIT(11))) return -EBUSY;
 t=readl(h->tbu);
 ta=readl(h->tbu+4);
 aw=readl(h->hs+0x604);
 ar=readl(h->hs+0x608);
 gb=readl(h->id+0x44);
 pr_info("KL-DBI TBU=%08x:%08x sid=%08x:%08x gbpa=%08x\n",t,ta,aw,ar,gb);
 if ((t&1) || (ta&2) || (gb&BIT(31))) return -EBUSY;
 id=readl(h->dbi);
 cmd=readl(h->dbi+4);
 header=readl(h->dbi+12);
 cap=readl(h->dbi+0x34)&255;
 pr_info("KL-DBI root=%08x command=%08x header=%08x caps=%02x\n",id,cmd,header,cap);
 if (!id || id==~0U || (cmd&7) || ((header>>16)&127)!=1) return -EINVAL;
 for (i=0;i<32;i++) {
  if (cap<0x40 || cap>0xfc || cap%4) return -EINVAL;
  flags=readl(h->dbi+cap);
  if ((flags&255)==0x10) break;
  cap=(flags>>8)&255;
 }
 if (i==32 || cap>0xcc || ((flags>>20)&15)!=4) return -EINVAL;
 ls=readl(h->dbi+cap+0x10);
 pr_info("KL-DBI PCIe=%02x flags=%08x LnkCap=%08x LnkCtlSta=%08x LnkCtl2=%08x\n",
  cap,flags,readl(h->dbi+cap+12),ls,readl(h->dbi+cap+0x30));
 return run_cycle(h);
}

static int identify_tcu(struct hw *h)
{
 struct kl_tcu_preflight cond={
  .exclusive=true,.rc=1,.tcu=4,.stream=15,
  .isolated_dma=readl(h->ctrl+0x1c)==0x400 && !(readl(h->ctrl+0x400)&0x8020),
  .phy_ready=!(readl(h->xw+0xaa0)&15),
  .pipe_stable=!(readl(h->phy+0x400)&BIT(19)),
  .noc_active=!((readl(h->noc)|readl(h->noc+4)|readl(h->noc+8))&BIT(11))
 };
 u32 req,ack,v,low=0,high=0,id0=0,id1=0,id5=0,cr=~0U,ca=~0U;
 int ret;
 if (readl(h->crg+0x28)!=0x01ff9809 || readl(h->crg+0xc)!=0x04e67ff3 ||
     !(readl(h->crg+0x208)&1) || !h->lp || !h->id) return -EBUSY;
 ret=kl_tcu_grant(&cond,oem_init);
 if (ret) {pr_info("KL-TCU OEM request denied rc=%d\n",ret);return ret;}
 req=readl(h->lp);
 ack=readl(h->lp+4);
 pr_info("KL-TCU OEM accepted initial req=%08x ack=%08x\n",req,ack);
 if (req || (ack&0x11)) return -EBUSY;
 if (tcuid==1) return 0;
 ret=-EIO;
 writel(1,h->lp);
 if (readl_poll_timeout_atomic(h->lp+4,low,low&1,1,1000)) goto clkoff;
 writel(3,h->lp);
 if (readl_poll_timeout_atomic(h->lp+4,high,(high&0x11)==0x11,1,1000)) goto off;
 id0=readl(h->id);
 id1=readl(h->id+4);
 id5=readl(h->id+0x14);
 cr=readl(h->id+0x20);
 ca=readl(h->id+0x24);
 if (id0==0x080e7e0f && id1==0x0e730518 && id5==0x00100072 && !cr && !ca) ret=dbi_stage(h);
off:
 writel(1,h->lp);
 if (readl_poll_timeout_atomic(h->lp+4,v,!(v&0x10),1,1000)) ret=-EIO;
clkoff:
 writel(0,h->lp);
 if (readl_poll_timeout_atomic(h->lp+4,v,!(v&0x11),1,1000) || readl(h->lp)) ret=-EIO;
 pr_info("KL-TCU clk=%x on=%x id=%08x:%08x:%08x cr=%x:%x off=%x rc=%d\n",
  low,high,id0,id1,id5,cr,ca,v,ret);
 return ret;
}

static unsigned int fabric;
module_param(fabric,uint,0400);
static int idle_req(struct hw *h,bool idle)
{
 const u32 bit=BIT(11), want=idle ? bit:0;
 int i;
 writel(BIT(27)|want,h->noc);
 for(i=0;i<1000;i++) {
  if ((readl(h->noc)&bit)==want && (readl(h->noc+4)&bit)==want &&
      (readl(h->noc+8)&bit)==want) return 0;
  udelay(1);
 }
 return -ETIMEDOUT;
}
static int bus_test(struct hw *h)
{
 const u32 rst=0x01ff9809, bits=BIT(13)|BIT(14);
 int i,ret=-EIO;
 u32 v,term,split,mid=0,pipe=~0U,irq=~0U,ack=~0U,idle=~0U;
 if (fabric<1 || fabric>2 || ep_guard(h)) return -EBUSY;
 term=readl(h->phy+0x9c);
 split=readl(h->ctrl+0x78);
 if ((term&~BIT(10)) || (split&~1U)) return -EBUSY;
 writel(bits,h->crg+0x20);
 if (ep_guard(h)) return -EIO;
 writel(bits,h->crg+0x24);
 if (readl_poll_timeout_atomic(h->crg+0x28,mid,mid==rst,1,100)) goto reset;
 for(i=0;i<5;i++) {
  usleep_range(1000,1200);
  if (expect(h,0x04e67ff3,rst) || !(readl(h->crg+0x208)&1) ||
      readl(h->ctrl+0x1c)!=0x400) goto reset;
  pipe=readl(h->phy+0x400);
  irq=readl(h->xw+0xaa0);
  if ((pipe&BIT(19)) || (irq&15)) goto reset;
 }
 if (fabric==1) {ret=0;goto reset;}
 if (!term) writel(BIT(10),h->phy+0x9c);
 if (readl(h->phy+0x9c)!=BIT(10)) goto restore;
 if (idle_req(h,false)) goto sleep;
 ack=readl(h->noc+4);
 idle=readl(h->noc+8);
 if ((ack|idle)&BIT(11) || readl(h->ctrl+0x1c)!=0x400 ||
     readl(h->crg+0x28)!=rst || readl(h->crg+0xc)!=0x04e67ff3) goto sleep;
 if (!split) writel(1,h->ctrl+0x78);
 if (readl(h->ctrl+0x78)==1 && !(readl(h->phy+0x400)&BIT(19)) &&
     !(readl(h->xw+0xaa0)&15)) ret=identify_tcu(h);
 if (!split) writel(0,h->ctrl+0x78);
 if (readl(h->ctrl+0x78)!=split) ret=-EIO;
sleep:
 if (idle_req(h,true)) {idle_req(h,true);ret=-EIO;}
restore:
 if (!term) writel(0,h->phy+0x9c);
 if (readl(h->phy+0x9c)!=term || expect(h,0x04e67ff3,rst)) ret=-EIO;
reset:
 writel(bits,h->crg+0x20);
 if (readl_poll_timeout_atomic(h->crg+0x28,v,v==0x01fff809,1,100)) {
  writel(bits,h->crg+0x20);
  ret=-EIO;
 }
 if (ep_guard(h)) ret=-EIO;
 pr_info("KL-FAB phase=%u mid=%08x pipe=%08x irq=%08x term=%x split=%x ack=%08x idle=%08x rc=%d\n",
  fabric,mid,pipe,irq,term,split,ack,idle,ret);
 return ret;
}
static int probe_endpoint(struct hw *h)
{
 u32 a=~0U,b=~0U,c=~0U,intr=~0U;
 int i,stable=0,ret=-EIO;
 if (!endpoint || ep_guard(h)) return -EBUSY;
 /* pins[] already requested by rails(). Bring up BFGX only with WLAN and training disabled initially. */
 if (ep_line(3,0) || ep_line(2,0)) return -EIO;
 msleep(10);
 if (ep_guard(h)) return -EIO;
 a=readl(h->phy+0x400);
 if (ep_line(2,1)) goto cleanup;
 msleep(20);
 if (ep_guard(h)) goto cleanup;
 b=readl(h->phy+0x400);
 if (b_wake()!=0 || ep_line(1,1)) goto cleanup;
 msleep(20);
 if(ep_guard(h) || b_wake()<0) goto cleanup;
 pr_info("KL-BFGX enable verified, wake=%d\n",b_wake());
 if (ep_line(3,1)) goto cleanup;

 for (i=0;i<100;i++) {
  if (ep_guard(h)) goto cleanup;
  c=readl(h->phy+0x400);
  if (c==~0U || (readl(h->ctrl+0x400)&0x8020)==0x8020) goto cleanup;
  stable=c&BIT(19) ? 0:stable+1;
  if (stable>=5) break;
  usleep_range(1000,1200);
 }
 intr=readl(h->xw+0xaa0);
 if (stable==5 && !(intr&15) && !ep_guard(h)) ret=bus_test(h);
cleanup:
 if(!bt_live){
 if (ep_line(1,0)) {ep_line(1,0);ret=-EIO;}
 msleep(10);
 if(b_wake()!=0) ret=-EIO;
 pr_info("KL-BFGX low wake=%d rc=%d\n",b_wake(),ret);
 }
 if (ep_line(2,0)) {ep_line(2,0);ret=-EIO;}
 msleep(5);
 if (ep_line(3,0)) {ep_line(3,0);ret=-EIO;}
 msleep(5);
 if (ep_guard(h)) ret=-EIO;
 pr_info("KL-EP before=%08x enabled=%08x awake=%08x stable=%d intr=%08x rc=%d\n",
  a,b,c,stable,intr,ret);
 return ret;
}

static bool por;
module_param(por,bool,0400);
/* Only RC1 POR and internal PERST. Pulse WLAN_EN, no LTSSM, DBI, TCU/TBU or NoC. */
static int pulse_por(struct hw *h)
{
 const u32 rst=RC1_RST & ~RC1_APB;
 u32 v=0,phy=~0U,ctrl=~0U,intr=~0U,mid=~0U;
 int rc=-EIO;
 if (!por || xw_ok(h) || readl(h->ctrl+0x1c)!=0x400) return -EBUSY;
 writel(0x2006,h->ctrl+0x30);
 if (readl(h->ctrl+0x30)!=0x2006) goto perst;
 udelay(10);
 if (ref_guard(h,0x04e67ff3,0x01f05305)) goto perst;
 writel(BIT(7),h->crg+0x24);
 if (readl_poll_timeout_atomic(h->crg+0x28,mid,mid==(rst&~BIT(7)),1,100))
  goto down;
 udelay(100);
 if (expect(h,0x04e67ff3,rst&~BIT(7)) ||
     readl(h->ctrl+0x1c)!=0x400 || !(readl(h->crg+0x208)&1)) goto down;
 phy=readl(h->phy+0x400);
 ctrl=readl(h->ctrl+0x400);
 intr=readl(h->xw+0xaa0);
 if ((ctrl&0x8020)==0x8020 || phy==~0U || intr==~0U) goto down;
 rc=probe_endpoint(h);
down:
 writel(BIT(7),h->crg+0x20);
 if (readl_poll_timeout_atomic(h->crg+0x28,v,v==rst,1,100)){
  writel(BIT(7),h->crg+0x20);
  readl(h->crg+0x28);
  rc=-EIO;
 }
perst:
 writel(readl(h->ctrl+0x30)&~BIT(2),h->ctrl+0x30);
 if (xw_ok(h) || readl(h->ctrl+0x1c)!=0x400) rc=-EIO;
 pr_info("KL-POR mid=%08x phy=%08x ctrl=%08x intr=%08x rc=%d\n",mid,phy,ctrl,intr,rc);
 return rc;
}
static int xw_stage(struct hw *h)
{
 int i, n=0, restored=0, ret=-EIO;
 if (xw_ok(h) || readl(h->ctrl+0x1c)!=0x400) return -EBUSY;
 for (i=0;i<13;i++) {
  const struct xw_reg *a=&xw_may_init[i];
  if (a->offset>=4096 || a->offset%4 ||
      ((boot_phy[i]&~a->mask)|a->bits)!=live_phy[i] ||
      readl(h->xw+a->offset)!=boot_phy[i]) return -EBUSY;
 }
 for (i=0;i<13;i++) {
  void __iomem *reg=h->xw+xw_may_init[i].offset;
  if (xw_ok(h) || readl(reg)!=boot_phy[i]) goto undo_phy;
  n++;
  writel(live_phy[i],reg);
  if (readl(reg)!=live_phy[i]) goto undo_phy;
 }
 udelay(10);
 if (xw_ok(h)) goto undo_phy;
 for (i=0;i<13;i++)
  if (readl(h->xw+xw_may_init[i].offset)!=live_phy[i]) goto undo_phy;
 ret=pulse_por(h);
undo_phy:
 for (i=n-1;i>=0;i--) {
  const struct xw_reg *a=&xw_may_init[i];
  void __iomem *reg=h->xw+a->offset;
  u32 v=readl(reg);
  if (v!=boot_phy[i]) writel((v&~a->mask)|(boot_phy[i]&a->mask),reg);
  if (readl(reg)==boot_phy[i]) restored++;
  else ret=-EIO;
 }
 if (xw_ok(h)) ret=-EIO;
 pr_info("KL-XW tuned=%d restore=%d rc=%d\n",n,restored,ret);
 return ret;
}

static int stage_gates(struct hw *h)
{
 const u32 order[]={BIT(10)|BIT(11),BIT(14),BIT(21),BIT(22),BIT(9)};
 const u32 start=RC1_GATES|0x3000, bp=0x01f05307, out=0x01f05305;
 const u32 routing[]={0x0fce0c03,0x0fce0c01,0x0fce0c00,0x0fce0400};
 u32 expected=start, v=0, full=0, cio, route, samples=0;
 int n=0, k=0, rc=-EIO;
 bool pad=false;
 if (phase<1 || phase>2 || ref_guard(h,start,bp) ||
     readl(h->crg+0x304)!=routing[0] || readl(h->phy+4)!=0x3011b ||
     readl(h->phy)!=0x400060) return -EBUSY;
 cio=readl(h->ctrl+0x54);
 /* Do not change CIO source until the cold value has been captured. */
 if (phase==2 && (cio & (3U<<17))) return -EBUSY;
 writel(out,h->crg+0x198);
 if (ref_guard(h,start,out)) goto undo;
 pad=true;
 writel(0x3001b,h->phy+4);
 if (readl(h->phy+4)!=0x3001b || readl(h->phy)!=0x400060) goto undo;
 while (n<ARRAY_SIZE(order)) {
  u32 bits=order[n++];
  writel(bits,h->crg);
  expected|=bits;
  if (readl_poll_timeout_atomic(h->crg+0xc,v,v==expected,1,100) ||
      ref_guard(h,expected,out)) goto undo;
  if (n==1 && phase==2) {
   /* Software PHYREF/IO gates 15,16 already clear in the exact snapshot. */
   while (k<3) {
    if (readl(h->crg+0x304)!=routing[k] || readl(h->ctrl+0x54)!=cio)
     goto undo;
    ++k;
    writel(routing[k],h->crg+0x304);
    if (readl(h->crg+0x304)!=routing[k] || ref_guard(h,expected,out)) goto undo;
   }
  }
 }
 full=readl(h->crg+0xc);
 if (full!=0x04e67ff3) goto undo;
 for (samples=0;samples<20;samples++) {
  udelay(1);
  if (ref_guard(h,full,out) || readl(h->phy+4)!=0x3001b ||
      readl(h->phy)!=0x400060 || readl(h->crg+0x304)!=routing[k] ||
      readl(h->ctrl+0x54)!=cio) goto undo;
 }
 rc=xw_stage(h);
undo:
 route=readl(h->crg+0x304);
 while (n) {
  u32 bits=order[--n];
  if (!n) {
   while (k) {
    u32 delta=routing[k]^routing[k-1];
    --k;
    v=readl(h->crg+0x304);
    writel((v&~delta)|(routing[k]&delta),h->crg+0x304);
    if (readl(h->crg+0x304)!=routing[k]) rc=-EIO;
   }
  }
  writel(bits,h->crg+4);
  expected&=~bits;
  if (readl_poll_timeout_atomic(h->crg+0xc,v,v==expected,1,100)) rc=-EIO;
 }
 if (pad) {
  v=readl(h->phy+4);
  writel(v|BIT(8),h->phy+4);
  if (readl(h->phy+4)!=0x3011b) rc=-EIO;
 }
 v=readl(h->crg+0x198);
 writel(v|BIT(1),h->crg+0x198);
 if (ref_guard(h,start,bp) || readl(h->crg+0x304)!=routing[0] ||
     readl(h->phy)!=0x400060 || readl(h->ctrl+0x54)!=cio) rc=-EIO;
 pr_info("KL-REF phase=%u gate=%08x route=%08x cio=%08x samples=%u rc=%d\n",
         phase,full,route,cio,samples,rc);
 return rc;
}

static int lock_test(struct hw *h)
{
 static const u32 cold[]={0x02504e06,0x0e200000,0x20000004,0xb40000,
                           0x20101fa8,0x2404ff20,0x4013f,0x46};
 void __iomem *b=h->crg;
 u32 v,locked=0,observed=0,initial=readl(b+0x208);
 int i,rc=-EIO;
 if (initial!=0x4c || readl(b+0x304)!=0x0fce0c03 ||
     expect(h,RC1_GATES|0x3000,RC1_RST&~0x300U)) return -EBUSY;
 for (i=0;i<8;i++) if (readl(b+kl_pll_off[i])!=cold[i]) return -EBUSY;
 if (!lock_only) return 0;
 writel(cold[1]&~BIT(27),b+0x19c);
 if (readl(b+0x19c)!=(cold[1]&~BIT(27))) goto restore;
 /* Five of the six analogue tuning words already match. */
 writel(kl_pll_setup[2],b+0x224);
 writel(kl_pll_setup[0],b+0x198);
 writel(kl_pll_setup[1],b+0x19c);
 for (i=0;i<8;i++) if (readl(b+kl_pll_off[i])!=kl_pll_setup[i]) goto restore;
 udelay(5);
 writel(kl_pll_setup[0]|1,b+0x198);
 if (readl(b+0x198)!=(kl_pll_setup[0]|1)) goto restore;
 udelay(20);
 for (i=0;i<60 && locked<20;i++) {
  observed=readl(b+0x208);
  locked=(observed&1) ? locked+1:0;
  udelay(1);
 }
 rc=locked==20 ? stage_gates(h) : -ETIMEDOUT;
restore:
 v=readl(b+0x198);
 if (v&1) {
  writel(v|2,b+0x198);
  writel((v|2)&~1U,b+0x198);
 }
 if ((readl(b+0x198)&1) ||
     readl_poll_timeout_atomic(b+0x208,v,!(v&1),1,200)) return -EBUSY;
 for (i=2;i>=0;i--) writel(cold[i],b+kl_pll_off[i]);
 for (i=0;i<8;i++) if (readl(b+kl_pll_off[i])!=cold[i]) return -EIO;
 pr_info("KLVV lock probe: state=%08x stable=%u 8 words restored, rc=%d\n",observed,locked,rc);
 return rc;
}

/* SPDX-License-Identifier: GPL-2.0-only */
/* Only the cold, isolated RC1 configuration. Never release the datapath. */
static int early_config(struct hw *h)
{
 static const u32 cold[]={0x639e,0x10119,0x20003,0,0x40200000,0x2005,0x10119};
 u32 save[ARRAY_SIZE(cold)],seen[ARRAY_SIZE(cold)];
 int i,j,n=0,ret=0;
 for(i=0;i<ARRAY_SIZE(cold);i++){
  const struct kl_apb_op *op=&kl_may_apb[i];
  if(op->phase!=EARLY_APB || readl((op->phy?h->phy:h->ctrl)+op->off)!=cold[i])
   return -EBUSY;
 }
 for(i=0;i<ARRAY_SIZE(cold);i++){
  const struct kl_apb_op *op=&kl_may_apb[i];
  void __iomem *reg=(op->phy?h->phy:h->ctrl)+op->off;
  u32 prev=cold[i];
  for(j=0;j<i;j++)
   if(op->phy==kl_may_apb[j].phy && op->off==kl_may_apb[j].off) prev=seen[j];
  save[i]=readl(reg);
  if(save[i]!=prev){ret=-EBUSY; break;}
  seen[i]=kl_apb_value(op,prev);
  if(seen[i]!=prev) writel(seen[i],reg);
  n++;
  if(readl(reg)!=seen[i]){ret=-EIO;break;}
 }
 if (!ret) ret=lock_test(h);
 if (!ret) ret=expect(h,RC1_GATES|0x3000,RC1_RST&~0x300U);
 while(n){
  const struct kl_apb_op *op=&kl_may_apb[--n];
  void __iomem *reg=(op->phy?h->phy:h->ctrl)+op->off;
  u32 v=readl(reg);
  if(v!=save[n]) writel((v&~op->mask)|(save[n]&op->mask),reg);
  if(readl(reg)!=save[n]) ret=-EIO;
 }
 pr_info("KL-EARLY RC1 completed=%d rollback rc=%d\n",i,ret);
 return ret;
}

static bool trial;
module_param(trial,bool,0400);
static int observe(void *v)
{
 struct hw *h=v;
 udelay(3);
 h->mid=readl(h->crg+0x28);
 if (expect(h,RC1_GATES|0x3000,RC1_RST&~0x300U)) return -EBUSY;
 if (trial) return (inspect && lock_only) ? early_config(h) : -EINVAL;
 if (lock_only) return lock_test(h);
 if (inspect) {
  u32 values[ARRAY_SIZE(kl_may_apb)];
  int i,j;
  for (i=0;i<ARRAY_SIZE(kl_may_apb);i++) {
   const struct kl_apb_op *op=&kl_may_apb[i];
   u32 original=readl((op->phy?h->phy:h->ctrl)+op->off);
   u32 prev=original;
   for (j=i-1;j>=0;j--)
    if (op->off==kl_may_apb[j].off && op->phy==kl_may_apb[j].phy) {
     prev=values[j];
     break;
    }
   values[i]=kl_apb_value(op,prev);
   pr_info("KLVV APB plan step=%d phase=%u phy=%u off=%x raw=%08x projected=%08x no-write\n",
      i,op->phase,op->phy,op->off,original,values[i]);
  }
 }
 return expect(h,RC1_GATES|0x3000,RC1_RST&~0x300U);
}
static int start(void)
{
 struct hw h={};
 struct klvv_rc1 r={};
 struct device_node *np,*crg;
 u32 pair[2],layout[3];
 struct resource win;
 struct resource *held=NULL;
 const struct seq_ops ops={gate,reset,expect,observe};
 int ret=klvv_rc1_read(&r);
 if (ret) return ret;
 np=of_find_node_by_path("/pcie_kport_rc@0xefc00000");
 crg=of_find_node_by_path("/clk_hsdt1_crgctrl@0xF8481000");
 ret=-ENODEV;
 if (!np || !crg || !of_device_is_compatible(crg,"hisilicon,clk-cs-extreme-hsdt1-crg") ||
     of_address_to_resource(crg,0,&win) || win.start!=0xf8481000 ||
     resource_size(&win)!=0x1000 ||
     of_property_read_u32_array(np,"assert_info",pair,2) ||
     pair[0]!=0x20 || pair[1]!=0x300 ||
     of_property_read_u32_array(np,"phy_layout_info",layout,3) ||
     layout[0]!=0 || layout[1]!=0x30000 || layout[2]!=0x40000) goto done;
 ret=-ENOMEM;
 {
  struct of_pci_range_parser parser;
  struct of_pci_range range;
  ret=-EINVAL;
  if(of_pci_range_parser_init(&parser,np) || !of_pci_range_parser_one(&parser,&range) ||
     range.cpu_addr!=0xec500000 || range.pci_addr!=0xec500000 || range.size!=0x3700000 ||
     !(range.flags&IORESOURCE_MEM) || of_pci_range_parser_one(&parser,&range)) goto done;
  ret=-EBUSY;
  if(!request_resource(&iomem_resource,&kl_window)) held=&kl_window;
  if(!held) goto done;
  ret=-ENOMEM;
 }
 h.crg=ioremap(win.start,0x1000);
 h.noc=ioremap(0xfff01380,12);
 h.peri=ioremap(0xfff05000,0x100);
 if (!h.crg || !h.noc || !h.peri) goto done;
 if (inspect) {
  if (!cycle) {ret=-EINVAL;goto done;}
  h.ctrl=ioremap(r.apb.start,0x1000);
  h.phy=ioremap(r.phy.start+layout[2],0x1000);
  {
   u32 offset,count;
   if (of_property_read_u32(np,"iatu_base_offset",&offset) || offset!=0x2ffffc ||
       of_property_read_u32(np,"num-viewport",&count) || count!=16) {ret=-EINVAL;goto done;}
   h.atu=ioremap(r.dbi.start+offset+4,0x2000);
   h.cfg=ioremap(r.cfg.start,0x1000);
   if (!h.atu || !h.cfg) goto done;
  }

  h.dbi=ioremap(r.dbi.start,0x1000);
  h.hs=ioremap(r.ctrl.start,0x1000);
  h.tbu=ioremap(0xf8560000,0x1000);
  if (!h.dbi || !h.hs || !h.tbu) goto done;
  h.lp=ioremap(r.tcu.start+0x30000,0x1000);
  h.id=ioremap(r.tcu.start,0x1000);
  if (!h.lp || !h.id) goto done;
  h.xw=ioremap(r.phy.start,0x1000);
  if (!h.ctrl || !h.phy || !h.xw) goto done;
 }
 ret=expect(&h,RC1_GATES,RC1_RST);
 if (!ret && cycle) ret=apb_cycle(&ops,&h);
 pr_info("L420 APB: cycle=%u mid=%08x end=%08x gates=%08x rc=%d\n",
         cycle,h.mid,readl(h.crg+0x28),readl(h.crg+0xc),ret);
done:
 if(h.itcm) iounmap(h.itcm);
 if(h.epatu) iounmap(h.epatu);
 if (h.atu) iounmap(h.atu);
 if (h.cfg) iounmap(h.cfg);
 if (h.dbi) iounmap(h.dbi);
 if (h.hs) iounmap(h.hs);
 if (h.tbu) iounmap(h.tbu);
 if (h.lp) iounmap(h.lp);
 if (h.id) iounmap(h.id);
 if (h.xw) iounmap(h.xw);
 if (h.phy) iounmap(h.phy);
 if (h.ctrl) iounmap(h.ctrl);
 if (h.peri) iounmap(h.peri);
 if (h.noc) iounmap(h.noc);
 if (h.crg) iounmap(h.crg);
 if(held && release_resource(held)) ret=-EIO;
 of_node_put(crg);
 of_node_put(np);
 return ret;
}
// SPDX-License-Identifier: GPL-2.0-only
/* Matched KLVV main power enable only. No rail voltage changes, WLAN and
 * BFGX stay low. Never take the literal 5.4 GPIO numbers. */
#include <linux/module.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/of_address.h>
#include <linux/dmi.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/delay.h>

struct guard {const char *node,*property;u32 base,line;int num;};
static struct guard pins[]={
 {"/hi110x","hi110x,gpio_power_on",0xfec1b000,2},
 {"/hi110x","hi110x,gpio_bfgx_power_on",0xfec17000,6},
 {"/hi110x","hi110x,gpio_wlan_power_on",0xfec13000,0},
 {"/hisi_wifi","hi110x,gpio_host_wakeup_wlan",0xfec17000,7},
 {"/hisi_bfgx","hi110x,gpio_bfgx_wakeup_host",0xfa8ac000,7},
 {"/hisi_wifi","hi110x,gpio_wlan_wakeup_host",0xfa8ad000,4},
};
static int get_line(struct guard *p)
{
 struct device_node *np=of_find_node_by_path(p->node);
 struct of_phandle_args a={};
 struct resource r;
 int ret;
 if (!np) return -ENODEV;
 ret=of_parse_phandle_with_args(np,p->property,"#gpio-cells",0,&a);
 p->num=of_get_named_gpio(np,p->property,0);
 of_node_put(np);
 if (ret) return ret;
 ret=of_address_to_resource(a.np,0,&r);
 of_node_put(a.np);
 if (ret || a.args_count!=2 || a.args[0]!=p->line || a.args[1] ||
    r.start!=p->base || p->num<0) return -EINVAL;
 return gpio_request(p->num,"l420-check");
}
static int b_wake(void)
{
 struct gpio_desc *wake=gpio_to_desc(pins[4].num);
 return wake && gpiod_get_direction(wake)==1 ? gpiod_get_raw_value_cansleep(wake) : -EIO;
}
static int verify(int on)
{
 int i;
 for (i=0;i<ARRAY_SIZE(pins);i++) {
  struct gpio_desc *d=gpio_to_desc(pins[i].num);
  if (!d || gpiod_get_direction(d)!=(i>=4) ||
      gpiod_get_raw_value_cansleep(d)!=((i==0 && on) || i==5)) return -EBUSY;
 }
 return 0;
}
static int ep_line(int i,int hi)
{
 struct gpio_desc *d;
 if (i!=1 && i!=2 && i!=3) return -EINVAL;
 d=gpio_to_desc(pins[i].num);
 if (!d || gpiod_get_direction(d)!=0) return -EINVAL;
 if (gpiod_direction_output_raw(d,hi) || gpiod_get_raw_value_cansleep(d)!=hi)
  return -EIO;
 return 0;
}

static int rails(void)
{
 struct clk *c;
 struct gpio_desc *enable;
 int i,n=0,ret=-ENODEV,restored;
 u32 id;
 if (!dmi_match(DMI_PRODUCT_NAME,"HUAWEI QingYun L420 KLVV-W5821D") ||
     of_property_read_u32(of_root,"board_id",&id) || id!=0x233d93) return -ENODEV;
 c=clk_get_sys("hi110x","clk_pmu32kb");
 if (IS_ERR(c)) return PTR_ERR(c);
 if (clk_get_rate(c)!=32764 || __clk_is_enabled(c)) goto done;
 for (i=0;i<ARRAY_SIZE(pins);i++) {
  ret=get_line(&pins[i]);
  if (ret) goto done;
  n++;
 }
 ret=verify(0);
 if (ret) goto done;
 if (!cycle) {pr_info("KLVV supply: ready; four outputs low, BFGX wake low, WLAN wake high, 32764 Hz off\n");goto done;}
 enable=gpio_to_desc(pins[0].num);
 ret=clk_prepare_enable(c);
 if (ret) goto done;
 msleep(10);
 if (!__clk_is_enabled(c) || verify(0)) {ret=-EBUSY;goto off;}
 ret=gpiod_direction_output_raw(enable,1);
 if (!ret) {
  msleep(20);
  ret=verify(1);
  if (!ret) ret=start();
  if(bt_live)ret=after_pci(ret);
  if (!ret) ret=verify(1);
 }
 restored=gpiod_direction_output_raw(enable,0);
 msleep(5);
 if (restored || verify(0)) ret=-EIO;
off:
 clk_disable_unprepare(c);
 if (__clk_is_enabled(c) || verify(0)) ret=-EIO;
 pr_info("KLVV supply: main and clock cycle, WLAN and BFGX returned low, rc=%d\n",ret);
done:
 while(n) gpio_free(pins[--n].num);
 clk_put(c);
 return ret;
}
/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/kernel_read_file.h>
#include <linux/vmalloc.h>
#include <crypto/sha2.h>
static void *payload;
static unsigned int stage_len;
module_param(stage_len,uint,0400);
#include "dtcm.h"
#include "bfgx.h"
static int stage_entry(void)
{
 u8 check[32],got[32];
 const char *hash="fe3923de14c8cfd7a53f4fd81a0dc4d1b0590a73778c1fda50ae41c34e8b08bf";
 int ret=-EINVAL;
 ssize_t n;
 if((stage_len!=4096 && stage_len!=524136) || rom!=2 || hex2bin(check,hash,32))
  return -EINVAL;
 n=kernel_read_file_from_path_initns("/vendor/firmware/hi1105/pilot/WL_ITCM.bin",0,
           &payload,524136,NULL,READING_FIRMWARE);
 if(n<0) return n;
 if(n!=524136) goto out;
 sha256(payload,n,got);
 if(memcmp(check,got,32)) goto out;
 ret=dtcm_load();
 if(!ret)ret=b_load();
 if(!ret) ret=rails();
 b_unload();
 vfree(dtcm_file);dtcm_file=NULL;
out:
 vfree(payload);
 payload=NULL;
 return ret;
}

static int kl_copy_fw(struct hw *h)
{
 return bfgx_test(h);
}
#include "worker.h"
