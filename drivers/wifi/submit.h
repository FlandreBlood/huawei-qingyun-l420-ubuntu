/* SPDX-License-Identifier: GPL-2.0-only */
static int kl_set_state(struct air_link *l,u8 state)
{
 u8 p[72]={ [2]=56,[3]=0x50,[61]=1,[62]=2,[63]=16,[64]=115,[66]=1,[68]=state };
 return air_send(l,-1,p,5);
}
static bool join_rates;
module_param(join_rates,bool,0400);
static int sta_cfg(struct air_link *,unsigned int,const u8 *,unsigned int);
static int kl_pm_active(struct air_link *l)
{
 const u8 mode=0, host_off[2]={0,0};
 int rc=sta_cfg(l,494,&mode,1);
 if(!rc)rc=sta_cfg(l,232,host_off,2);
 if(!rc)WRITE_ONCE(forced_active,true);
 pr_info("KL-POLICY awake chan=%u rc=%d\n",sta_channel,rc);
 return rc;
}
static unsigned int join_sync;
module_param(join_sync,uint,0400);
MODULE_PARM_DESC(join_sync,"153 only, bit0 second rate refresh, bit1 24-byte legacy opmode sync");
static int kl_select(struct air_link *l)
{
 unsigned int sub;
 int rc=0;
 u8 p[160];
 if(!kl_channel_allowed() || !sta_pair_ok(air_pair))return -EPERM;
 if(READ_ONCE(choices)!=1 || armed)return -EINVAL;
 if(ap_profile && (ap_profile>2 || join_sync!=3 || air_pair[79]!=1))return -EINVAL;
 if(join_sync && (join_sync>3 || sta_channel!=153 || !join_rates || rateplan))return -EINVAL;
 WRITE_ONCE(armed,1);
 if(!high_band() && stock_scan==2){
  const u8 normal[24]={[0]=1,[1]=5};
  rc=sta_cfg(l,101,normal,sizeof(normal));
  if(rc)return rc;
 }
 if(high_band() && join_rates){
  u8 vap[24];
  if(sta_refresh_vap(vap,air_pair))return -EINVAL;
  if(ht20)vap[1]=5;
  if(kl_rf149_apply(vap,NULL,sizeof(vap),rf_selected,rf_selected!=0))return -EINVAL;
  if(kl_ac())vap[1]=6;
  rc=sta_cfg(l,101,vap,sizeof(vap));
  if(!rc && ((join_sync&1) || rf_selected)){
   rc=sta_cfg(l,101,vap,sizeof(vap));
   pr_info("KL-JOIN second=101 channel=%u rc=%d\n",sta_channel,rc);
  }
  pr_info("KL-JOIN event=101 init=0 proto=%u width=%u ch=%u rc=%d\n",vap[1],vap[3],sta_channel,rc);
  if(rc)return rc;
 }
 for(sub=9;sub<=10;sub++){
  int n=join_wire(p,air_pair,sub);
  if(sub==9 && rf_selected){
   if(n!=72 || kl_rf149_apply(NULL,p+64,n,rf_selected,rf_selected!=0))return -EINVAL;
   if(kl_ac()){
    p[64+55]=2; /* VHT without HE */
    p[64+56]|=4; /* HT supported, retaining mandatory legacy rates */
   }
   pr_info("KL-RF149 tune=%u APnss=%u width=%u forty=%u cap=%u client_ac=%u\n",
           rf_selected,p[64+71],p[64+10],p[64+54],p[64+55],ac149);
  }
  if(ht20 && sub==9 && n==72)p[64+56]|=4;
  rc=n<0?-EINVAL:air_send(l,-1,p,n);
  memzero_explicit(p,sizeof(p));
  pr_info("KL-JOIN event=7 sub=%u len=%d consumed=%u rc=%d\n",sub,n,l->w->h->burst->tx,rc);
  if(rc)return rc;
 }
 if(rf_selected){
  const u8 v[24]={[10]=1};
  rc=sta_cfg(l,2012,v,sizeof(v));
  pr_info("KL-RF149 opmode=1 rc=%d\n",rc);
  if(rc)return rc;
 }
 if(join_sync&2){
  u8 v[24];
  if(kl_ap_sync(v,sizeof(v),air_pair,ap_profile))return -EINVAL;
  rc=sta_cfg(l,2012,v,sizeof(v));
  pr_info("KL-JOIN sync=2012 opmode=%u channel=%u rc=%d\n",v[10],sta_channel,rc);
  if(rc)return rc;
 }
 rc=kl_set_state(l,7);
 pr_info("KL-JOIN state=7 cfg=115 rc=%d\n",rc);
 if(!rc)WRITE_ONCE(armed,2);
 return rc;
}
/* cfg80211 already supplied an matching WPA2 candidate.
 * A matching beacon or directed probe response is sufficient to start open-system auth only
 * while very fresh. Never synthesize a beacon, reply, or association. */
