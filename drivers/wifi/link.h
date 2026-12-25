/* SPDX-License-Identifier: GPL-2.0-only */
#include "wire.h"
#include "apnss.h"
#include "rf149.h"
#include "wmm.h"
static unsigned int ap_profile;
module_param(ap_profile,uint,0400);
MODULE_PARM_DESC(ap_profile,"153-only AP capability: 0 baseline, 1 two AP streams, 2 plus opmode");
static unsigned char air_ssid[32],air_pair[104];
static u8 sta_bssid[ETH_ALEN];
static unsigned int ssid_bytes,choices,armed;
static int signal_db;
static unsigned long target_scan_time;
static bool join_air;

module_param(choices,uint,0400);
module_param(armed,uint,0400);
#include "client.h"
static unsigned int linked_beacons,auth_reply;
static bool station_air;

module_param(linked_beacons,uint,0400);
module_param(auth_reply,uint,0400);
#include "infra.h"
static unsigned int assoc_result,sta_id,pae_rx;
module_param(assoc_result,uint,0400);
module_param(pae_rx,uint,0400);
