// SPDX-License-Identifier: GPL-2.0-only
/* Validate both headers and all entries before a disk can be published. */
static int check_pair(struct diag *d,u32 header,u32 array,const u8 *id,u8 *first)
{
 static const u8 types[][16]={
  {0x28,0x73,0x2a,0xc1,0x1f,0xf8,0xd2,0x11,0xba,0x4b,0,0xa0,0xc9,0x3e,0xc9,0x3b},
  {0xaf,0x3d,0xc6,0x0f,0x83,0x84,0x72,0x47,0x8e,0x79,0x3d,0x69,0xd8,0x47,0x7d,0xe4}
 };
 static const u32 starts[]={256,131328,393472,31470592,45325312};
 u8 *b=d->buf+PAYLOAD;
 u32 crc=get_unaligned_le32(id+(header==1?2:6));
 u32 ac=get_unaligned_le32(id+10);
 int i,j;

 memset(b,0xa5,4096);
 if (submit_slot(d,READ_10,header,1)) return -EIO;
 if (memcmp(b,"EFI PART",8) || get_unaligned_le32(b+8)!=0x10000 ||
     get_unaligned_le32(b+12)!=92 || get_unaligned_le32(b+20) ||
     get_unaligned_le32(b+16)!=crc || get_unaligned_le64(b+24)!=header ||
     get_unaligned_le64(b+32)!=(header==1?BLOCKS-1:1) ||
     get_unaligned_le64(b+40)!=6 || get_unaligned_le64(b+48)!=BLOCKS-6 ||
     memcmp(b+56,id+14,16) || get_unaligned_le64(b+72)!=array ||
     get_unaligned_le32(b+80)!=128 || get_unaligned_le32(b+84)!=128 ||
     get_unaligned_le32(b+88)!=ac)
  return -ESTALE;
 put_unaligned_le32(0,b+16);
 if ((crc32_le(~0U,b,92)^~0U)!=crc) return -EBADMSG;
 memset(b,0xa5,16384);
 if (submit_slot(d,READ_10,array,4)) return -EIO;
 if ((crc32_le(~0U,b,16384)^~0U)!=ac) return -EBADMSG;
 if (header!=1) return memcmp(first,b,16384) ? -ESTALE : 0;
 memcpy(first,b,16384);
 for (i=0;i<id[1];i++) {
  const u8 *e=b+i*128;
  u32 end=i+1==id[1]?124692224U:starts[i+1];
  if (memcmp(e,types[i!=0],16) || !memchr_inv(e+16,0,16) ||
      get_unaligned_le64(e+32)!=starts[i] || get_unaligned_le64(e+40)!=end-1 ||
      get_unaligned_le64(e+48)) return -ESTALE;
  for (j=0;j<i;j++)
   if (!memcmp(e+16,b+128*j+16,16)) return -ESTALE;
 }
 return memchr_inv(b+i*128,0,16384-i*128)?-ESTALE:0;
}
