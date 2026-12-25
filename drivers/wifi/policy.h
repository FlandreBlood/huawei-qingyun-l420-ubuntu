/* SPDX-License-Identifier: GPL-2.0-only */
/* STA only. ACTIVATE is idempotent, no return to PS before power cycle.
 * Both KLVV kernels use 494(NO_POWERSAVE) followed by 232(HOST,OFF). */
static inline unsigned int kl_policy_action(unsigned int requested,unsigned int applied,
                                           unsigned int phase,unsigned int stopping)
{
 return requested==1 && !applied && !stopping && (phase==0 || phase==6);
}
static inline int kl_poll_due(unsigned int sent,unsigned int count,unsigned int epoch)
{
 if (epoch>4 || count>120)return 0;
 return sent<count;
}
/* Hi1105 (not MCM). DELAY_SWITCH, SW, master 0, target, COMMAND.
 * A diagnostic override for a single power epoch. No NVRAM writes. */
static inline int kl_chain_cmd(unsigned int selection,unsigned char data[5])
{
 if(selection<1 || selection>3)return -1;
 data[0]=2;data[1]=0;data[2]=0;data[3]=selection;data[4]=16;
 return 0;
}
#ifdef __KERNEL__
static unsigned int chain_mode;
module_param(chain_mode,uint,0400);
static bool awake;
static bool forced_active;
static unsigned int refresh;
module_param(awake,bool,0600);
module_param(forced_active,bool,0400);
module_param(refresh,uint,0600);
#endif
