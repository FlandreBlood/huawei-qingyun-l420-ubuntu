/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/input-event-codes.h>
#define L420_FN 0xae
#define L420_KBD 0xaf
/* F3 toggles the backlight in the controller.  The separate camera is mechanical. */
static const unsigned short icons[12] = {
 KEY_BRIGHTNESSDOWN, KEY_BRIGHTNESSUP, 0,
 KEY_MUTE, KEY_VOLUMEDOWN, KEY_VOLUMEUP, KEY_MICMUTE, KEY_SWITCHVIDEOMODE,
 KEY_WLAN, KEY_CONFIG, KEY_SYSRQ, KEY_INSERT
};
/* KR9A0 2203 and 2403 use 0xa5..0xad directly on some firmware revisions. */
static const unsigned short direct[9] = {KEY_BRIGHTNESSDOWN, KEY_BRIGHTNESSUP,
 KEY_MUTE, KEY_VOLUMEDOWN, KEY_VOLUMEUP, KEY_MICMUTE, KEY_WLAN, KEY_CONFIG,
 KEY_SWITCHVIDEOMODE};
struct row_state {
 unsigned short held[12];
 unsigned char fn;
};
#define ROW_PASS 0
#define ROW_CONSUME (-1)
#define ROW_TOGGLE (-2)
static int row_event(struct row_state *s, unsigned int usage, int down,
                     int hotkeys, int modifier)
{
 unsigned int idx;
 int code;
 if (usage==L420_FN) {
  int toggle=down && !s->fn;
  s->fn=!!down;
  return toggle ? ROW_TOGGLE : ROW_CONSUME;
 }
 if (usage==L420_KBD) return ROW_CONSUME;
 if (usage>=0xa5 && usage<=0xad) return direct[usage-0xa5];
 if (usage<0x3a || usage>0x45) return ROW_PASS;
 idx=usage-0x3a;
 if (!icons[idx]) return ROW_PASS;
 /* Use the original key on both press and release if the layer changes mid-chord. */
 if (down) {
  if (!s->held[idx]) s->held[idx]=(hotkeys && !modifier) ? icons[idx] : 0xffffu;
  code=s->held[idx];
 } else {
  code=s->held[idx];
  s->held[idx]=0;
 }
 return code==0xffffu ? ROW_PASS : code;
}
