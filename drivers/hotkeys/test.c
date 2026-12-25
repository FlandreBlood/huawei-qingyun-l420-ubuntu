#include <assert.h>
#include <stdio.h>
#include "row.h"
int main(void) {
 const int expected[]={224,225,0,113,114,115,248,227,238,171,99,110};
 struct row_state s={0};
 for (unsigned int i=0;i<256;i++) {
  if ((i>=0x3a && i<=0x45)||(i>=0xa5 && i<=0xaf))continue;
  for(int m=0;m<4;m++)
   for(int d=0; d<=1; d++)
    assert(row_event(&s,i,d,m&1,m&2)==ROW_PASS);
 }
 for(int i=0;i<12;i++)
 for(int mode=0;mode<2;mode++)
 for(int mods=0;mods<2;mods++){
  int want=(mode && !mods)?expected[i]:0;
  assert(row_event(&s,i+0x3a,1,mode,mods)==want);
  assert(row_event(&s,i+0x3a,1,!mode,!mods)==want);
  assert(row_event(&s,L420_FN,1,mode,mods)==ROW_TOGGLE);
  assert(row_event(&s,L420_FN,1,mode,mods)==ROW_CONSUME);
  assert(row_event(&s,L420_FN,0,mode,mods)==ROW_CONSUME);
  assert(row_event(&s,i+0x3a,0,!mode,!mods)==want);
  assert(row_event(&s,i+0x3a,0,!mode,!mods)==ROW_PASS);
 }
 for(int i=0;i<2;i++) {
  assert(row_event(&s,0xaf,i,1,0)==ROW_CONSUME);
  for(int j=0;j<9;j++) assert(row_event(&s,0xa5+j,i,0,0)==direct[j]);
 }
 assert(row_event(&s,0x3d,1,0,1)==0);
 assert(row_event(&s,0x3a,1,1,0)==224);
 assert(row_event(&s,0x3d,0,1,0)==0);
 assert(row_event(&s,0x3a,0,0,1)==224);
 puts("PASS both layers, all F keys, modifiers, overlapping press/release, Fn debounce, native controls and passthrough");
}
