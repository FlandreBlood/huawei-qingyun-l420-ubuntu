/* SPDX-License-Identifier: GPL-2.0-only */
#include "../share/pair.h"
static DEFINE_MUTEX(kl_lease_lock);
static bool want_clients;
static unsigned int epoch;
static int kl_online(void)
{
 if(!READ_ONCE(want_clients) || READ_ONCE(stop_bt) || !READ_ONCE(streaming) ||
    !READ_ONCE(opened) || !bt_live || b_wake()!=1 || READ_ONCE(uart.errors) ||
    READ_ONCE(uart.overflow))return -ESHUTDOWN;
 return 0;
}
static int check_lease(void)
{
 unsigned int i;
 const int required[]={1,1,0,0,1,1};
 if(kl_online())return -ESHUTDOWN;
 for(i=0;i<ARRAY_SIZE(pins);i++){
  struct gpio_desc *d=gpio_to_desc(pins[i].num);
  if(!d || gpiod_get_direction(d)!=(i>=4) ||
    gpiod_get_raw_value_cansleep(d)!=required[i])return -EBUSY;
 }
 return 0;
}
int kl_wifi_borrow(int (*use)(const struct kl_wlan_io *))
{
 struct kl_wlan_io io;
 int rc,post;
 if(!use || !mutex_trylock(&kl_lease_lock))return -EBUSY;
 rc=check_lease();
 if(!rc){
  io=(struct kl_wlan_io){pins[2].num,pins[3].num,pins[5].num,kl_online};
  ++epoch;
  pr_info("KL-LEASE open id=%u tx=%u rx=%u bad=%u lost=%u\n",epoch,
       READ_ONCE(tx_count),READ_ONCE(rx_count),READ_ONCE(rx_bad),READ_ONCE(discarded));
  rc=use(&io);
  post=check_lease();
  pr_info("KL-LEASE end id=%u tx=%u rx=%u bad=%u lost=%u io=%d post=%d\n",epoch,
       READ_ONCE(tx_count),READ_ONCE(rx_count),READ_ONCE(rx_bad),READ_ONCE(discarded),rc,post);
  if(post && !rc)rc=post;
 }
 mutex_unlock(&kl_lease_lock);
 return rc;
}
EXPORT_SYMBOL_GPL(kl_wifi_borrow);
static void close_gate(void)
{
 WRITE_ONCE(want_clients,false);
 mutex_lock(&kl_lease_lock);
 mutex_unlock(&kl_lease_lock);
}
