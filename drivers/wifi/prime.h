/* SPDX-License-Identifier: GPL-2.0-only */
/* KLVV 1105. Explicit wire numbers, never dereference a device pointer. */
#include "boardcn.h"
#include "matrix.h"
#include "../matrix/klvv_matrix.h"
static int kal_frame(unsigned char *p,unsigned int i,const unsigned char *pa)
{
 const unsigned char *src;
 unsigned int id,n,j;
 if(i>=54 || !p)return -1;
 for(j=0;j<1560;j++)p[j]=0;
 if(i<2)return hcc_ini(p,i);
 if(i==2)return hmac_board(p);
 if(i>=8 && i<51){
  struct klvv_chunk chunk;
  unsigned int k=parts[i-8][0];
  if(k>=23 || klvv_encode_matrix(p,1560,mt[k].ptr,mt[k].size,k,parts[i-8][1],i+1,&chunk))
   return -1;
  return chunk.payload;
 }
#define KLCN(x) do {src=klcn_##x;n=sizeof(klcn_##x);id=x;} while(0)
 switch(i){
 case 3:KLCN(503);break;
 case 4:KLCN(2009);break;
 case 5:KLCN(247);break;
 case 6:KLCN(606);break;
 case 7:KLCN(607);break;
 case 51:case 52:
  if(!pa)return -1;
  id=605;src=pa+272*(i-51);n=272;
  if(src[270]!=i-51 || src[271])return -1;
  break;
 case 53:KLCN(608);break;
 default:return -1;
 }
#undef KLCN
 p[1]=i+1;p[2]=56;p[3]=((n+4)<<4)&255;p[4]=(n+4)>>4;
 p[61]=1;p[62]=2;p[64]=id&255;p[65]=id>>8;p[66]=n&255;p[67]=n>>8;
 for(j=0;j<n;j++)p[68+j]=src[j];
 return n+4;
}
