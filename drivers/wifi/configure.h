/* SPDX-License-Identifier: GPL-2.0-only */
/* Single producer for HI1105 HCC TX. Poll both FIFOs until requested shutdown.
 * Return a TX page to CPU ownership only after consuming its descriptor. */
#include "ini.h"
#include "prime.h"
#include "report.h"
struct air_link {
 struct wi *w;
 void __iomem *r,*slot;
};
static int air_send(struct air_link *l,int index,const unsigned char *frame,unsigned int len)
{
 struct wi *w=l->w;
 struct rx_burst *b=w->h->burst;
 void __iomem *q=l->r+32;
 unsigned int i=b->tx,j;
 dma_addr_t a=le64_to_cpu(b->shadow[KL_RX_N]);
 u32 d[4]={0,0x4321,lower_32_bits(a),0};
 void __iomem *item=l->slot+tx_offset(i);
 unsigned char *p=b->page[KL_RX_N];
 int n,rc;
 if(i>=0x00ffffff || !moving(w) || readl(q+8)!=i*16 || readl(q+12)!=i*16 ||
    readl(q+24)!=0x20038728 || readl(q+16)!=1024)return -EIO;
 dma_sync_single_for_cpu(b->dev,a,PAGE_SIZE,DMA_TO_DEVICE);
 memset(p,0,PAGE_SIZE);
 if(frame && len<=1508 && len){
  memcpy(p,frame,64+len);n=len;
 }else if(!frame && index>=0 && index<=58){
  n=index<54?kal_frame(p,index,kl_pa_pair):station_frame(p,index,kl_sta_mac,ks.mask);
  if(index==58 && ks.background && (n!=536 || armed!=6 ||
      kl_background(p+64,n)))n=-1;
  if(index==58 && ac149 && !ks.probe && !ks.background &&
     ks.mask==BIT(13) && (n!=536 || kl_listen149(p+64,ks.mask,ks.survey80 && kl_wide149_ok())))n=-1;
  if(index==58 && ks.probe && (n!=536 || armed || ks.background ||
      kl_direct149(p+64,ks.mask,ks.probe_mac,ks.probe_id,ks.probe_size,
                   kl_allow149(&ks.channels[13]))))n=-1;
 }else n=-1;
 p[1]=(i+1)&255;
 dma_sync_single_for_device(b->dev,a,PAGE_SIZE,DMA_TO_DEVICE);
 if(n<=0 || n>1508)return -EINVAL;
 d[0]=ALIGN(n,4);
 for(j=0;j<4;j++)writel(d[j],item+4*j);
 if(!moving(w))return -ENOLINK;
 for(j=0;j<4;j++)if(readl(item+4*j)!=d[j])return -EIO;
 b->limit=i+1;dma_wmb();
 writel(16*(i+1),q+12);
 if(readl(q+12)!=16*(i+1))return -EIO;
 writel(BIT(5),w->pci+0x2d4);
 rc=service_data(w,i+1,0);
 if(!moving(w))return -ENOLINK;
 return rc?rc:readl(q+8)==16*(i+1)?0:-EPROTO;
}
#include "stock_scan.h"
#include "submit.h"
static int stock_before_scan(struct air_link *l)
{
 u8 start[24];
 int rc=kl_set_state(l,4);
 unsigned int flag;
 if(rc || stock_scan==1)return rc;
 for(flag=0;flag<2;flag++){
  if(stock_rate(start,sizeof(start),flag))return -EINVAL;
  rc=sta_cfg(l,101,start,sizeof(start));
  if(rc)return rc;
 }
 return 0;
}
static int air_loop(struct air_link *l)
{
 struct wi *w=l->w;
 struct rx_burst *b=w->h->burst;
 int rc,i;
 unsigned int quiet=0,retries=0,assoc_retries=0,queried=0,epoch=0;
 unsigned long next_stat=0,bg_deadline=0;
 bool bg_busy=false;
 unsigned long next_attempt=0,next_assoc=0,settled=0;
 if(!stock_ok(sta_channel,stock_scan,join_rates,start2g,vap5))return -EINVAL;
 for(i=0;i<58;i++){
  if(i==54){
   rc=reports(w,l->r,54);
   if(rc || !b->ready_again || b->cal_count!=30 || b->cal_bytes!=45944 || b->nonzero_chains!=3)return rc?:-ENODATA;
  }
  if(i==57 && stock_scan){
   rc=stock_before_scan(l);
   if(rc)return rc;
   pr_info("KL-VAP pre-scan sync=%u chan=%u\n",stock_scan,sta_channel);
   if(stock_scan==2)continue;
  }
  rc=air_send(l,i,NULL,0);
  if(rc)return rc;
  if(i>=54)msleep(20);else if(i<8)msleep(8);else usleep_range(300,500);
 }
 pr_info("KL-AIR ready tx=%u cal=%u bytes=%u\n",b->tx,b->cal_count,b->cal_bytes);
 if(chain_mode){
  u8 cmd[5];
  if(kl_chain_cmd(chain_mode,cmd) || READ_ONCE(stop_air))return -EINVAL;
  rc=sta_cfg(l,402,cmd,sizeof(cmd));
  pr_info("KL-POLICY m2s command=%u rc=%d\n",chain_mode,rc);
  if(rc)return rc;
  msleep(120);
 }
 if(kl_policy_action(READ_ONCE(awake),forced_active,0,READ_ONCE(stop_air))){
  rc=kl_pm_active(l);if(rc)return rc;
 }
 WRITE_ONCE(air_state,1);
 for(;;){
  rc=service_data(w,b->tx,0);
  if(rc || !moving(w))return rc?:-ENOLINK;
  rc=kl_reap(w,l->r);if(rc)return rc;
  if(READ_ONCE(stop_air))break;
  if(READ_ONCE(ended) || (READ_ONCE(pending_join) && time_after(jiffies,expiry))){
   kl_link_off(WLAN_REASON_UNSPECIFIED);break;
  }
  if(smp_load_acquire(&join_air) && !armed && READ_ONCE(choices)==1){
   rc=kl_select(l);if(rc)return rc;
   settled=jiffies+msecs_to_jiffies(180);
  }
  if(armed==2 && READ_ONCE(station_air) &&
     (linked_beacons>=(high_band()?1:2) || (time_after_eq(jiffies,settled) && fresh_5ghz_result()))){
   pr_info("KL-STA start received=%u scan_fresh=%d\n",linked_beacons,fresh_5ghz_result());
   rc=sta_begin(l);if(rc)return rc;
   next_attempt=jiffies+msecs_to_jiffies(450);
  }
  if(armed==3 && !auth_reply && pending_join && retries<3 &&
     time_after_eq(jiffies,next_attempt)){
   u8 retry[144];
   if(!kl_channel_allowed() || !sta_pair_ok(air_pair) ||
      sta_open(retry,air_pair+8,kl_sta_mac)!=6)return -EPERM;
   rc=air_send(l,-1,retry,6);
   memzero_explicit(retry,sizeof(retry));
   if(rc)return rc;
   pr_info("KL-STA awaiting open response retry=%u\n",++retries);
   next_attempt=jiffies+msecs_to_jiffies(450);
  }
  if(armed==3 && auth_reply==2){
   rc=kl_set_state(l,10);if(rc)return rc;
   WRITE_ONCE(armed,4);
   rc=sta_request(l);if(rc)return rc;
   next_assoc=jiffies+msecs_to_jiffies(300);
  }
  if(stock_retry(stock_scan,sta_channel,armed,READ_ONCE(assoc_result),assoc_retries,
         READ_ONCE(pending_join) && !READ_ONCE(ended) && !READ_ONCE(stop_air)) &&
     time_before(jiffies,expiry) && time_after_eq(jiffies,next_assoc)){
   if(!kl_channel_allowed() || !sta_pair_ok(air_pair))return -EPERM;
   rc=kl_set_state(l,10);if(rc)return rc;
   if(READ_ONCE(stop_air) || READ_ONCE(ended) || !READ_ONCE(pending_join) ||
      READ_ONCE(assoc_result) || time_after_eq(jiffies,expiry))continue;
   pr_info("KL-STA assoc retry=%u\n",++assoc_retries);
   rc=sta_request(l);if(rc)return rc;
   next_assoc=jiffies+msecs_to_jiffies(300);
  }
  if(armed==5 && assoc_result==4){
   rc=sta_ready(l);if(rc)return rc;
   if(READ_ONCE(pending_join) && !ended){
    WRITE_ONCE(notified,true);WRITE_ONCE(pending_join,false);
    cfg80211_connect_result(ks.nd,air_pair+8,managed_rsn,sizeof(managed_rsn),
                  assoc_ies,assoc_len,WLAN_STATUS_SUCCESS,GFP_KERNEL);
    netif_carrier_on(ks.nd);netif_wake_queue(ks.nd);
    pr_info("KL-MANAGED carrier=1\n");
   }
  }
  if(ba_pending && armed==6 && notified && !ended && active_keys[0] &&
     (!ba_responses || time_after_eq(jiffies,ba_last+msecs_to_jiffies(30)))){
   ba_pending=false;
   if(!kl_channel_allowed() || !kl_qos_channel() || !sta_pair_ok(air_pair))return -EPERM;
   rc=air_send(l,-1,ba_frame,9);
   if(rc)return rc;
   ba_last=jiffies;
   if(++ba_responses<=3)pr_info("KL-WMM ADDBA declined status=37 tid=%u\n",(ba_frame[69]>>2)&15);
  }
  if(bg_busy && (ks.done || time_after(jiffies,bg_deadline))){
   bg_busy=false;
   if(ks.done!=1)WRITE_ONCE(ks.bg_failed,true);
   pr_info("KL-DESK background done=%u reports=%u\n",ks.done,ks.accepted);
   kl_scan_end(ks.done==1?0:-ETIMEDOUT,false);
   ks.received=ks.accepted=ks.done=0;
   memset(ks.reason,0,sizeof(ks.reason));
  }
  if(kl_ac() && armed==6 && notified && !ended && active_keys[0] &&
     !bg_busy && skb_queue_empty(&kl_out)){
   unsigned int limit=READ_ONCE(txbw);
   if(limit<3 && limit!=txbw_applied && kl_channel_allowed()){
    if(kl_txcap(tx_info,sizeof(tx_info),limit))return -EINVAL;
    rc=sta_cfg(l,2001,tx_info,sizeof(tx_info));
    if(rc)return rc;
    WRITE_ONCE(txbw_applied,limit);
    pr_info("KL-TX149 2001 cap=2 algorithm=%u updated\n",limit);
   }
  }
  if(armed==6 && notified && !skb_queue_empty(&kl_out)){
   if(!kl_channel_allowed())return -EPERM;
   rc=kl_flush_one(l);if(rc)return rc;
   continue;
  }
  /* As in wal_cfg80211_get_station, serialize behind pending traffic. */
  if(armed==6 && notified && !ended){
   unsigned int req=READ_ONCE(refresh);
   if(req==epoch+1 && req<=4 && queried==count_stats){
    epoch=req;queried=0;next_stat=0;
   }
   if(kl_policy_action(READ_ONCE(awake),forced_active,armed,READ_ONCE(stop_air))){
    rc=kl_pm_active(l);if(rc)return rc;
   }
  }
  if(!bg_busy && armed==6 && notified && !ended && kl_poll_due(queried,count_stats,epoch)){
   if(!next_stat)next_stat=jiffies+msecs_to_jiffies(250);
   if(time_after_eq(jiffies,next_stat)){
    u8 req[7]={1};
    memcpy(req+1,air_pair+8,6);
    rc=sta_cfg(l,483,req,sizeof(req));
    memzero_explicit(req,sizeof(req));
    if(rc)return rc;
    queried++;
    next_stat=jiffies+msecs_to_jiffies(500);
   }
  }
  if(try_wait_for_completion(&ks.trigger)){
   if(ks.background){
    if(bg_busy || armed!=6 || !notified || ended || !active_keys[0]){
     kl_scan_end(-EBUSY,false);continue;
    }
    ks.done=0;
    rc=air_send(l,58,NULL,0);
    if(rc)return rc;
    bg_busy=true;
    bg_deadline=jiffies+5*HZ;
    continue;
   }
   WRITE_ONCE(air_state,2);
   rc=stock_scan?kl_set_state(l,5):0;
   /* A short mixed-band sweep on the OEM firmware often misses 5 GHz.
    * Collect a separate passive pass and retain one cfg80211 scan lifecycle. */
   unsigned int all=ks.mask;
   u32 hi=all & GENMASK(17,13),lo=all & GENMASK(12,0);
   /* The firmware often sees no useful beacons on the first
    * 5 GHz channel of a multi-channel request. Give each allowed
    * primary a separate passive dwell; complete cfg80211 only once. */
   for(u32 part=lo?lo:(hi&-hi);part && !rc;part=hi&-hi){
    if(READ_ONCE(stop_air))break;
    ks.mask=part;hi&=~part;
    ks.done=0;
    rc=air_send(l,58,NULL,0);
    if(!rc)rc=reports(w,l->r,b->tx);
    if(!rc && ks.done!=1)rc=-ETIMEDOUT;
    if(!rc && hi && stock_scan && !READ_ONCE(stop_air)){
     rc=kl_set_state(l,6);
     if(!rc)rc=kl_set_state(l,5);
    }
   }
   ks.mask=all;
   if(rc)return rc;
   if(stock_scan){
    rc=kl_set_state(l,6);
    if(rc)return rc;
   }
   kl_scan_end(0,false);
   ks.received=0;ks.accepted=0;ks.done=0;
   memset(ks.reason,0,sizeof(ks.reason));
   WRITE_ONCE(air_state,1);
  }
  usleep_range(1200,2000);
 }
 WRITE_ONCE(air_state,3);
 /* Return to MAC_VAP_STATE_STA_FAKE_UP before draining. No further
  * submissions from the netdev; keep all DMA mappings until stop_data. */
 if(armed){
  if(!READ_ONCE(ended))kl_link_off(WLAN_REASON_DEAUTH_LEAVING);
  rc=kl_set_state(l,4);if(rc)return rc;
  pr_info("KL-STA quiesce state=4 rx=%u\n",b->rx);
 }
 for(i=0;i<800;i++){
  unsigned int prev=b->rx;
  rc=service_data(w,b->tx,0);
  if(rc || !moving(w))return rc?:-EIO;
  rc=kl_reap(w,l->r);if(rc)return rc;
  quiet=stock_quiet(quiet,prev,b->rx,b->valid,readl(l->r+8),
                    readl(w->pci+0x2ec),readl(w->pci+0x478),w_active());
  if(i>=40 && quiet>=40)return 0;
  usleep_range(500,800);
 }
 return -ETIMEDOUT;
}
static int configure(struct wi *w,void __iomem *r,void __iomem *slot)
{
 struct rx_burst *b=w->h->burst;
 struct air_link l={w,r,slot};
 int rc;
 b->configuring=true;
 rc=air_loop(&l);
 b->base=b->rx;
 return rc;
}
