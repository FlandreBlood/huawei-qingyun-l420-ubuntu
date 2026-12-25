#include "nl.h"
#include "cal_health.h"
static struct kl_calsum kl_summary;
/* SPDX-License-Identifier: GPL-2.0-only */
/* Validate the control stream, do not log identities or frame contents. */
static u32 event_counts[16][32];
static int sta_receive(struct rx_burst *b,const u8 *x,const u8 *msg,unsigned int len)
{
 if(armed && x[0]==5 && x[1]==1 && x[2]==16){
  int ext=msg-(x+3);
  int match=sta_response(air_pair+8,kl_sta_mac,x+3,ext,msg,len);
  if(event_counts[5][1]<2)pr_info("KL-STA rx ext=%d hdr=%u match=%d\n",ext,ext>=55?(x[6]&63):0,match);
  if(armed==6 && kl_qos_channel() && wmm_ready && active_keys[0] && notified &&
     !ended && !ba_pending && kl_ba_decline(ba_frame,air_pair+8,kl_sta_mac,x+3,ext,msg,len)==9){
   ba_requests++;
   ba_pending=true;
  }
  if(match==1){
   WRITE_ONCE(linked_beacons,linked_beacons+1);
   if(linked_beacons==2)pr_info("KL-STA target beacons=2\n");
  }
  if((match==4 || match==5) && armed==5 && !assoc_result){
   if(wmm_trial || kl_ac()){
    unsigned int frame=get_unaligned_le16(x+7);
    int body=kl_mgmt_size(frame,x[6]&63,len);
    pr_info("KL-WMM RX frame=%u hcc=%u body=%d\n",frame,len,body);
    if(body<0)return 0;
    len=body;
   }
   if(len>=6 && len-6<=sizeof(assoc_ies)){
    assoc_len=len-6;memcpy(assoc_ies,msg+6,assoc_len);
   }
   sta_id=get_unaligned_le16(msg+4)&0x3fff;
   WRITE_ONCE(assoc_result,match);
   pr_info("KL-STA assoc status=%u aid_valid=%u\n",get_unaligned_le16(msg+2),!!sta_id && sta_id<=2007);
  }
  if(armed>=5 && ext>=55 && (x[22]==0xc0 || x[22]==0xa0) && len>=2 &&
     ether_addr_equal(x+32,air_pair+8) && ether_addr_equal(x+26,kl_sta_mac))
  {
   WRITE_ONCE(ended,true);
   pr_info("KL-STA link ended reason=%u\n",get_unaligned_le16(msg));
  }
  if((match==2 || match==3) && armed==3 && !auth_reply){
   WRITE_ONCE(auth_reply,match);
   pr_info("KL-STA auth seq=2 status=%u\n",get_unaligned_le16(msg+4));
  }
 }
 if(armed>=5 && x[0]==6 && !x[1] && x[2]==16)kl_indicate(x,msg,len);
 if(armed>=5 && x[0]!=5 && x[0]!=4 && x[2]==16){
  static const u8 snap_eap[]={0xaa,0xaa,3,0,0,0,0x88,0x8e};
  int ext=msg-(x+3);
  bool snap=len>=12 && !memcmp(msg,snap_eap,8);
  if(snap)WRITE_ONCE(pae_rx,pae_rx+1);
  if(x[0]<16 && x[1]<32 && event_counts[x[0]][x[1]]<3)
   pr_info("KL-STA payload event=%u ext=%d hdr=%u data=%u pae=%u len=%u\n",x[0],ext,ext>=55?(x[6]&63):0,ext>=55?((x[22]&12)==8):0,snap,len);
 }
 if(armed && x[0]<16 && x[1]<32){
  u32 n=++event_counts[x[0]][x[1]];if(n<3 || !(n%100))pr_info("KL-POST event=%u sub=%u vap=%u len=%u count=%u\n",x[0],x[1],x[2]>>4,len,n);
 }
 if(x[0]==13 && x[1]==2 && !x[2]){
  int part;
  if(len!=1560)return -EPROTO;
  part=cal_step(b->cal_count,get_unaligned_le32(msg),len-4);
  if(part<0 || kl_cal_part(&kl_summary,msg+4,b->cal_count%15,part))return -EPROTO;
  if(b->cal_count%15==14)
   pr_info("KL-CHECK chain=%u fem=%x last_fail=%u invalid=%u rx5=%04x iq5=%04x iq20=%03x\n",
       b->cal_count/15,kl_summary.fem,kl_summary.fail,kl_summary.invalid,
       kl_summary.rx5,kl_summary.iq5,kl_summary.iq20);
  if(memchr_inv(msg+4,0,part))b->nonzero_chains|=BIT(b->cal_count/15);
  b->cal_count++;
  b->cal_bytes+=part;
  if(b->cal_count%15==0)
   pr_info("KL-CALI fragments=%u effective=%u\n",b->cal_count,b->cal_bytes);
 }
 if(x[0]==5 && x[1]==3 && x[2]==16 && len>=36){
  b->beacons++;
  if(x[0]==5 && x[1]==3 && ks.phy)kl_accept_bss(x,msg,len);
 }
 if(x[0]==5 && x[1]==4 && x[2]==16 && len==16){
  pr_info("KL-STA completion_candidate status=%u\n",msg[0]);
  if(!msg[0]){b->complete++;ks.done++;}
 }
 return 0;
}
