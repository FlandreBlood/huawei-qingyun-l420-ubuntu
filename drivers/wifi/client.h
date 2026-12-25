/* SPDX-License-Identifier: GPL-2.0-only */
/* Single non-roaming managed station. There is no raw TX interface.
 * HCC uses a 19-byte CB and space for a 36-byte MAC header. */
static int sta_open(unsigned char *p,const unsigned char *ap,const unsigned char *sta)
{
 unsigned char *h=p+28;
 if((ap[0]|sta[0])&1 || !memcmp(ap,sta,6))return -1;
 memset(p,0,72);
 p[2]=1;p[3]=6<<4;p[6]=7;p[8]=16;p[9+4]=30;p[9+9]=1;
 h[0]=0xb0;memcpy(h+4,ap,6);memcpy(h+10,sta,6);memcpy(h+16,ap,6);
 p[66]=1;
 return 6;
}
static int sta_response(const unsigned char *ap,const unsigned char *sta,
 const unsigned char *cb,int ext,const unsigned char *v,unsigned int n)
{
 const unsigned char *h;
 if(ext<55 || ext>58 || (cb[3]&63)!=24)return -1;
 h=cb+19;
 if((h[1]&0x43) || memcmp(h+10,ap,6) || memcmp(h+16,ap,6))return 0;
 if(h[0]==0x80 && n>=12 && (v[10]&19)==17)return 1;
 if(memcmp(h+4,sta,6))return 0;
 if(h[0]==0xb0 && n>=6 && !v[0] && !v[1] && v[2]==2 && !v[3])
  return v[4]||v[5]?3:2;
 if(h[0]==0x10 && n>=6)return v[2]||v[3]?5:4;
 return 0;
}
