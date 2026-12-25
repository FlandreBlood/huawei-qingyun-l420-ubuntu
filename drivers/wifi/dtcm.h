/* SPDX-License-Identifier: GPL-2.0-only */
/* WCPU DTCM 0x20018000..0x2007ffff, IB1. No control registers.
 * Only after the ITCM transaction has been fully undone. */
#define EX_LEN 415696
#define EX_OFFSET 0x2800
static void *dtcm_file;
static int dtcm_load(void)
{
 u8 hash[32],got[32];
 ssize_t n;
 if(hex2bin(hash,"02528f5880d80b6951f8bc1d253984ed566c1c9bb27536d64d8ade88962c0bd8",32)) return -EINVAL;
 n=kernel_read_file_from_path_initns("/vendor/firmware/hi1105/pilot/PLAT_RAM_EXCEPTION.bin",
      0,&dtcm_file,EX_LEN,NULL,READING_FIRMWARE);
 if(n!=EX_LEN)return -EINVAL;
 sha256(dtcm_file,n,got);
 return memcmp(hash,got,32)?-EBADMSG:0;
}
