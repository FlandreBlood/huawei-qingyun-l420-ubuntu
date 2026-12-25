// SPDX-License-Identifier: GPL-2.0
#include "newids.h"
#include "pair.h"
/* Ubuntu p3 only. Never expose the whole UFS or the EFI, boot or GPT sectors. */
static bool accept_data;
module_param(accept_data,bool,0400);
static int verify_volume(struct diag *d)
{
 static const u8 uuid[16] = L420_ROOT_UUID;
 u8 *sb=d->buf+PAYLOAD+1024;
 int rc;
 if (!accept_data || START_LBA!=393472U || START_LBA+EXPOSED!=124692224U) return -EPERM;
 if (check_pair(d,1,2,P_CRC)||check_pair(d,BLOCKS-1,BLOCKS-5,B_CRC)) return -ESTALE;
 if (get_unaligned_le64(d->buf+PAYLOAD+2*128+32)!=START_LBA) return -ESTALE;
 rc=submit_slot(d,READ_10,START_LBA,1);
 if (rc) return rc;
 if (get_unaligned_le16(sb+56)!=0xef53 || get_unaligned_le32(sb+24)!=2 ||
     memcmp(sb+104,uuid,16)) return -ENODEV;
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
