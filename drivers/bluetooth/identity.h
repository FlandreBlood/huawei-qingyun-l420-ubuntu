/* SPDX-License-Identifier: GPL-2.0-only */
/* Match KLVV hi1105/bfgx/bfgx_bluez.c hci_bt_bdaddr. No user-supplied
 * address parameter and no EEPROM writes. Only the board's MACBT entry. */
static int read_own_address(struct hci_dev *d,const bdaddr_t *own)
{
 struct sk_buff *s=__hci_cmd_sync(d,HCI_OP_READ_BD_ADDR,0,NULL,HCI_INIT_TIMEOUT);
 int rc=-EPROTO;
 if(IS_ERR(s))return PTR_ERR(s);
 if(s->len==sizeof(struct hci_rp_read_bd_addr)){
  struct hci_rp_read_bd_addr *rp=(void *)s->data;
  if(!rp->status)rc=bacmp(&rp->bdaddr,own)?-EADDRNOTAVAIL:0;
 }
 kfree_skb(s);
 return rc;
}
static int kl_board_setup(struct hci_dev *d)
{
 void *file=NULL;
 u8 mac[6]={};
 bdaddr_t addr={};
 int rc=-EINVAL,i;
 bool changed=false;
 ssize_t n=kernel_read_file_from_path_initns("/run/lab12/klvv-nv/MACBT.bin",0,&file,12,NULL,READING_FIRMWARE);
 if(n!=12 || hex2bin(mac,file,6) || !memchr_inv(mac,0,6) || (mac[0]&1))goto done;
 for(i=0;i<6;i++)addr.b[i]=mac[5-i];
 rc=read_own_address(d,&addr);
 if(rc==-EADDRNOTAVAIL){
  struct sk_buff *ack=__hci_cmd_sync(d,0xfc32,6,&addr,HCI_INIT_TIMEOUT);
  if(IS_ERR(ack)){rc=PTR_ERR(ack);goto done;}
  rc=ack->len && !ack->data[0]?0:-EPROTO;
  kfree_skb(ack);
  if(rc)goto done;
  changed=true;
  rc=read_own_address(d,&addr);
 }
done:
 if(n>0)memzero_explicit(file,n);
 vfree(file);memzero_explicit(&addr,sizeof(addr));memzero_explicit(mac,sizeof(mac));
 pr_info("KL-HCI board setup applied=%u matches=%u rc=%d\n",changed,!rc,rc);
 return rc;
}
