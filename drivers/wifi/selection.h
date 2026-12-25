/* SPDX-License-Identifier: GPL-2.0-only */
/* Copy only validated JOIN inputs. No DMA references or user secrets. */
#define AP_LIMIT 96
struct kl_ap {
 struct kl_join_input join;
 unsigned long seen;
 int signal;
 unsigned char wide;
};
static int kl_pick(const struct kl_ap *list,const unsigned char *ssid,unsigned int len,
 const unsigned char *fixed,const unsigned char *hint,unsigned int channel,
 unsigned long now,unsigned long age)
{
 int best=-1,score=-10000,strong149=-1;
 unsigned int i;
 if(!ssid || len<1 || len>32)return -1;
 for(i=0;i<AP_LIMIT;i++){
  const struct kl_join_input *j=&list[i].join;
  int rank=list[i].signal;
  if(j->ssid_len!=len || memcmp(j->ssid,ssid,len) || !sta_valid(j->channel) ||
     now-list[i].seen>age || (fixed && memcmp(j->bssid,fixed,6)) ||
     (channel && channel!=j->channel))continue;
  /* A supplicant hint is not a fixed BSSID. On the new site the same
   * SSID and primary are advertised at very different levels. Prefer
   * the hint for close candidates, never eclipse a large 5 GHz gap.
   * A mandatory BSSID was checked above and is never relaxed. */
  if(j->channel==149 && (strong149<0 || rank>list[strong149].signal))strong149=i;
  if(hint && !memcmp(j->bssid,hint,6))rank+=200;
  if(rank>score){best=i;score=rank;}
 }
 if(strong149>=0 && best>=0 && list[best].join.channel==149 &&
    list[strong149].signal>list[best].signal+8)return strong149;
 return best;
}

/* Optional alternative AKMs offered by the client are not negotiated.
 * No implicit WPA fallback, and no substitute for a mandatory PMF profile. */
static int kl_psk_offer(const unsigned int *akms,int count,const unsigned char *rsn)
{
 int i;
 if(!akms || count<1 || count>16)return 0;
 if(rsn && (rsn[1]<18 || rsn[1]==19 || memcmp(rsn+2,managed_rsn+2,18) ||
    (rsn[1]>=20 && (rsn[20]&64))))return 0;
 for(i=0;i<count;i++)if(akms[i]==0x000fac02U)return 1;
 return 0;
}
