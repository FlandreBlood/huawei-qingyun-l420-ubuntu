/* SPDX-License-Identifier: GPL-2.0-only */
/* Do not keep the PCI bus or its rescan lock for the Bluetooth lifetime. */
static int after_pci(int rc)
{
 pr_info("KL-HCI after PCI rc=%d awake=%d received=%u\n",rc,b_wake(),READ_ONCE(uart.n));
 if(!rc && b_wake()==1){
  int rv=hci_queries(smp_load_acquire(&uart.n),false);
  pr_info("KL-HCI recheck after RC1 release rc=%d\n",rv);
  if(rv)rc=rv;
 }
 if(!rc)rc=stream_run();
 rc=b_finish(rc);
 if(serial4_end(&uart))rc=-EIO;
 bt_live=false;
 if(ep_line(1,0))rc=-EIO;
 msleep(10);
 if(b_wake()!=0)rc=-EIO;
 pr_info("KL-BFGX low wake=%d rc=%d\n",b_wake(),rc);
 return rc;
}
