/* SPDX-License-Identifier: GPL-2.0-only */
/* One explicitly requested foreground active SSID search. Offset 32 is
 * mac_ssid_stru. Never turn a wildcard or passive request into a directed one. */
static int kl_listen149(unsigned char *v,unsigned int mask,int wide)
{
 if(mask!=(1U<<13) || v[9] || v[320] || v[324] || v[500]!=1 ||
    v[328]!=149 || v[329]!=1 || v[330] || v[331]!=20)return -1;
 /* One continuous foreground dwell, no probes, no background changes. */
 if(wide)v[330]=3; /* 80++, passive survey only */
 v[19]=1;v[502]=960&255;v[503]=960>>8;
 return 0;
}
static int kl_direct149(unsigned char *v,unsigned int mask,const unsigned char *bssid,
                        const unsigned char *ssid,unsigned int n,unsigned int permitted)
{
 unsigned int i,any=0,all=255;
 if(!permitted || !ssid || !v || !bssid || !n || n>32 || mask!=(1U<<13) ||
    v[9] || v[320] || v[500]!=1 || v[328]!=149 || v[329]!=1 ||
    v[330] || v[331]!=20 || v[324])return -1;
 for(i=0;i<6;i++){any|=bssid[i];all&=bssid[i];}
 if(!any || ((bssid[0]&1) && all!=255))return -1;
 for(i=0;i<n;i++)if(!ssid[i])return -1;
 v[9]=1;v[10]=1;v[11]=1;v[19]=1;
 memcpy(v+20,bssid,6);memset(v+32,0,36);memcpy(v+32,ssid,n);
 v[320]=1;v[502]=200;v[503]=0;
 return 0;
}
