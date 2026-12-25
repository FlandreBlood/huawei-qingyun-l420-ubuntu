/* SPDX-License-Identifier: GPL-2.0-only */
/* The caller owns power sequencing and the lock. No fallback to bypass.
 * The firmware request is fixed to the controller that supplies RC1. */
struct kl_tcu_preflight {
 bool exclusive,isolated_dma,phy_ready,pipe_stable,noc_active;
 unsigned int rc, tcu, stream;
};
static int kl_tcu_grant(const struct kl_tcu_preflight *p,
                        unsigned long (*request)(unsigned int,unsigned int))
{
 if (!p || !request || p->rc!=1 || p->tcu!=4 || p->stream!=15)
  return -ENODEV;
 if (!p->exclusive || !p->isolated_dma || !p->phy_ready ||
     !p->pipe_stable || !p->noc_active)
  return -EBUSY;
 return request(MM_SMMU_FID_TCUCTL_UNSEC,4) ? -EACCES : 0;
}
