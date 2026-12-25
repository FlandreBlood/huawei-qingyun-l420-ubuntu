/* SPDX-License-Identifier: GPL-2.0-only */
/* Each FIFO covers an ordered prefix of the posted buffers.
 * Addresses must be the exact first IOVA of each channel, never inferred
 * from the device's cursor alone. Two descriptors per packet. */
static int batch_count(unsigned int a,unsigned int b,unsigned int prior)
{
 if(prior>=32 || (a|b)&1 || a>64 || b>64 || !(a|b) ||
    (a+b)/2>32-prior)return -1;
 return (a+b)/2;
}
static int envelope(const unsigned char *p,unsigned int size)
{
 unsigned int n,padding;
 if(size<64 || (p[0]>>4)>5 || p[2]>59)return -1;
 n=(p[3]>>4)+(p[4]<<4);
 padding=(p[3]>>2)&3;
 if(n+padding>size-64)return -1;
 return (int)n;
}
/* PCIE host2device_tx_doorbell_intr_status bit 5 is observed briefly
 * after the host rings it. Bits 7 and 8 are the device HW EDMA TX and RX status.
 * Clear only host bits 2 and 3, and wait for the endpoint to clear its own. Don't treat it as idle. */
static int data_status(unsigned int st){return !(st&~0x1acU);}
/* Only retired, freshly consumed pages may be reused. The FW reports 15 + 15
 * pages together. All 32 may complete before a page is reposted. */
static int capacity(unsigned int rx,unsigned int valid)
{
 return rx>=valid && rx-valid<=32 && rx<=0x00ffffff;
}
static int notice(const unsigned char *p,unsigned int len)
{
 int n=envelope(p,len);
 const unsigned char *x,*msg;
 if(n<0)return -1;
 if(p[0]==0x10)return n; /* opaque diagnostic */
 if(p[0]!=0 || p[2]>56)return -1;
 x=p+5+p[2];
 if(x[0]!=4 || x[1]!=4 || x[2] || n<4)return -1;
 msg=p+64+((p[3]>>2)&3);
 if((msg[2]+((unsigned int)msg[3]<<8))!=(unsigned int)n-4)return -1;
 return n;
}
