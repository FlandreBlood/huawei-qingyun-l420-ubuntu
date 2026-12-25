// SPDX-License-Identifier: GPL-2.0
/* Baltimore offsets from soc_pmctrl_interface, soc_media1_crg_interface
 * and soc_dss_interface. Read-only; no register or framebuffer writes. */
#include <linux/module.h>
#include <linux/of_address.h>
#include <linux/io.h>
#include <linux/screen_info.h>
static void __iomem *checked(const char *compat, u32 start, u32 size)
{
 struct device_node *n=of_find_compatible_node(NULL,NULL,compat);
 struct resource r;
 bool valid=n && of_device_is_available(n) && !of_address_to_resource(n,0,&r)
  && r.start==start && resource_size(&r)==size;
 of_node_put(n);
 return valid ? ioremap(start,size) : NULL;
}
#include <linux/mm.h>
#include <linux/platform_device.h>
#include <linux/platform_data/simplefb.h>
#include <linux/vmalloc.h>
#define SCAN_BASE 0x62844000ULL
#define LEN (8640*1440)
#define BAND (8640*120)
static bool testband;
module_param(testband,bool,0400);
static void __iomem *bar;
static void *backup;
static struct platform_device *dev;
static int __init start(void)
{
 struct simplefb_platform_data mode={.width=2160,.height=1440,.stride=8640,.format="x8r8g8b8"};
 struct resource res={.start=SCAN_BASE,.end=SCAN_BASE+LEN-1,.flags=IORESOURCE_MEM,.name="l420-vg0"};
 void __iomem *p,*b;
 u32 board,req,ack,idle,g0,g1,g2,r0,r1;
 bool match;
 if (screen_info.orig_video_isVGA!=VIDEO_TYPE_EFI || screen_info.lfb_width!=2160 ||
     screen_info.lfb_height!=1440 || screen_info.lfb_linelength!=8640 ||
     screen_info.lfb_depth!=32 || SCAN_BASE+PAGE_ALIGN(LEN)!=0x63422000ULL ||
     region_intersects(SCAN_BASE,PAGE_ALIGN(LEN),IORESOURCE_SYSTEM_RAM,IORES_DESC_NONE)!=REGION_DISJOINT)
  return -ENODEV;
 if (!of_machine_is_compatible("hisilicon,baltimore") ||
     of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93 ||
     screen_info.orig_video_isVGA!=VIDEO_TYPE_EFI ||
     screen_info.lfb_width!=2160 || screen_info.lfb_height!=1440 ||
     screen_info.lfb_depth!=32 || screen_info.lfb_linelength!=8640 ||
     screen_info.lfb_size<LEN ||
     (__screen_info_lfb_base(&screen_info)!=0x63422000 &&
      __screen_info_lfb_base(&screen_info)!=SCAN_BASE) ||
     region_intersects(SCAN_BASE,PAGE_ALIGN(LEN),IORESOURCE_SYSTEM_RAM,
                       IORES_DESC_NONE)!=REGION_DISJOINT) return -ENODEV;
 pr_info("L420-VG0 EFI base=%llx, checking active scanout\n",
         (u64)__screen_info_lfb_base(&screen_info));
 p=checked("hisilicon,pmctrl",0xfff01000,0x1000);
 if (!p) return -ENODEV;
 req=readl(p+0x398);ack=readl(p+0x39c);idle=readl(p+0x374);
 iounmap(p);
 pr_info("L420-DPE NOC2 req=%08x ack=%08x idle=%08x\n",req,ack,idle);
 if ((req|ack|idle)&0x600) return -ENODEV;
 p=checked("hisilicon,clk-cs-extreme-media1-crg",0xe8001000,0x1000);
 if (!p) return -ENODEV;
 g0=readl(p+0xc);g1=readl(p+0x1c);g2=readl(p+0x2c);
 r0=readl(p+0x38);r1=readl(p+0x44);
 iounmap(p);
 pr_info("L420-DPE MEDIA1 clocks=%08x,%08x,%08x resets=%08x,%08x\n",g0,g1,g2,r0,r1);
 if ((g0&0x8c000)!=0x8c000 || (r0&0xc0) || (r1&0x30) || g0==~0U) return -ENODEV;
 p=checked("hisilicon,kunpeng902-dpe",0xe8900000,0x100000);
 if (!p) return -ENODEV;

 b=p+0x20000;
 match=readl(p+0x60000)==0x059f086f && readl(p+0x60014)==0x10001 &&
       readl(b+0xd4)==0xf001 && readl(b+0x1c)==0x28 && readl(b+0x60)==SCAN_BASE &&
       readl(b+0x64)==540 && readl(b+8)==539 && readl(b+12)==1439;
 iounmap(p);
 if (!match) return -ENODEV;
 if (testband) {
  if (!request_mem_region(SCAN_BASE,BAND,"l420-band")) return -EBUSY;
  backup=vmalloc(BAND);
  bar=ioremap_wc(SCAN_BASE,BAND);
  if (!bar || !backup) {
   if (bar) iounmap(bar);
   vfree(backup);
   release_mem_region(SCAN_BASE,BAND);
   return -ENOMEM;
  }
  memcpy_fromio(backup,bar,BAND);
  memset_io(bar,0xff,BAND/3);
  memset_io(bar+BAND/3,0x55,BAND/3);
  memset_io(bar+2*BAND/3,0xff,BAND/3);
  wmb();
  pr_info("L420-VG0 temporary band visible in buffer\n");
  return 0;
 }
 dev=platform_device_register_resndata(NULL,"l420-edp",PLATFORM_DEVID_AUTO,&res,1,&mode,sizeof(mode));
 if (IS_ERR(dev)) return PTR_ERR(dev);
 if (!device_is_bound(&dev->dev)) {
  platform_device_unregister(dev);
  return -ENODEV;
 }
 pr_info("L420-VG0 active scanout 2160x1440 pitch 8640\n");
 return 0;
}
static void __exit done(void)
{
 if (bar) {
  memcpy_toio(bar,backup,BAND);
  wmb();
  iounmap(bar);
  vfree(backup);
  release_mem_region(SCAN_BASE,BAND);
 } else platform_device_unregister(dev);
}
module_init(start);
module_exit(done);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 validated VG0 EFI scanout handoff");
