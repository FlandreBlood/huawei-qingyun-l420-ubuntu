/* SPDX-License-Identifier: GPL-2.0-only */
/* KLVV HSDT1 only. Derived from Huawei pcie-may.c and clk-ppll.c.
 * Caller holds RC1 exclusive power lock, APB gates, isolation release and
 * shared reference. No consumers may be attached while restoring the PLL. */
#ifndef KL_MAY_PLL
#define KL_MAY_PLL
struct kl_pll_io {
 int (*ready)(void *c);
 u32 (*rd)(void *c,u32 off);
 void (*wr)(void *c,u32 off,u32 val);
 void (*pause_us)(void *c,u32 us);
};
struct kl_pll_save {
 u32 saved[8];
 bool owner;
};
static const u32 kl_pll_off[]={0x198,0x19c,0x224,0x228,0x22c,0x230,0x234,0x238};
static const u32 kl_pll_setup[]={0x01f05306,0x06555555,0x8c000004,0x00b40000,
 0x20101fa8,0x2404ff20,0x0004013f,0x00000046};
static int kl_pll_write(const struct kl_pll_io *io,void *c,u32 reg,u32 v)
{
 io->wr(c,reg,v);
 return io->rd(c,reg)==v ? 0:-EIO;
}
static int kl_pll_restore(const struct kl_pll_io *io,void *c,struct kl_pll_save *p)
{
 int i;
 u32 v;
 if (!p->owner) return 0;
 if (io->ready(c)) return -EBUSY;
 v=io->rd(c,0x198);
 if (v&1) {
  if (kl_pll_write(io,c,0x198,v|2) ||
      kl_pll_write(io,c,0x198,(v|2)&~1U)) return -EIO;
 }
 for (i=0;i<60 && (io->rd(c,0x208)&1);i++) io->pause_us(c,1);
 if (io->rd(c,0x208)&1) return -ETIMEDOUT;
 for (i=7;i>=0;i--)
  if (kl_pll_write(io,c,kl_pll_off[i],p->saved[i])) return -EIO;
 p->owner=false;
 return 0;
}
static inline int kl_pll_start(const struct kl_pll_io *io,void *c,struct kl_pll_save *p)
{
 int i,good=0,err=-EIO;
 if (p->owner || io->ready(c)) return -EBUSY;
 for (i=0;i<8;i++) p->saved[i]=io->rd(c,kl_pll_off[i]);
 if ((p->saved[0]&1) || (io->rd(c,0x208)&1)) return -EBUSY;
 p->owner=true;
 if (kl_pll_write(io,c,0x19c,p->saved[1]&~(1U<<27))) goto rollback;
 for (i=2;i<8;i++)
  if (kl_pll_write(io,c,kl_pll_off[i],kl_pll_setup[i])) goto rollback;
 if (kl_pll_write(io,c,0x198,kl_pll_setup[0]) ||
     kl_pll_write(io,c,0x19c,kl_pll_setup[1])) goto rollback;
 io->pause_us(c,5);
 if (kl_pll_write(io,c,0x198,kl_pll_setup[0]|1)) goto rollback;
 io->pause_us(c,20);
 /* CONFIG_PLL_LOCK_RETRY: one bounded attempt. Do not repeatedly
  * power cycle hardware on an uncharacterised board. */
 for (i=0;i<60 && good<20;i++) {
  good=(io->rd(c,0x208)&1) ? good+1 : 0;
  io->pause_us(c,1);
 }
 if (good!=20) {err=-ETIMEDOUT;goto rollback;}
 if (kl_pll_write(io,c,0x198,0x01f05305) || !(io->rd(c,0x208)&1)) goto rollback;
 return 0;
rollback:
 return kl_pll_restore(io,c,p) ? -EBUSY : err;
}
#endif
