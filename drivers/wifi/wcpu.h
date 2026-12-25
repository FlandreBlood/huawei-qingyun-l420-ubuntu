/* SPDX-License-Identifier: GPL-2.0-only */
/* hi1105 ASIC windows. BAR0 offsets chosen by the host. */
struct ib {u32 index,offset,bytes,target,old[7],n;};
static const u8 ib_reg[]={8,16,20,4};
static int ib_ok(struct hw *h,struct ib *b)
{
 void __iomem *a=h->epatu+0x100+0x200*b->index;
 u32 host=0xec800000+b->offset;
 return stage_ready(h) && !readl(a) && readl(a+4)==BIT(31) && readl(a+8)==host &&
        !readl(a+12) && readl(a+16)==host+b->bytes-1 &&
        readl(a+20)==b->target && !readl(a+24);
}
static int ib_off(struct hw *h,struct ib *b)
{
 void __iomem *a=h->epatu+0x100+0x200*b->index;
 int tries,rc=0;
 while(b->n){
  u8 r=ib_reg[--b->n];
  for(tries=0;tries<2;tries++){
   if(!stage_ready(h))return -ENOLINK;
   writel(b->old[r/4],a+r);
   if(readl(a+r)==b->old[r/4])break;
  }
  if(tries==2)return -EIO;
 }
 return rc;
}
static int ib_on(struct hw *h,struct ib *b)
{
 void __iomem *a=h->epatu+0x100+0x200*b->index;
 u32 host=0xec800000+b->offset, v[]={host,host+b->bytes-1,b->target,BIT(31)};
 int i;
 if(!stage_ready(h) || b->n || b->index<1 || b->index>4 ||
    b->offset<0xc0000 || !b->bytes || b->offset>=0x800000 ||
    b->bytes>0x800000-b->offset || ((b->bytes|b->offset|b->target)&0xfff))return -EINVAL;
 for(i=0;i<7;i++)b->old[i]=readl(a+4*i);
 if(b->old[0]||b->old[1]||b->old[2]||b->old[3]||b->old[5]||b->old[6]||
    (b->old[4] && b->old[4]!=0xfff && b->old[4]!=0xffff))return -EBUSY;
 for(i=0;i<4;i++){
  if(!stage_ready(h))return -ENOLINK;
  b->n++;
  writel(v[i],a+ib_reg[i]);
  if(readl(a+ib_reg[i])!=v[i])return -EIO;
 }
 return ib_ok(h,b)?0:-EIO;
}
/* WCPU only. Cmd is MMIO-only, with no host addresses on device. */
struct wi {
 struct hw *h;struct ib a,p,d,r;
 void __iomem *aon,*pci;
};
static bool w_up(struct wi *w)
{
 struct hw *h=w->h;
 return ib_ok(h,&w->a)&&ib_ok(h,&w->p)&&ib_ok(h,&w->d)&&ib_ok(h,&w->r);
}
#include "bootstrap.h"
static int w_run(struct wi *w)
{
 u32 old;
 int i;
 if(!w_up(w))return -ENOLINK;
 old=readl(w->pci+0x2e4);
 pr_info("KL-WCPU pre sel=%x ldo=%x wake=%x resetB=%x waitB=%x share=%x\n",
 readw(w->aon+0x204),readw(w->aon+0x2120),readw(w->aon+0x22a8),
 readw(w->aon+0x94),readw(w->aon+0xe04),old);
 for(i=0;i<10;i++){
  msleep(12);
  if(!w_up(w)||readl(w->pci+0x2e4)!=old)return -EIO;
 }
 return boot_wifi?w_go(w):0;
}
#include "gpioirq.h"
static int wlan_test(struct hw *h)
{
 struct wi w={h,{2,0x130000,0x10000,0x50000000},{3,0x140000,0x10000,0x40000000},
                 {1,0xc0000,0x68000,0x20018000},{4,0x200000,0x100000,0x60000000},
                 h->itcm+0x130000,h->itcm+0x147000};
 struct ib *regions[]={&w.a,&w.p,&w.d,&w.r};
 int i,rc=0;
 for(i=0;i<4&&!rc;i++)rc=ib_on(h,regions[i]);
 if(!rc)rc=w_patch(&w);
 while(i>0)if(ib_off(h,regions[--i]))rc=-EIO;
 pr_info("KL-WCPU windows closed rc=%d\n",rc);
 return rc;
}
