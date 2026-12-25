/* SPDX-License-Identifier: GPL-2.0-only */
/* Output of the KLVV serializer. No EEPROM writes, scan or RF commands. */
#include "../abi/wire.h"
static unsigned int hcc_ini(unsigned char *p,unsigned int order)
{
 const unsigned char *src=order?cfg_ini:cfg_priv;
 unsigned int n=order?sizeof(cfg_ini):sizeof(cfg_priv);
 unsigned int i;
 for(i=0;i<416;i++)p[i]=0;
 p[0]=order?0x41:0x43;
 p[1]=order+1;
 p[2]=59;
 p[3]=(n<<4)&255;
 p[4]=n>>4;
 for(i=0;i<n;i++)p[i+64]=src[i];
 return n;
}
/* hwifi_config_init_nvram_main_1103 -> hmac_config_send_event.
 * One fixed in-memory FW configuration message, no nonvolatile I/O.
 * FRW header: HOST_CRX, SYN_CFG, chip0/device0/VAP0. No scan or TX. */
#include "../nvabi/board.h"
static unsigned int hmac_board(unsigned char *p)
{
 unsigned int j;
 for(j=0;j<516;j++)p[j]=0;
 p[1]=3;p[2]=56;
 p[3]=(452U<<4)&255;p[4]=452U>>4;
 p[61]=1;p[62]=2;p[63]=0;
 p[64]=609U&255;p[65]=609U>>8;
 p[66]=448U&255;p[67]=448U>>8;
 for(j=0;j<448;j++)p[j+68]=board_609[j];
 return 452;
}
