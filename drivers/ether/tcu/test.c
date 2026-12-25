#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "gate.h"
int main(void)
{
 struct kl_rc0_sample p={0x10293e,0x10293e,0xfc0a,0x4b,0x8028,0x36a019e5,0x816810ec,7,
                          0x10,8,0xea404004,0,0x57100d00,0,0};
 assert(kl_cold(&p));
 _Static_assert(sizeof p==60,"layout");
 for(unsigned int i=0;i<sizeof p*8;i++){
  struct kl_rc0_sample q;
  memcpy(&q,&p,sizeof q);
  ((unsigned char *)&q)[i/8]^=1u<<(i%8);
  assert(!kl_cold(&q));
 }
 for(unsigned int i=0;i<4;i++)for(unsigned int j=0;j<4;j++)
  for(unsigned int k=0;k<4;k++)for(unsigned int r=0;r<2;r++)
   assert(kl_gate_state(0x10293e^(i<<10),0x10293e^(j<<10),0xfc0a^(r<<3),k)==
          (i==j && j==k && k<=1 && !r));
 for(unsigned int i=0;i<65536;i++){assert(kl_quiet(0x102,i,16,16,0)==(i==2));assert(kl_quiet(i,2,16,16,0)==(i==258));}
 assert(!kl_quiet(258,2,48,16,0));assert(!kl_quiet(258,2,16,48,0));assert(!kl_quiet(258,2,16,16,4));
 assert(kl_ids(0x080e7e0f,0x0e730518,0x100072,0,0));assert(!kl_ids(0x080e7e0f,0x0e730518,0x100072,1,0));
 puts("PASS KLVV RC0 idle, 480 single-bit changes, gate/restore states");
}
