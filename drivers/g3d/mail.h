/* SPDX-License-Identifier: GPL-2.0-only */
/* Synchronous IPC v230, fast TX14, AP1 -> LPM3 only. */
#include "klvv_g3d.h"
struct kl_io {
	void *arg;
	u32 (*get)(void *,u32);
	void (*put)(void *,u32,u32);
	int (*poll)(void *,u32,u32,u32,unsigned int);
	unsigned int issued;
};
#define SLOT (14 * 64)
#define KEY 0x1acce551
#define M_SRC SLOT
#define M_DST (SLOT + 12)
#define M_MODE (SLOT + 16)
#define M_MASK (SLOT + 20)
#define M_CLEAR (SLOT + 24)
#define M_SEND (SLOT + 28)
#define M_DATA (SLOT + 32)
#define M_LOCK 0xa00
#define M_RAW 0x80c
static int kl_sync(void *ctx, const u32 *req, u32 *ack, u32 ms)
{
	struct kl_io *io = ctx;
	u32 mask, lock;
	int i, n = -EIO;
#define RD(a) io->get(io->arg, (a))
#define WR(a,v) io->put(io->arg, (a), (v))
	if (!io || !ack || !req || ms != 300 || req[1] ||
	    (req[0] != 0x30004 && req[0] != 0x30104))
		return -EINVAL;
	if (RD(M_MODE) != 16 || RD(M_SRC) || RD(M_DST) != 8 ||
	    (RD(M_RAW) & (1U << 14)))
		return -EBUSY;
	mask = RD(M_MASK);
	lock = RD(M_LOCK);
	if (lock > 1)
		return -EIO;
	if (lock) {
		WR(M_LOCK, KEY);
		if (RD(M_LOCK))
			return -EACCES;
	}
	if (RD(M_MODE) != 16 || RD(M_SRC))
		return -EBUSY;
	WR(M_SRC, 2);
	if (RD(M_SRC) != 2)
		return -EBUSY;
	if (RD(M_MODE) != 32)
		goto release;
	WR(M_MASK, 0xffffffff);
	WR(M_MASK, RD(M_MASK) & ~10U);
	WR(SLOT + 4, 8);
	WR(M_MODE, 0);
	if (RD(M_DST) != 8 || (RD(M_MASK) & 0x1fff) != 0x1ff5 ||
	    RD(M_MODE) != 32)
		goto release;
	WR(M_DATA, req[0]);
	WR(M_DATA + 4, req[1]);
	io->issued++;
	WR(M_SEND, 2);
	if (io->poll(io->arg, M_MODE, 0xf0, 128, ms * 1000))
		return -ETIMEDOUT; /* never clear a pending remote transaction */
	if (RD(M_SRC) != 2)
		return -EIO;
	for (i = 0; i < 8; i++)
		ack[i] = RD(M_DATA + i*4);
	for (i = 0; i < 8; i++)
		WR(M_DATA + i*4, 0);
	WR(M_CLEAR, 2);
	n = 8;
release:
	WR(M_MASK, 0xffffffff);
	WR(M_SRC, 2);
	if (io->poll(io->arg, M_MODE, 0xf0, 16, 1000) || RD(M_SRC))
		return -EIO;
	/* Don't reconfigure other channels. Restore the local mask if writable. */
	if (!(RD(M_RAW) & (1U << 14)))
		WR(M_MASK, mask);
	return n;
#undef RD
#undef WR
}
static void kl_config(struct kl_g3d *p, struct kl_io *io)
{
	*p = (struct kl_g3d){
		.state=KL_OFF, .index=14, .src=1, .dst=3, .timeout_ms=300,
		.enable={0x30004,0}, .disable={0x30104,0},
		.sync=kl_sync, .ctx=io,
	};
}
