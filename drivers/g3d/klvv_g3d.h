// SPDX-License-Identifier: GPL-2.0
/* L420 ip@11. Caller serializes transactions, supplies verified initial
 * state and owns the mailbox. UNKNOWN must never be treated as OFF. */
#ifndef KLVV_G3D_H
#define KLVV_G3D_H
#include <linux/errno.h>
#include <linux/types.h>
enum kl_power { KL_UNKNOWN, KL_OFF, KL_ON };
struct kl_g3d {
	enum kl_power state;
	u32 index, src, dst, timeout_ms, enable[2], disable[2];
	/* Synchronous manual ACK, two request words, max eight words back.
	 * Return the number of valid ACK words or a negative errno. */
	int (*sync)(void *ctx, const u32 *req, u32 *ack, u32 timeout_ms);
	void *ctx;
};

static int kl_g3d_set(struct kl_g3d *g, enum kl_power to)
{
	const u32 *req;
	u32 ack[8] = {};
	int n;

	if (!g || !g->sync || g->index != 14 || g->src != 1 ||
	    g->dst != 3 || g->timeout_ms != 300 ||
	    g->enable[0] != 0x30004 || g->enable[1] ||
	    g->disable[0] != 0x30104 || g->disable[1] ||
	    (to != KL_OFF && to != KL_ON))
		return -EINVAL;
	if (g->state != KL_OFF && g->state != KL_ON)
		return -EAGAIN;
	if (g->state == to)
		return 0;
	req = to == KL_ON ? g->enable : g->disable;
	g->state = KL_UNKNOWN;
	n = g->sync(g->ctx, req, ack, g->timeout_ms);
	if (n < 0)
		return n;
	if (n < 2 || n > 8 || ack[0] != req[0])
		return -EPROTO;
	if (ack[1] >> 24)
		return -EREMOTEIO;
	g->state = to;
	return 0;
}
#endif
