/* SPDX-License-Identifier: GPL-2.0-only */
/* L420 KLVV, Hi1105, factory HMAC trace, baseline54/events5.
 * 0 original, 1 synchronize state transitions around a scan,
 * 2 add the pre-scan VAP rate setup used on the stock board.
 * The initial protocol is NEVER advertised to the AP. Refresh to the
 * supported 11a/20 MHz peer before join. No HT, VHT or HE association.
 */
static unsigned int stock_scan;
#ifdef __KERNEL__
module_param(stock_scan,uint,0400);
MODULE_PARM_DESC(stock_scan,"L420 scan experiment, 153 only: 0 original 1 state 2 state + startup rate profile");
#endif
static inline int stock_ok(unsigned int ch,unsigned int mode,unsigned int refresh,
                           unsigned int legacy2g,unsigned int proto)
{
 return !mode || (mode<=2 && sta_valid(ch) && refresh==1 && !legacy2g && !proto);
}
static inline int stock_rate(unsigned char *p,unsigned int n,unsigned int flag)
{
 unsigned int j;
 if(!p || n!=24 || flag>1)return -1;
 for(j=0;j<n;j++)p[j]=0;
 p[0]=flag;
 p[1]=10;p[2]=1;p[3]=8;
 return 0;
}

/* Repeat only unanswered association requests. Never retry after rejection,
 * a peer departure or a host teardown. Do not extend the connect timeout. */
static inline int stock_retry(unsigned int mode,unsigned int ch,unsigned int phase,
                              unsigned int result,unsigned int repeats,int active)
{
 return (mode==1 || mode==2) && sta_valid(ch) && ch>=149 && phase==5 && !result &&
        repeats<4 && active;
}

/* A single empty FIFO sample cannot rule out a late RX notification.
 * Restart the quiet window if any completion or producer changes. */
static inline unsigned int stock_quiet(unsigned int previous,unsigned int prior_rx,
 unsigned int rx,unsigned int valid,unsigned int rd,unsigned int status,
 unsigned int fifo,int wake)
{
 if(prior_rx!=rx || valid!=rx || rx>0x1fffffff || rd!=8U*rx ||
    status || fifo!=0xaaaa || wake)return 0;
 return previous>=40?40:previous+1;
}
