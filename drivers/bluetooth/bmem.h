/* SPDX-License-Identifier: GPL-2.0-only */
#define B_ITCM 1090628
#define B_DTCM 892960
struct b_image {
 const char *file,*digest;
 u32 len,skip;
 struct ib region;
 void *data;
 struct b_link *link;
};
static struct b_image imgs[]={
 {"/vendor/firmware/hi1105/pilot/VECTORS.bin",
  "8504140c672fa948f5d58914bf77cf1756517df9c865daed39f2ca57c32fab54",
  B_ITCM,0x40000,{3,0x200000,0x150000,0x80000000}},
 {"/vendor/firmware/hi1105/pilot/RAM_VECTOR.bin",
  "b3d2ede29d0e0ac89d5dac63c64f17a9dfb792c96fd81254478060ab3c446b81",
  B_DTCM,0x6000,{4,0x400000,0x110000,0x80200000}}
};
static void b_unload(void)
{
 int i;
 for(i=0;i<ARRAY_SIZE(imgs);i++){vfree(imgs[i].data);imgs[i].data=NULL;}
}
static int b_load(void)
{
 int i;
 static_assert(0x40000+B_ITCM<=0x150000 && 0x6000+B_DTCM<=0x110000);
 for(i=0;i<ARRAY_SIZE(imgs);i++){
  struct b_image *m=&imgs[i];
  ssize_t n;
  u8 check[32],got[32];
  if(hex2bin(check,m->digest,32))return -EINVAL;
  n=kernel_read_file_from_path_initns(m->file,0,&m->data,m->len,NULL,READING_FIRMWARE);
  if(n!=m->len)return -EBADMSG;
  sha256(m->data,n,got);
  if(memcmp(check,got,32))return -EBADMSG;
 }
 return 0;
}
#include "bundle.h"
