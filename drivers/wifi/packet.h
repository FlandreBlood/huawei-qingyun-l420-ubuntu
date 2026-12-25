/* SPDX-License-Identifier: GPL-2.0-only */
/* OEM hcc_tx_rebuild_netbuf: 5 byte packed header, no extension, 59 pad.
 * Only local HCC transfer tests. No 802.11 command or network data. */
#define TEST_LEN 28
#define LOOP_LEN 64
static unsigned int bufsize(unsigned int j)
{
 return j==1?LOOP_LEN:TEST_LEN;
}
static void make_packet(unsigned char *p,unsigned int j)
{
 unsigned int i;
 p[0]=(j==1?0x21:0x20);p[1]=1+j;p[2]=59;
 p[3]=(bufsize(j)<<4)&255;p[4]=bufsize(j)>>4;
 if(j==1){
  for(i=0;i<LOOP_LEN;i++)p[64+i]=0x49^i;
 }else{
  p[64]=j?3:2;
  p[66]=TEST_LEN;
 }
}
static int check_packet(const unsigned char *p,unsigned int bytes)
{
 unsigned int n;
 if(bytes<64 || p[2]>59 || (p[3]&0xf))return -1;
 n=(p[3]>>4)+((unsigned int)p[4]<<4);
 if(n>bytes-64)return -1;
 if(p[0]==0x20 && n==TEST_LEN && p[64]==3 && !p[65] && p[66]==TEST_LEN && !p[67])return 2;
 if(p[0]==0x21 && n==LOOP_LEN){
  unsigned int i;
  for(i=0;i<n;i++)if(p[64+i]!=(0x49^i))return -1;
  return 1;
 }
 return 0;
}
/* DMA cursors are cumulative bytes. Only the RAM offset wraps at 1 KiB.
 * The 32 pages have a separate FIFO index. Keep the command pages apart. */
static unsigned int tx_index(unsigned int tx, unsigned int n)
{
 return tx==0 ? 0 : tx==n+1 ? 2 : 1;
}
static unsigned int tx_offset(unsigned int tx){return (tx*16)&1023;}
static unsigned int rx_offset(unsigned int wr){return wr&1023;}
static unsigned int rx_index(unsigned int rx){return rx%32;}
static unsigned int last_rx(unsigned int i,unsigned int rx)
{
 return i+((rx-1-i)/32)*32;
}
static unsigned int salt(unsigned int seq,unsigned int i)
{
 return (seq>>((i&1)*8))&255;
}
static void encode(unsigned char *p,unsigned int tx,unsigned int n)
{
 unsigned int i,k=tx_index(tx,n);
 for(i=0;i<128;i++)p[i]=0;
 make_packet(p,k);
 p[1]=(tx+1+initial)&255;
 if(k==1) for(i=0;i<LOOP_LEN;i++)p[64+i]^=salt(tx-1,i);
}
static int decode_one(const unsigned char *p,unsigned int len,unsigned int rx,unsigned int n)
{
 unsigned char copy[128];
 unsigned int i;
 if(len<sizeof(copy)||rx>n)return -1;
 for(i=0;i<128;i++)copy[i]=p[i];
 if(rx<n)for(i=0;i<LOOP_LEN;i++)copy[64+i]^=salt(rx,i);
 if(check_packet(copy,sizeof(copy))!=(rx<n?1:2))return -1;
 return rx<n?1:2;
}
