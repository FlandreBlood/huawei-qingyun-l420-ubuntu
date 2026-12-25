/* SPDX-License-Identifier: GPL-2.0-only */
/* One HCC frame per doorbell. Each frame uses two DMA descriptors.
 * Both FIFOs are popped. Only the nonempty channel owns an address. */
static int account(unsigned int n0,unsigned long long a0,unsigned int n1,
                   unsigned long long a1,unsigned long long wanted)
{
 if(n0==2 && !n1)return a0==wanted;
 if(n1==2 && !n0)return a1==wanted;
 return 0;
}