static bool fresh_5ghz_result(void)
{
 return high_band() && target_scan_time && time_before(jiffies,target_scan_time+2*HZ)
     && choices==1 && sta_ap_ok(sta_bssid,air_pair+8);
}
static int sta_begin(struct air_link *l)
{
 const u8 *ap=air_pair+8;
 u8 p[144]={ [2]=56,[4]=5,[61]=7,[62]=1,[63]=16,[64]=1 };
 int n,rc;
 if(armed!=2 || (!linked_beacons && !fresh_5ghz_result()) || choices!=1 || !sta_pair_ok(air_pair) ||
    !kl_channel_allowed() ||
    !is_valid_ether_addr(ap) || !is_valid_ether_addr(kl_sta_mac))return -EPERM;
 memcpy(p+66,ap,6);p[64+78]=(u8)signal_db;
 WRITE_ONCE(armed,3);
 rc=air_send(l,-1,p,80);
 pr_info("KL-STA peer=1 vap=1 len=80 rc=%d\n",rc);
 if(rc)return rc;
 usleep_range(2000,3000);
 n=sta_open(p,ap,kl_sta_mac);
 if(n!=6)return -EINVAL;
 rc=air_send(l,-1,p,n);
 if(!rc)rc=kl_set_state(l,8);
 pr_info("KL-STA open seq=1 state=8 rc=%d\n",rc);
 memzero_explicit(p,sizeof(p));
 return rc;
}
static int sta_request(struct air_link *l)
{
 u8 p[192]={};
 int n,rc;
 if(!kl_channel_allowed())return -EPERM;
 n=sta_assoc(p,air_pair+8,kl_sta_mac,air_ssid,ssid_bytes);
 if(n<0)return -EINVAL;
 WRITE_ONCE(armed,5);
 rc=air_send(l,-1,p,n);
 memzero_explicit(p,sizeof(p));
 if(!rc)rc=kl_set_state(l,11);
 pr_info("KL-STA assoc requested state=11 rc=%d\n",rc);
 return rc;
}
static int sta_cfg(struct air_link *l,unsigned int id,const u8 *data,unsigned int n)
{
 u8 p[192]={ [2]=56,[61]=1,[62]=2,[63]=16 };
 int rc;
 if(!n || n>124)return -EINVAL;
 p[3]=(n+4)<<4;p[4]=(n+4)>>4;
 put_unaligned_le16(id,p+64);p[66]=n;memcpy(p+68,data,n);
 rc=air_send(l,-1,p,n+4);
 memzero_explicit(p,sizeof(p));return rc;
}
/* Compare the initial VAP rate profile to the optional 7/2
 * algorithm notification. This flag may only affect the high band. */
