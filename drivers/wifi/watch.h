/* SPDX-License-Identifier: GPL-2.0-only */
#include "fifo.h"
static int watch_edma(struct wi *w,const char *tag)
{
 struct events e;
 unsigned int st,f,mask;
 enum cause c;
 if(!w_up(w))return -ENOLINK;
 mask=readl(w->pci+0x2e8);
 st=readl(w->pci+0x2ec);
 f=readl(w->pci+0x478);
 c=decode(st,f,&e);
 pr_info("KL-EDMA %s mask=%x st=%x fifo=%x cause=%u done=%x pairs=%u half=%u\n",
          tag,mask,st,f,c,e.done,e.pairs,e.half);
 return c==IDLE && w_up(w)?0:-EPROTO;
}
