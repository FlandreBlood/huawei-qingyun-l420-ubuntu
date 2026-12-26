// SPDX-License-Identifier: GPL-2.0
#include "pair.h"
/* Passed by the installing machine. Never infer a writable range from the
 * first matching filesystem or accept a caller-supplied sector offset. */
static char *profile;
module_param(profile, charp, 0400);
MODULE_PARM_DESC(profile, "v1 local GPT and ext4 identity (hex)");
static bool accept_data;
module_param(accept_data, bool, 0400);

static int verify_volume(struct diag *d)
{
 u8 id[46]; /* version + partition + 3 CRC32 + disk GUID + filesystem UUID */
 u8 *sb=d->buf+PAYLOAD+1024;
 u8 *first;
 int rc;

 if (!accept_data || !profile || strlen(profile)!=2*sizeof(id) ||
     hex2bin(id,profile,sizeof(id)) || id[0]!=1 ||
     (id[1]!=3 && id[1]!=5) || !memchr_inv(id+14,0,16) ||
     !memchr_inv(id+30,0,16))
  return -EPERM;
 first=kmalloc(16384,GFP_KERNEL);
 if (!first) return -ENOMEM;
 rc=check_pair(d,1,2,id,first);
 if (!rc) rc=check_pair(d,BLOCKS-1,BLOCKS-5,id,first);
 kfree(first);
 if (rc) return rc;
 d->start_lba=id[1]==3 ? 393472U : 45325312U;
 d->nblocks=124692224U-d->start_lba;
 rc=submit_slot(d,READ_10,START_LBA,1);
 if (rc) return rc;
 if (get_unaligned_le16(sb+56)!=0xef53 || get_unaligned_le32(sb+24)!=2 ||
     memcmp(sb+104,id+30,16)) return -ENODEV;
 if (get_unaligned_le32(sb+4)!=EXPOSED || get_unaligned_le32(sb+0x150)) return -ERANGE;
 return submit_slot(d,SYNCHRONIZE_CACHE,0,0);
}
static void flush_final(struct diag *d)
{
 if (d->failed || submit_slot(d,SYNCHRONIZE_CACHE,0,0)) {
  d->failed=true;
  dev_err(d->dev,"KLVV DATA final flush unavailable\n");
 } else {
  dev_info(d->dev,"KLVV DATA synced reads=%lu writes=%lu flushes=%lu faults=%lu\n",
   reads,writes,flushes,faults);
 }
}
