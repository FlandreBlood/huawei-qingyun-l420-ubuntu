// SPDX-License-Identifier: GPL-2.0-only
/* QingYun L420, built-in I2C keyboard. No EC writes or HID output reports. */
#include <linux/module.h>
#include <linux/hid.h>
#include <linux/input.h>
#include <linux/dmi.h>
#include "row.h"
static bool hotkeys=true;
module_param(hotkeys,bool,0600);
MODULE_PARM_DESC(hotkeys,"Icon row active (usually Fn light off)");
static unsigned int toggles;
module_param(toggles,uint,0400);
static int row_configured(struct hid_device *h,struct hid_input *hi)
{
 unsigned int i;
 if (!test_bit(KEY_F1,hi->input->keybit) || !test_bit(KEY_F12,hi->input->keybit))
  return 0;
 for (i=0;i<ARRAY_SIZE(icons);i++)
  if (icons[i]) input_set_capability(hi->input,EV_KEY,icons[i]);
 return 0;
}
static bool modifiers(struct input_dev *d)
{
 return test_bit(KEY_LEFTCTRL,d->key)||test_bit(KEY_RIGHTCTRL,d->key)||
 test_bit(KEY_LEFTSHIFT,d->key)||test_bit(KEY_RIGHTSHIFT,d->key)||
 test_bit(KEY_LEFTALT,d->key)||test_bit(KEY_RIGHTALT,d->key)||
 test_bit(KEY_LEFTMETA,d->key)||test_bit(KEY_RIGHTMETA,d->key);
}
static int row_hid(struct hid_device *h,struct hid_field *field,struct hid_usage *u,s32 value)
{
 struct row_state *s=hid_get_drvdata(h);
 struct input_dev *d;
 unsigned int k=u->hid & HID_USAGE;
 int key;
 if (!(h->claimed & HID_CLAIMED_INPUT) || !s || !field->hidinput ||
    (u->hid & HID_USAGE_PAGE)!=HID_UP_KEYBOARD || field->report->id!=1 ||
    field->report->type!=HID_INPUT_REPORT || (value!=0 && value!=1))
  return 0;
 if (!((k>=0x3a && k<=0x45) || (k>=0xa5 && k<=0xaf))) return 0;
 d=field->hidinput->input;
 key=row_event(s,k,value,READ_ONCE(hotkeys),modifiers(d));
 if (key==ROW_PASS) return 0;
 if (key==ROW_TOGGLE) {
  WRITE_ONCE(hotkeys,!READ_ONCE(hotkeys));
  WRITE_ONCE(toggles,READ_ONCE(toggles)+1);
 } else if (key>0) {
  input_event(d,EV_MSC,MSC_SCAN,u->hid);
  input_report_key(d,key,value);
 }
 return 1;
}
static int row_probe(struct hid_device *h,const struct hid_device_id *id)
{
 struct row_state *s;
 int ret;
 if (h->version!=0x100 || h->dev_rsize!=138 ||
     strncmp(h->name,"l420_hid 14F3:1400",sizeof("l420_hid 14F3:1400")))
  return -ENODEV;
 s=devm_kzalloc(&h->dev,sizeof(*s),GFP_KERNEL);
 if (!s) return -ENOMEM;
 hid_set_drvdata(h,s);
 h->quirks|=HID_QUIRK_INPUT_PER_APP;
 ret=hid_parse(h);
 if (ret) return ret;
 return hid_hw_start(h,HID_CONNECT_DEFAULT);
}
static const struct hid_device_id row_ids[]={
 {HID_DEVICE(BUS_I2C,HID_GROUP_GENERIC,0x14f3,0x1400)},{}
};
static struct hid_driver row_driver={
 .name="l420-keys",.id_table=row_ids,.probe=row_probe,
 .event=row_hid,.input_configured=row_configured
};
static int __init row_init(void)
{
 const char *n=dmi_get_system_info(DMI_PRODUCT_NAME);
 if (!n || strcmp(n,"HUAWEI QingYun L420 KLVV-W5821D")) return -ENODEV;
 return hid_register_driver(&row_driver);
}
static void __exit row_exit(void){hid_unregister_driver(&row_driver);}
module_init(row_init);
module_exit(row_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KLVV-W5821D keyboard Fn and function row");
