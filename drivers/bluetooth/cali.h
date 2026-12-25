/* SPDX-License-Identifier: GPL-2.0-only */
/* Hi1105 PS calibration receive path. The 492 byte BT report belongs
 * at the start of the 2048 byte BFGX block, never over the INI tail.
 * Feed after PS demux, discard partial state on timeout/line errors. */
#define KL_BT_REPORT 492
struct kl_cali_rx {
 unsigned int used;
 u8 frame[KL_BT_REPORT + 5];
};
static void kl_cali_cancel(struct kl_cali_rx *r)
{
 memzero_explicit(r, sizeof(*r));
}
static int kl_cali_feed(struct kl_cali_rx *r, u8 v, u8 *dst, unsigned int capacity)
{
 unsigned int n;
 int ret = -EBADMSG;
 if (!r) return -EINVAL;
 if (!dst || capacity < KL_BT_REPORT) {
  kl_cali_cancel(r);
  return -ENOSPC;
 }
 n = r->used;
 if (n >= sizeof(r->frame)) goto reset;
 r->frame[n] = v;
 if ((n == 0 && v != 0x7e) || (n == 1 && v != 0x12) ||
     (n == 3 && get_unaligned_le16(r->frame + 2) != sizeof(r->frame)))
  goto reset;
 if (++r->used < sizeof(r->frame)) return 0;
 if (v != 0x7e) goto reset;
 if (r->frame[7] & 0x80) {
  ret = -ERANGE;
  goto reset;
 }
 memcpy(dst, r->frame + 4, KL_BT_REPORT);
 ret = 1;
reset:
 kl_cali_cancel(r);
 return ret;
}
