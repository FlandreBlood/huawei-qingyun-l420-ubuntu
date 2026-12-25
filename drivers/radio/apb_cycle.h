/* SPDX-License-Identifier: GPL-2.0-only */
/* Dedicated PCIe1 APB resets only. No endpoint power or DMA.
 * Test against the measured usb0-on state; do not restore a full word. */
#define RC1_GATES 0x048601f3U
#define RC1_RST 0x01fffb89U
#define RC1_APB 0x300U
#define RC1_PHY_CLK 0x1000U
#define RC1_SYS_CLK 0x2000U
struct seq_ops {
 int (*gate)(void *, unsigned int, int);
 int (*reset)(void *, unsigned int, int);
 int (*expect)(void *, unsigned int, unsigned int);
 int (*observe)(void *);
};
static int apb_cycle(const struct seq_ops *o, void *ctx)
{
 unsigned int phy=RC1_PHY_CLK, sys=RC1_SYS_CLK;
 int err, clean=0;
 if (o->expect(ctx,RC1_GATES,RC1_RST)) return -EBUSY;
 err=o->gate(ctx,phy,1);
 if (err) goto phy_off;
 err=o->expect(ctx,RC1_GATES|phy,RC1_RST);
 if (err) goto phy_off;
 err=o->gate(ctx,sys,1);
 if (err) goto sys_off;
 err=o->expect(ctx,RC1_GATES|phy|sys,RC1_RST);
 if (err) goto sys_off;
 err=o->reset(ctx,RC1_APB,0);
 if (!err) err=o->expect(ctx,RC1_GATES|phy|sys,RC1_RST & ~RC1_APB);
 if (!err) err=o->observe(ctx);
 clean=o->reset(ctx,RC1_APB,1);
 if (o->expect(ctx,RC1_GATES|phy|sys,RC1_RST)) clean=-EIO;
sys_off:
 if (o->gate(ctx,sys,0)) clean=-EIO;
phy_off:
 if (o->gate(ctx,phy,0)) clean=-EIO;
 if (o->expect(ctx,RC1_GATES,RC1_RST)) clean=-EIO;
 return clean ? clean : err;
}
