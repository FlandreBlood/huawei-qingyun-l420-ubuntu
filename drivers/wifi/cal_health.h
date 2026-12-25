/* SPDX-License-Identifier: GPL-2.0-only */
/* HI1105_SINGLE_CHAN_CALI_DATA_BUF_LEN = 22976. The first four bytes
 * (dog_tag) are host-only. Record status and presence, never coefficients.
 * 2203 and 2403 wal_atcmsrv_ioctl_get_fem_pa_status: 0x4000 + 4688.
 * Other offsets derived from the matching 22976-byte Hi1105 structure. */
struct kl_calsum {
 unsigned int fem,fail,invalid,rx5,iq5,iq20;
};
static int kl_cal_part(struct kl_calsum *s,const unsigned char *v,unsigned int index,unsigned int len)
{
 unsigned int i,start=index*1556U;
 if(!s || !v || index>=15 || len!=(index==14?1188:1556))return -1;
 if(!index)memset(s,0,sizeof(*s));
 for(i=0;i<len;i++){
  unsigned int off=start+i+4;
  if(!v[i])continue;
  if(off>=1720 && off<13048){
   unsigned int a=off-1720,k=a/708;
   if(a%708<32)s->rx5|=1U<<k;
   if(a%708>=492)s->iq5|=1U<<k;
  }
  if(off>=13048 && off<15208)s->iq20|=1U<<((off-13048)/216);
  if(off>=21072 && off<21076)s->fem|=(unsigned int)v[i]<<(8*(off-21072));
  if(off==22752)s->fail=v[i];
  if(off==22972)s->invalid=v[i];
 }
 return 0;
}
