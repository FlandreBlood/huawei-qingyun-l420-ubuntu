/* SPDX-License-Identifier: GPL-2.0-only */
/* B-only firmware. No firmware RAM writes once the BCPU starts. */
#include "serial4.h"
#include "start.h"
#include "ini_bt.h"
#define INI_START (0x8023f800-0x80206000+640)
static const u32 dcxo[14]={
 0,(u32)-262144,0,0x68db8b,0x1d0000,0,0,1,
 0x03a103a0,0x03a303a2,0x03aa03a4,0x03ad03ac,0x000103ae,0xa0a0a0a0
};
struct piece {
 struct ib *r;
 u32 *data;
 u32 size,skip,clock;
 u32 *before;
 void __iomem *base;
 u32 copied;
};
static int bundle_ok(struct b_link *l,struct piece *m)
{
 return b_wait(l) && (!m->r || ib_ok(l->h,m->r));
}
static u32 expected_at(struct piece *m,unsigned i)
{
 if(m->clock && 4*i>=m->clock && 4*i<m->clock+sizeof(dcxo))
  return dcxo[i-m->clock/4];
 if(m->clock==0x397c0 && 4*i>=INI_START && 4*i<INI_START+sizeof(ini_bt))
  return ini_bt[i-INI_START/4];
 return m->data[i];
}
static int bundle_read(struct b_link *l,struct piece *m,bool snapshot,bool active)
{
 unsigned int i;
 for(i=0;i<m->size/4;i++){
  u32 v;
  if(!(i&255) && !bundle_ok(l,m))return -ENOLINK;
  v=readl(m->base+4*i);
  if(snapshot)m->before[i]=v;
  else if(v!=(active?expected_at(m,i):m->before[i]))return -EIO;
 }
 return bundle_ok(l,m)?0:-EIO;
}
static int bundle_restore(struct b_link *l,struct piece *m)
{
 unsigned i,retry;
 if(!m->copied)return -EINVAL;
 for(retry=0;retry<2;retry++){
  for(i=0;i<m->copied;i++){
   if(!(i&255) && !bundle_ok(l,m))return -ENOLINK;
   writel(m->before[i],m->base+4*i);
  }
  if(!bundle_read(l,m,false,false))return 0;
 }
 return -EIO;
}
static int b_work(struct b_link *l)
{
 struct ib d={1,0xc0000,0x2000,0x40040000};
 bool uart_started=false,launched=false;
 struct piece set[]={
  {&imgs[0].region,imgs[0].data,B_ITCM,0x40000,0},
  {&imgs[1].region,imgs[1].data,B_DTCM,0x6000,0x397c0},
 };
 int rc=0,i,j,done=0;
 unsigned total=0,clocks=0,restored=0;
 struct piece *m;
 static_assert(sizeof(dcxo)==56 && sizeof(u32)==4);
 static_assert(INI_START+sizeof(ini_bt)<=B_DTCM && sizeof(ini_bt)==512);
 if(!imgs[1].data || memchr_inv((u8 *)imgs[1].data+INI_START-640,0,2048))return -EBADMSG;
 for(i=0;i<2;i++){
  m=&set[i];
  if(stage_len==4096){m->size=4096;m->clock=0;}
  if(!m->data || m->size%4 || m->skip+m->size>(m->r?m->r->bytes:0xc0000) ||
     (m->clock && (m->clock+sizeof(dcxo)>m->size ||
       memchr_inv((u8 *)m->data+m->clock,0,sizeof(dcxo))))){rc=-EINVAL;goto out;}
  m->base=l->h->itcm+(m->r?m->r->offset:0)+m->skip;
  m->before=vmalloc(m->size);
  if(!m->before){rc=-ENOMEM;goto out;}
  if(m->r && (rc=ib_on(l->h,m->r)))goto out;
  if((rc=bundle_read(l,m,true,false)))goto out;
 }
 if(!b_wait(l) || stage_len!=524136 || (rc=ib_on(l->h,&d))){rc=-EIO;goto out;}
 uart_started=true;
 rc=serial4_begin(&uart);
 if(rc){pr_info("KL-PL011 open rc=%d\n",rc);goto out;}
 if(fire_bt){
  if(!b_wait(l) || readw(l->p+0x1850)){rc=-EBUSY;goto out;}
  writew(0x40,l->p+0x2204);readw(l->p+0xe04);
 }
 /* Refuse changing RAM. All mappings must exist before this second pass. */
 for(i=0;i<2;i++)if((rc=bundle_read(l,&set[i],false,false)))goto out;
 for(i=0;i<2;i++){
  m=&set[i];
  for(j=0;j<m->size/4;j++){
   if(!(j&255) && !bundle_ok(l,m)){rc=-ENOLINK;goto out;}
   writel(m->data[j],m->base+4*j);
   m->copied++;
  }
  if(m->clock){
   if(!bundle_ok(l,m)){rc=-ENOLINK;goto out;}
   for(j=0;j<ARRAY_SIZE(dcxo);j++)writel(dcxo[j],m->base+m->clock+4*j);
   if(m->clock==0x397c0){
    if(!bundle_ok(l,m)){rc=-ENOLINK;goto out;}
    for(j=0;j<ARRAY_SIZE(ini_bt);j++)writel(ini_bt[j],m->base+INI_START+4*j);
   }
   clocks++;
  }
  total+=m->size;
 }
 for(i=0;i<2;i++)if((rc=bundle_read(l,&set[i],false,true)))goto out;
 if(clocks==1)pr_info("KL-BTCFG verified=512 offset=640 self_calibration=untouched wait=1\n");
 pr_info("KL-SET live=2 bytes=%u dcxo=%u wait=1 BME=0\n",total,clocks);
 if(!ib_ok(l->h,&d) || !b_wait(l)){rc=-ENOLINK;goto out;}
 pr_info("KL-BREG history=%x buck=%x ctrl=%x/%x wait=%x\n",readw(l->p+0x2204),readw(l->p+0x1850),readw(l->h->itcm+0xc0020),readw(l->h->itcm+0xc1040),readw(l->p+0xe04));
 if(fire_bt)rc=b_release(l,&d,&launched);
out:
 if(!bt_live && uart_started && serial4_end(&uart))rc=-EIO;
 if(d.n && ib_off(l->h,&d))rc=-EIO;
 for(i=1;i>=0;i--){
  m=&set[i];
  if(m->copied && !launched){
   if(bundle_restore(l,m))rc=-EIO;
   else{done++;restored+=m->copied*4;}
  }
 }
 for(i=1;i>=0;i--){
  m=&set[i];
  if(m->r && m->r->n && ib_off(l->h,m->r))rc=-EIO;
  if(m->before){memzero_explicit(m->before,m->size);vfree(m->before);}
 }
 pr_info("KL-SET restore=%d bytes=%u rc=%d\n",done,restored,rc);
 return rc;
}
