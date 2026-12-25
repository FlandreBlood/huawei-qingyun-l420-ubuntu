/* SPDX-License-Identifier: GPL-2.0-only */
/* Verbatim 16-bit bfgx_cfg list after file load, 20210911121031.
 * BUCK_MODE=0 must already match the board, no regulator change.
 * BME off. Bounded UART SYS handshake. Return to B reset and chip off, no SRAM replay. */
#include "system.h"
static int b_release(struct b_link *l,struct ib *d,bool *launched)
{
 static const struct {u32 addr;u16 val;} seq[]={
  {0x50002180,0},{0x50002184,0},{0x50001400,0},{0x50001404,0},
  {0x50002080,0x1491},{0x50002100,0x2fd},{0x50002130,0x240},
  {0x50003a80,3},{0x50003a84,3},{0x50003a80,1},{0x50003a84,1},
  {0x40040020,15},{0x40040020,5},{0x40041040,0x7f},{0x50003324,0x7fc}
 };
 int i,rc;
 if(!uart.armed || !b_wait(l) || readw(l->p+0x1850) || b_wake()!=0 ||
    uart.n || uart.errors || uart.overflow)return -EBUSY;
 for(i=0;i<ARRAY_SIZE(seq);i++){
  u32 a=seq[i].addr;
  void __iomem *reg;
  if(!b_wait(l) || !ib_ok(l->h,d))return -ENOLINK;
  if(a>=0x50000000 && a<=0x5000fffe)reg=l->p+(a-0x50000000);
  else if(a>=0x40040000 && a<=0x40041ffe)reg=l->h->itcm+d->offset+(a-0x40040000);
  else return -ERANGE;
  writew(seq[i].val,reg);
  readw(l->p+0xe04);
 }
 if(!b_wait(l) || readw(l->p+0x1850) || b_wake()!=0)return -EIO;
 *launched=true;
 writew(0,l->p+0xe04);
 readw(l->p+0xe04);
 rc=b_attach();
 if(!rc)bt_live=true;
 else b_finish(rc);
 pr_info("KL-PS released=1 control=%d end=%d FR=%x\n",rc,b_wake(),readl(uart.u+0x18));
 if(!ib_ok(l->h,&l->aon))return -ENOLINK;
 if(bt_live)return 0;
 writew(0,l->p+0x94);
 return readw(l->p+0x94)?-EIO:rc;
}
