/* SPDX-License-Identifier: GPL-2.0-only */
/* Serialized by the per-port mutex. Never wait for the global PCI lock
 * while holding the local guard. The remove/shutdown path may take them
 * in the opposite order. A detached endpoint cannot be reattached. */
enum kl_bind_phase { CLEAR, ARMED, OWNED, IN_WORK, QUIET, DETACHED };
struct kl_life { enum kl_bind_phase state; unsigned int add,remove; };
static inline int kl_arm(struct kl_life *l)
{
 if(l->state!=CLEAR)return -EBUSY;
 l->state=ARMED;
 return 0;
}
static inline int kl_attach(struct kl_life *l,int exact)
{
 if(l->state!=ARMED || !exact)return -ENODEV;
 l->state=OWNED;l->add++;
 return 0;
}
static inline int kl_enter(struct kl_life *l,int checked)
{
 if(l->state!=OWNED || !checked)return -ENODEV;
 l->state=IN_WORK;
 return 0;
}
static inline int kl_finish(struct kl_life *l,int drained)
{
 if(l->state!=IN_WORK || !drained)return -EBUSY;
 l->state=QUIET;
 return 0;
}
static inline int kl_detach(struct kl_life *l)
{
 if(l->state!=OWNED && l->state!=QUIET)return -EBUSY;
 l->state=DETACHED;l->remove++;
 return 0;
}
