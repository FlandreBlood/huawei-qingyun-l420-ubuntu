/* SPDX-License-Identifier: GPL-2.0-only */
static int b_attach(void)
{
 int i;
 for(i=0;i<100 && b_wake()==0;i++)usleep_range(1000,1500);
 if(b_wake()!=1)return -ETIMEDOUT;
 usleep_range(1000,1500);
 if(sys4(15))return -EIO;
 msleep(35);
 if(READ_ONCE(uart.errors) || sys4(0))return -EIO;
 i=hci_queries(0,true);
 pr_info("KL-HCI queries rc=%d\n",i);
 return i;
}
static int b_finish(int rc)
{
 int i;
 if(b_wake()==1){
  if(sys4(1))rc=-EIO;
  msleep(90);
  if(b_wake()==1 && sys4(16))rc=-EIO;
 }
 for(i=0;i<60 && b_wake()==1;i++)msleep(10);
 usleep_range(2000,2500);
 pr_info("KL-PS shutdown=%d polls=%d rx=%u error=%u\n",b_wake()==0,i,READ_ONCE(uart.n),READ_ONCE(uart.errors));
 return b_wake()!=0?-ETIMEDOUT:rc;
}
