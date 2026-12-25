/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef KL_WIFI_PAIR_H
#define KL_WIFI_PAIR_H
/* Each GPIO descriptor remains requested by its original provider. Only
 * WLAN_EN, host-to-WLAN wake and the WLAN-ready input can be borrowed.
 * The callback cannot outlive the lease. No handover of main rail/BCPU. */
struct kl_wlan_io {
 int enable,host,wake;
 int (*online)(void);
};
int kl_wifi_borrow(int (*use)(const struct kl_wlan_io *));
#endif
