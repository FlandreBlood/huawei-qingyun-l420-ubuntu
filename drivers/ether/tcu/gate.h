/* SPDX-License-Identifier: GPL-2.0-only */
struct kl_rc0_sample {
 unsigned int gate,request,reset,pll,link,root,device,command,devsta,pm;
 unsigned int bar,chip,txcfg,aw,ar;
};
/* KLVV-W5821D, firmware handoff only. Both engines must be stopped.
 * Do not try to "fix" an unexpected handoff here. */
static inline int kl_cold(const struct kl_rc0_sample *s)
{
 return s->gate==0x10293e && s->request==s->gate && s->reset==0xfc0a &&
        s->pll==0x4b && s->link==0x8028 && s->root==0x36a019e5 &&
        s->device==0x816810ec && (s->command==7 || s->command==2) && s->devsta==0x10 &&
        s->pm==8 && s->bar==0xea404004 && s->chip==0 &&
        s->txcfg==0x57100d00 && !s->aw && !s->ar;
}
static inline int kl_gate_state(unsigned int request,unsigned int gate,
                                unsigned int reset,unsigned int on)
{
 return on<2 && reset==0xfc0a && request==gate && gate==(0x10293e|(on<<10));
}
static inline int kl_quiet(unsigned int rp,unsigned int ep,unsigned int status,
                            unsigned int pending,unsigned int chip)
{
 return rp==0x102 && ep==2 && status==0x10 && pending==0x10 && !chip;
}
static inline int kl_ids(unsigned int a,unsigned int b,unsigned int c,
                         unsigned int cr,unsigned int ack)
{
 return a==0x080e7e0f && b==0x0e730518 && c==0x00100072 && !cr && !ack;
}
