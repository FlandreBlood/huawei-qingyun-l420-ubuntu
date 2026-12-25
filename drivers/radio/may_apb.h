/* SPDX-License-Identifier: GPL-2.0-only */
/* L420 MAY cold host sequence derived from pcie-kport-common.c and pcie-may.c.
 * Stages must be interleaved with the clock and PHY transitions. */
enum kl_phase { EARLY_APB, PLL_STABLE, PHY_CONFIGURED };
struct kl_apb_op { u32 phase, phy, off, mask, value; };
static const struct kl_apb_op kl_may_apb[]={
 {EARLY_APB,0,0x64,0x7e,0x6c},
 {EARLY_APB,1,4,2,2},
 {EARLY_APB,0,0x58,1,0},
 {EARLY_APB,0,0x1c,0x400,0x400},
 {EARLY_APB,0,0,0xf0000000,0x40000000},
 {EARLY_APB,0,0x30,0xf,2},
 {EARLY_APB,1,4,0xa0000,0x20000},
 {PLL_STABLE,1,4,0x100,0},
 {PLL_STABLE,1,0,0x4000,0},
 {PHY_CONFIGURED,0,0x30,4,4},
};
static inline u32 kl_apb_value(const struct kl_apb_op *op,u32 prev)
{
 return (prev&~op->mask)|op->value;
}
