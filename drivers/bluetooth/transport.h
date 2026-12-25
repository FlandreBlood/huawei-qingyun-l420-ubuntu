/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/kfifo.h>
#include <net/bluetooth/bluetooth.h>
#include <net/bluetooth/hci_core.h>
#include "identity.h"
static bool streaming,stop_bt;
module_param(stop_bt,bool,0600);
static unsigned int duration=25;
module_param(duration,uint,0400);
static DECLARE_KFIFO(inbox,u8,65536);
static DECLARE_WAIT_QUEUE_HEAD(kl_rx_wait);
static struct hci_dev *btdev;
static bool opened;
static struct sk_buff_head packets;
static struct workqueue_struct *txpool;
static struct work_struct txjob;
static unsigned int tx_count,rx_count,discarded,rx_bad;
static void serial_byte(u8 b)
{
 if(!kfifo_put(&inbox,b))WRITE_ONCE(uart.overflow,true);
}
static int kl_open_bt(struct hci_dev *d)
{
 if(b_wake()!=1 || READ_ONCE(uart.overflow))return -EIO;
 WRITE_ONCE(opened,true);
 return 0;
}
static int kl_flush_bt(struct hci_dev *d)
{
 cancel_work_sync(&txjob);
 skb_queue_purge(&packets);
 return 0;
}
static int kl_close_bt(struct hci_dev *d)
{
 WRITE_ONCE(opened,false);
 return kl_flush_bt(d);
}
static int kl_send_bt(struct hci_dev *d,struct sk_buff *skb)
{
 if(!READ_ONCE(opened) || READ_ONCE(uart.overflow))return -ENETDOWN;
 if(!skb->len || skb->len>HCI_MAX_FRAME_SIZE || skb_queue_len(&packets)>128)return -ENOBUFS;
 switch(hci_skb_pkt_type(skb)){
 case HCI_COMMAND_PKT:
 case HCI_ACLDATA_PKT:
 case HCI_SCODATA_PKT:break;
 default:return -EOPNOTSUPP;
 }
 skb_queue_tail(&packets,skb);
 queue_work(txpool,&txjob);
 return 0;
}
static void tx_worker(struct work_struct *job)
{
 static u8 pkt[HCI_MAX_FRAME_SIZE+6];
 struct sk_buff *skb;
 while((skb=skb_dequeue(&packets))){
  unsigned int len=skb->len+6,i;
  void __iomem *u=uart.u;
  u32 v;
  pkt[0]=0x7e;pkt[1]=1;put_unaligned_le16(len,pkt+2);
  pkt[4]=hci_skb_pkt_type(skb);
  pkt[len-1]=0x7e;
  if(!READ_ONCE(opened) || skb_copy_bits(skb,0,pkt+5,skb->len)){
   kfree_skb(skb);continue;
  }
  for(i=0;i<len;i++){
   if(readl_poll_timeout(u+0x18,v,!(v&0x20),5,5000))break;
   writel(pkt[i],u);
  }
  if(i!=len){
   WRITE_ONCE(uart.overflow,true);btdev->stat.err_tx++;
  }else{
   if(pkt[4]==HCI_COMMAND_PKT)btdev->stat.cmd_tx++;
   if(pkt[4]==HCI_ACLDATA_PKT)btdev->stat.acl_tx++;
   btdev->stat.byte_tx+=skb->len;tx_count++;
  }
  memzero_explicit(pkt,len);
  kfree_skb(skb);
 }
}
static void kl_receive(u8 *p,u16 len)
{
 struct sk_buff *skb;
 if(p[1]!=1 || !READ_ONCE(opened))return;
 if(len<8 || len>HCI_MAX_FRAME_SIZE+6){rx_bad++;return;}
 switch(p[4]){
 case HCI_EVENT_PKT:if(len!=8+p[6]){rx_bad++;return;}break;
 case HCI_ACLDATA_PKT:if(len<10 || len!=10+get_unaligned_le16(p+7)){rx_bad++;return;}break;
 case HCI_SCODATA_PKT:if(len<9 || len!=9+p[7]){rx_bad++;return;}break;
 default:rx_bad++;return;
 }
 skb=bt_skb_alloc(len-6,GFP_KERNEL);
 if(!skb){rx_bad++;return;}
 hci_skb_pkt_type(skb)=p[4];skb_put_data(skb,p+5,len-6);
 btdev->stat.byte_rx+=len-6;
 if(hci_recv_frame(btdev,skb))discarded++;
 else rx_count++;
}
static void kl_stream_byte(u8 v)
{
 static u8 frame[4096];
 static u16 n,need;
 if(!n && v!=0x7e){discarded++;return;}
 frame[n++]=v;
 if(n==4){
  need=get_unaligned_le16(frame+2);
  if(need<5 || need>sizeof(frame)){rx_bad++;n=0;}
 }else if(n>4 && n==need){
  if(v==0x7e)kl_receive(frame,n);
  else rx_bad++;
  memzero_explicit(frame,n);n=0;
 }
}
#include "lease.h"
static int stream_run(void)
{
 int rc;
 unsigned long end;
 u8 b;
 if(duration>600 || !uart.armed || READ_ONCE(uart.errors) || b_wake()!=1)return -EINVAL;
 btdev=hci_alloc_dev();
 if(!btdev)return -ENOMEM;
 btdev->setup=kl_board_setup;
 btdev->bus=HCI_UART;btdev->open=kl_open_bt;btdev->close=kl_close_bt;btdev->flush=kl_flush_bt;btdev->send=kl_send_bt;
 SET_HCIDEV_DEV(btdev,uart.dev);
 skb_queue_head_init(&packets);
 INIT_WORK(&txjob,tx_worker);
 txpool=alloc_ordered_workqueue("kl-bt-tx",WQ_MEM_RECLAIM);
 if(!txpool){hci_free_dev(btdev);return -ENOMEM;}
 disable_irq(uart.irq);
 rc=ps_stats(&uart);
 INIT_KFIFO(inbox);
 uart.n=0;uart.service=0;
 WRITE_ONCE(streaming,true);
 enable_irq(uart.irq);
 device_unlock(uart.dev);
 if(!rc)rc=hci_register_dev(btdev);
 if(rc>=0){
  pr_info("KL-HCI registered id=%d duration=%u PCI=off\n",rc,duration);
  rc=0;
  WRITE_ONCE(want_clients,true);
  end=jiffies+msecs_to_jiffies(duration*1000);
  while(!READ_ONCE(stop_bt) && (!duration||time_before(jiffies,end))){
   int budget=4096;
   wait_event_idle_timeout(kl_rx_wait,!kfifo_is_empty(&inbox)||READ_ONCE(stop_bt),HZ/5);
   if(READ_ONCE(uart.overflow)||READ_ONCE(uart.errors)||b_wake()!=1){rc=-EIO;break;}
   while(budget-- && kfifo_get(&inbox,&b))kl_stream_byte(b);
   cond_resched();
  }
  close_gate();
  pr_info("KL-HCI run tx=%u rx=%u bad=%u discarded=%u errors=%u full=%d rc=%d\n",
   tx_count,rx_count,rx_bad,discarded,READ_ONCE(uart.errors),READ_ONCE(uart.overflow),rc);
  hci_unregister_dev(btdev);
 }
 device_lock(uart.dev);
 disable_irq(uart.irq);
 WRITE_ONCE(streaming,false);uart.service=0;
 if(uart.overflow){rc=-EIO;uart.overflow=false;}
 enable_irq(uart.irq);
 kl_close_bt(btdev);
 destroy_workqueue(txpool);
 hci_free_dev(btdev);
 memzero_explicit(&inbox,sizeof(inbox));
 return rc;
}
