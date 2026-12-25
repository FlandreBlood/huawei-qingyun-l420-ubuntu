// SPDX-License-Identifier: GPL-2.0
static int check_pair(struct diag *d,u32 header,u32 array,u32 crc)
{
 u8 *b=d->buf+PAYLOAD;
 memset(b,0xa5,4096);
 if (submit_slot(d,READ_10,header,1)) return -EIO;
 if (memcmp(b,"EFI PART",8) || get_unaligned_le32(b+12)!=92 ||
     get_unaligned_le32(b+16)!=crc || get_unaligned_le64(b+24)!=header ||
     get_unaligned_le64(b+40)!=6 || get_unaligned_le64(b+48)!=124692474 ||
     get_unaligned_le64(b+72)!=array || get_unaligned_le32(b+80)!=128 ||
     get_unaligned_le32(b+84)!=128 || get_unaligned_le32(b+88)!=A_CRC)
  return -ESTALE;
 put_unaligned_le32(0,b+16);
 if ((crc32_le(~0U,b,92)^~0U)!=crc) return -EBADMSG;
 memset(b,0xa5,16384);
 if (submit_slot(d,READ_10,array,4)) return -EIO;
 if ((crc32_le(~0U,b,16384)^~0U)!=A_CRC ||
     get_unaligned_le64(b+2*128+40)!=124692223) return -ESTALE;
 return 0;
}
