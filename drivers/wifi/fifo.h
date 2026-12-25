/* SPDX-License-Identifier: GPL-2.0-only */
/* Source is Hi1105 PCIE_HOST_INTR_STATUS, not host2device doorbell bits. */
enum cause { IDLE, COMPLETION, PARTIAL, ABORT, NO_LINK, UNKNOWN };
struct events { unsigned int done, pairs, half; };
static enum cause decode(unsigned int status,unsigned int fifo,struct events *e)
{
 unsigned int empty=(fifo>>1)&0x55;
 e->done=0;e->pairs=0;e->half=0;
 if(status==~0U || fifo==~0U)return NO_LINK;
 if(status&0x600)return ABORT;
 if((status&~0x7ffU) || fifo>>16 || (fifo & (fifo>>1)&0x5555))return UNKNOWN;
 e->done=status&12;
 e->pairs=(!(empty&5))|((!(empty&0x50))<<1);
 e->half=((empty^(empty>>2))&1)|(((empty^(empty>>2))>>3)&2);
 if(e->half)return PARTIAL;
 return (e->done||e->pairs)?COMPLETION:IDLE;
}
