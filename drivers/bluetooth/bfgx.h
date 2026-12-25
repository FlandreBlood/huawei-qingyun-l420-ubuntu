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
struct b_link { struct hw *h; struct ib aon; void __iomem *p; };
static bool b_wait(struct b_link *l)
{
 return ib_ok(l->h,&l->aon) && readw(l->p+0x94)==1 && readw(l->p+0xe04)==1;
}
#include "bmem.h"
static int bfgx_test(struct hw *h)
{
 struct b_link l={h,{2,0x130000,0x10000,0x50000000},h->itcm+0x130000};
 int rc=ib_on(h,&l.aon);
 if(!rc){
  u16 rst=readw(l.p+0x94),wait=readw(l.p+0xe04);
  pr_info("KL-AON rst=%04x wait=%04x wake=%d\n",rst,wait,b_wake());
  if(rst!=0 || wait!=1 || b_wake()!=0 || !ib_ok(h,&l.aon)){rc=-EBUSY;goto off;}
  /* bfgx_cfg lines 3-5. Wait until both files have been verified. */
  writew(1,l.p+0x94);
  readw(l.p+0x94);
  msleep(5);
  rc=b_wait(&l)?b_work(&l):-EIO;
  if(!ib_ok(h,&l.aon))rc=-ENOLINK;
  else if(!bt_live){
   writew(0,l.p+0x94);
   if(readw(l.p+0x94)!=0 || (!fire_bt && readw(l.p+0xe04)!=1))rc=-EIO;
   pr_info("KL-BCPU reset=%x wait=%x rc=%d\n",readw(l.p+0x94),readw(l.p+0xe04),rc);
  }
 }
off:
 if(ib_off(h,&l.aon))rc=-EIO;
 pr_info("KL-AON restore rc=%d\n",rc);
 return rc;
}

#include "controller.h"