static bool init_rates;
module_param(init_rates,bool,0400);
static int sta_ready(struct air_link *l)
{
 u8 rates[124];
 u8 info[16];
 u8 vap[8]={0};
 /* MAC_VAP_STATE_UP -> HMAC notify rate algorithm. No host pointers. */
 u8 alg[144]={[2]=56,[4]=5,[61]=7,[62]=2,[63]=16,[64]=1};
 int rc;
 if(!sta_id || sta_id>2007)return -ERANGE;
 peer_mode(info,rates);
 put_unaligned_le16(sta_id,vap);
 if(ht20){
  const u8 nss[8]={[0]=1,[3]=1};
  if(!kl_wmm_ap(assoc_ies,assoc_len) || !kl_ht_params(rates+68,assoc_ies,assoc_len)){
   pr_info("KL-HT20 rejected missing peer capabilities\n");
   kl_link_off(WLAN_REASON_UNSPECIFIED);
   return 0;
  }
  info[4]=info[5]=info[6]=rates[121]=5;
  /* 2403: algorithm event uses HT at byte 44 incl. 8 byte FRW
   * header, CFG2005 at 128-60=68. Both records must match. */
  memcpy(alg+64+36,rates+68,40);
  rc=sta_cfg(l,524,nss,sizeof(nss));
  if(rc)return rc;
  pr_info("KL-HT20 single-stream ch153 MCS0-7 WMM long GI\n");
 }
 if(kl_ac()){
  const u8 nss[8]={[0]=1,[2]=ac149-1,[3]=1};
  if(kl_ac_peer(assoc_ies,assoc_len,ac149,info,rates,alg+64)){
   pr_info("KL-VHT149 peer rejected missing or incompatible HT/VHT/WMM\n");
   kl_link_off(WLAN_REASON_UNSPECIFIED);
   return 0;
  }
  rc=sta_cfg(l,524,nss,sizeof(nss));
  if(rc)return rc;
  pr_info("KL-VHT149 negotiated profile via assoc, nss=%u 80 MHz long GI MCS0-7\n",ac149);
 }
 if(wmm_trial==2 || kl_ac()){
  /* mac_h2d_usr_cap_stru, 2403: QoS bit, peer 1, no aggregation. */
  const u8 cap[12]={[0]=2,[4]=1};
  unsigned int off=0;
  while(off+2<=assoc_len){
   unsigned int elem=assoc_ies[off],nel=assoc_ies[off+1];
   pr_info("KL-WMM assoc offset=%u id=%u length=%u rem=%u\n",off,elem,nel,assoc_len-off);
   if(nel+2>assoc_len-off)break;
   off+=2+nel;
  }
  if(kl_qos_channel() && kl_wmm_ap(assoc_ies,assoc_len)){
   rc=sta_cfg(l,2007,cap,sizeof(cap));
   if(rc)return rc;
   WRITE_ONCE(wmm_ready,1);
  }else pr_info("KL-WMM no negotiated WMM len=%d, retain legacy\n",assoc_len);
 }
 if(wmm_trial || kl_ac())pr_info("KL-WMM mode=%u negotiated=%u\n",kl_ac()?2:wmm_trial,wmm_ready);
 if(kl_ac()){
  unsigned int limit=READ_ONCE(txbw);
  if(kl_txcap(info,sizeof(info),limit))return -EINVAL;
  memcpy(tx_info,info,sizeof(info));txbw_applied=limit;
  pr_info("KL-TX149 2001 cap=2 algorithm=%u initial\n",limit);
 }
 rc=sta_cfg(l,2001,info,sizeof(info));
 if(!rc)rc=sta_cfg(l,2005,rates,sizeof(rates));
 if(!rc)rc=sta_cfg(l,119,vap,sizeof(vap));
 if(!rc)rc=kl_set_state(l,1);
 put_unaligned_le16(sta_id,alg+72);
 if(!rc && !(init_rates && high_band()))rc=air_send(l,-1,alg,80);
 if(!rc)WRITE_ONCE(armed,6);
 pr_info("KL-STA algorithm notify=%d channel=%u proto=%u rates=%u rc=%d\n",!(init_rates && high_band()),sta_channel,rates[121],rates[108],rc);
 pr_info("KL-STA associated firmware state=1 rc=%d\n",rc);
 return rc;
}
static int kl_flush_one(struct air_link *l)
{
 struct sk_buff *s=skb_dequeue(&kl_out);
 int rc=0;
 if(!s)return 0;
 if(s->cb[0]){
  u8 idx=s->data[0];
  rc=sta_cfg(l,120,s->data,68);
  memzero_explicit(s->data,68);
  if(!rc)WRITE_ONCE(active_keys[idx],true);
  pr_info("KL-MANAGED key pair=%d rc=%d\n",!idx,rc);
  key_rc=rc;complete(&key_sent);
 }else{
  u8 *p=kzalloc(64+1508,GFP_KERNEL);
  int n;
  if(!p || skb_linearize(s)){
   if(kl_ac())kl_q_done(s->len);
   kfree(p);kfree_skb(s);return -ENOMEM;
  }
  n=managed_pack(p,s->data,s->len,air_pair+8,kl_sta_mac,active_keys[0]);
  if(n>0){
   rc=air_send(l,-1,p,n);
   if(p[11]==1)pr_info("KL-MANAGED EAPOL tx=%u rc=%d\n",++sent_pae,rc);
   else {
    sent_ip++;
    if(s->data[12]==8 && s->data[13]==6)tx_arp++;
    if(s->len>=34 && s->data[12]==8 && !s->data[13] && s->data[23]==1)tx_icmp++;
   }
   if(!rc){ks.nd->stats.tx_packets++;ks.nd->stats.tx_bytes+=s->len;}
  }else ks.nd->stats.tx_dropped++;
  if(kl_ac())kl_q_done(s->len);
  kfree_sensitive(p);
 }
 consume_skb(s);
 return rc;
}
