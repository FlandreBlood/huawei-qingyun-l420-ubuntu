/* SPDX-License-Identifier: GPL-2.0-only */
/* Only the current WPA2-CCMP association. This driver has no RX reorder
 * engine, so decline an immediate-BA request explicitly (status 37).
 * Never install an AMPDU session, and don't negotiate A-MSDU. */
static int kl_ba_decline(unsigned char *p, const unsigned char *ap,
 const unsigned char *sta, const unsigned char *cb, int ext,
 const unsigned char *body, unsigned int len)
{
 const unsigned char *h;
 unsigned char *v=p+64;
 if(ext<55 || ext>58 || (cb[3]&63)!=24 || cb[4]!=33 || cb[5] ||
    (len!=9 && len!=33))return 0;
 h=cb+19;
 if(h[0]!=0xd0 || (h[1]&0xc7) || (h[22]&15) || memcmp(h+4,sta,6) ||
    memcmp(h+10,ap,6) || memcmp(h+16,ap,6) || body[0]!=3 || body[1]!=0 ||
    !(body[3]&2) || (body[3]&32))return 0;
 if(sta_open(p,ap,sta)!=6)return 0;
 p[3]=9<<4;p[13]=33;p[28]=0xd0;
 v[0]=3;v[1]=1;v[2]=body[2];v[3]=37;v[4]=0;
 v[5]=body[3]&0xfe;v[6]=body[4];v[7]=body[5];v[8]=body[6];
 return 9;
}
#ifdef __KERNEL__
static u8 ba_frame[80];
static bool ba_pending;
static unsigned int ba_requests,ba_responses;
static unsigned long ba_last;
module_param(ba_requests,uint,0400);
module_param(ba_responses,uint,0400);
#endif
