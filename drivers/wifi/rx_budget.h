/* SPDX-License-Identifier: GPL-2.0-only */
/* Only return to the live polling thread after an entire RX batch has
 * passed validation and the requested TX completion has been accounted.
 * This is not an idle indication. In particular it cannot ungate the IRQ,
 * end a scan, return a TX page early, or authorize a DMA teardown. */
static int kl_rx_slice(unsigned int live, unsigned int step, unsigned int st,
  unsigned int fifo, unsigned int tx, unsigned int target,
  unsigned int initial_rx, unsigned int previous_rx, unsigned int rx, unsigned int valid)
{
 if (!live || tx!=target || st&~12U || fifo!=0xaaa0U) return 0;
 if (rx!=valid || previous_rx<initial_rx || rx<=previous_rx || rx-previous_rx>32U)
  return 0;
 return step>=8 && rx-initial_rx>=8;
}
