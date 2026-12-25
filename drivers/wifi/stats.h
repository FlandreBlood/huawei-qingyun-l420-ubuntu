/* SPDX-License-Identifier: GPL-2.0-only */
/* KLVV 2203 + 2403, WLAN_CFGID_QUERY_STATION_STATS, response event 1.
 * The request holds only the currently associated peer. No frame dumps. */
struct kl_report {
 unsigned int rx,tx,retries,dropped,failed,beacons,timeouts,flags,tx_rate,rx_rate;
 int db,snr0,snr1,noise;
 unsigned int chan_load;
};
static unsigned int kl_le(const unsigned char *p)
{
 return p[0] | ((unsigned int)p[1]<<8) | ((unsigned int)p[2]<<16) | ((unsigned int)p[3]<<24);
}
static int kl_unpack_stat(struct kl_report *r,const unsigned char *p,unsigned int n)
{
 if(n!=64 || kl_le(p)!=((60U<<16)|483U) || p[4]!=1)return -1;
 p+=4;
 r->rx=kl_le(p+4);r->tx=kl_le(p+8);
 r->retries=kl_le(p+20);r->dropped=kl_le(p+24);r->failed=kl_le(p+28);
 /* Matching the KLVV hmac_proc_query_response_event layout.
  * Report raw values only. chload units vary between vendor branches. */
 r->noise=(int)(p[32]+256U*p[33]);if(r->noise>=32768)r->noise-=65536;
 r->chan_load=p[34]+256U*p[35];
 r->beacons=kl_le(p+40);r->timeouts=kl_le(p+44);
 r->flags=p[48];r->tx_rate=p[50]+256U*p[51];r->rx_rate=p[56]+256U*p[57];
 r->db=(signed char)p[1];r->snr0=(signed char)p[38];r->snr1=(signed char)p[39];
 return 0;
}
#include "policy.h"
#ifdef __KERNEL__
static unsigned int count_stats;
module_param(count_stats,uint,0400);
static void kl_decode_stat(const u8 *msg,unsigned int len)
{
 struct kl_report q={};
 if(!count_stats || kl_unpack_stat(&q,msg,len))return;
 if(q.db<0 && q.db>=-120)WRITE_ONCE(signal_db,q.db);
 pr_info("KL-STAT db=%d snr=%d/%d rx=%u tx=%u retry=%u drop=%u fail=%u bcn=%u timeout=%u flags=%u legacy=%u/%u noise=%d load=%u\n",
  q.db,q.snr0,q.snr1,q.rx,q.tx,q.retries,q.dropped,q.failed,q.beacons,q.timeouts,q.flags,q.tx_rate,q.rx_rate,q.noise,q.chan_load);
}
#endif
