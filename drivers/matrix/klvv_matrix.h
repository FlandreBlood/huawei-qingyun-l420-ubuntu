/* SPDX-License-Identifier: GPL-2.0-only */
/* KLVV-only matrix HCC encoder. FRW headers are NOT a global renumbering.
 * Port enum value 24 is already used; keep this adapter matrix-specific.
 * No I/O or DMA. Caller must verify board, firmware, matrix digests,
 * sequence number and queue before use. Disabled for the live driver. */
#ifndef KLVV_MATRIX_H
#define KLVV_MATRIX_H
struct klvv_chunk {
 unsigned short payload, padded, remaining;
};
static int klvv_encode_matrix(unsigned char *p,unsigned int cap,
 const unsigned char *table,unsigned int size,unsigned int index,
 unsigned int offset,unsigned int seq,struct klvv_chunk *out)
{
 static const unsigned short sizes[]={
  896,1792,896,1792,1792,3584,1792,3584,1792,3584,3584,7168,2048,2048,
  2048,66,130,258,514,34,34,66,130
 };
 unsigned int n,padded,i;
 if(!p || !table || !out || index>=sizeof(sizes)/sizeof(sizes[0]) ||
    size!=sizes[index] || offset>=size || offset%1496 || seq>255)return -1;
 n=size-offset;if(n>1496)n=1496;
 padded=(n+3)&~3U;
 if(cap<64+padded)return -1;
 for(i=0;i<64+padded;i++)p[i]=0;
 p[1]=seq;p[2]=56;p[3]=(n<<4)&255;p[4]=n>>4;
 p[61]=7;p[62]=24;p[63]=0;
 for(i=0;i<n;i++)p[64+i]=table[offset+i];
 out->payload=n;out->padded=padded;out->remaining=size-offset;
 return 0;
}
#endif
