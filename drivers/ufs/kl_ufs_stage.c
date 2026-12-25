// SPDX-License-Identifier: GPL-2.0
#define BLOCKS 124692480U
#define KL_DATA 1
#include "queue.h"
#include "stage.h"
#include "list.h"
static int verify_gpt(struct diag *d)
{
 void *data=d->buf+8192;
 u32 last,bs,crc,hsize;
 int ret=issue(d,READ_CAPACITY,0);
 if (ret==-EAGAIN) ret=issue(d,READ_CAPACITY,0);
 if (ret) return ret;
 last=get_unaligned_be32(data);bs=get_unaligned_be32(data+4);
 dev_info(d->dev,"KL-DATA LUN3 blocks=%llu logical=%u\n",(u64)last+1,bs);
 if (last!=124692479 || bs!=4096) return -ERANGE;
 ret=issue(d,READ_10,1);
 if (ret) return ret;
 if (memcmp(data,"EFI PART",8) || get_unaligned_le64(data+24)!=1) return -EBADMSG;
 hsize=get_unaligned_le32(data+12);
 if (hsize<92 || hsize>4096) return -EBADMSG;
 crc=get_unaligned_le32(data+16);
 put_unaligned_le32(0,data+16);
 if ((crc32_le(~0U,data,hsize)^~0U)!=crc) return -EBADMSG;
 dev_info(d->dev,"KL-DATA GPT header CRC OK alternate=%llu entries=%u\n",
  get_unaligned_le64(data+32),get_unaligned_le32(data+80));
 return 0;
}
static bool powered(void)
{
 void __iomem *s=ioremap(0xfa89b000,4096),*p=ioremap(0xfff01000,4096);
 bool ok=s && p && (readl(s+0x1bc)&BIT(14)) &&
  !(readl(s+0x214)&0x84000) &&
  !((readl(p+0x380)|readl(p+0x384)|readl(p+0x388))&BIT(1));
 if (s) iounmap(s);
 if (p) iounmap(p);
 return ok;
}
static int probe(struct platform_device *pd)
{
 struct diag *d=devm_kzalloc(&pd->dev,sizeof(*d),GFP_KERNEL);
 struct resource *r=platform_get_resource(pd,IORESOURCE_MEM,0);
 u32 board,v;
 int gap;
 int ret;
 if (!d) return -ENOMEM;
 d->dev=&pd->dev;
 if (!of_machine_is_compatible("hisilicon,baltimore") ||
    of_property_read_u32(of_root,"board_id",&board) || board!=0x233d93 ||
    !r || r->start!=0xf8300000 || resource_size(r)!=0x80000 ||
    of_find_property(d->dev->of_node,"iommus",NULL) || !powered()) return -ENODEV;
 d->p=devm_ioremap_resource(d->dev,r);
 if (IS_ERR(d->p)) return PTR_ERR(d->p);
 if (readl(d->p)!=0x1187101f || readl(d->p+8)!=0x300 ||
     readl(d->p+0x34)!=1 || readl(d->p+0x30)!=0x10f ||
     readl(d->p+0x24) || readl(d->p+DB) || readl(d->p+0x78) ||
     readl(d->p+RUN)!=1 || readl(d->p+0x80)!=1) return -EBUSY;
 d->low=readl(d->p+LIST);d->high=readl(d->p+LIST+4);
 gap=kl_list_gap(d->low,d->high,readl(d->p+0x70),readl(d->p+0x74));
 if (!gap) {
  dev_err(d->dev,"unrecognized UFS list geometry, controller untouched\n");
  return -EINVAL;
 }
 dev_info(d->dev,"verified firmware list gap %d bytes\n",gap);
 if (dma_set_mask_and_coherent(d->dev,DMA_BIT_MASK(32))) return -ENODEV;
 d->buf=dma_alloc_coherent(d->dev,LEN,&d->dma,GFP_KERNEL);
 if (!d->buf) return -ENOMEM;
 if (!IS_ALIGNED(d->dma,4096) || upper_32_bits(d->dma)) {ret=-EINVAL;goto out;}
 writel(0,d->p+RUN);
 ret=readl_poll_timeout(d->p+RUN,v,!v,5,10000);
 if (ret) goto out;
 writel(lower_32_bits(d->dma),d->p+LIST);
 writel(1,d->p+RUN);
 ret=verify_gpt(d);
 if (!ret) ret=verify_volume(d);
 if (!ret) ret=publish(d);
 if (!ret) {
  platform_set_drvdata(pd,d);
  return 0;
 }
 if (readl(d->p+DB)) goto quarantine;
 writel(0,d->p+RUN);
 if (readl_poll_timeout(d->p+RUN,v,!v,5,10000)) goto quarantine;
 writel(d->low,d->p+LIST);
 if (readl(d->p+LIST)!=d->low) goto quarantine;
 writel(1,d->p+RUN);
out:
 dma_free_coherent(d->dev,LEN,d->buf,d->dma);
 return ret;
quarantine:
 dev_err(d->dev,"KL-DATA stalled, retaining DMA allocation\n");
 return 0;
}
static void stop_io(struct platform_device *pd)
{
 struct diag *d=platform_get_drvdata(pd);
 u32 v;
 if (!d) return;
 mutex_lock(&d->lock);
 flush_final(d);
 d->failed=true;
 if (!readl(d->p+DB) && readl(d->p+LIST)==lower_32_bits(d->dma)) {
  writel(0,d->p+RUN);
  if (!readl_poll_timeout(d->p+RUN,v,!v,5,10000)) {
   writel(d->low,d->p+LIST);
   if (readl(d->p+LIST)==d->low) writel(1,d->p+RUN);
  }
 }
 mutex_unlock(&d->lock);
}
static void remove_ufs(struct platform_device *pd)
{
 struct diag *d=platform_get_drvdata(pd);
 u32 v;
 if (!d) return;
 del_gendisk(d->disk);
 mutex_lock(&d->lock);
 if (!d->failed) flush_final(d);
 mutex_unlock(&d->lock);
 put_disk(d->disk);
 blk_mq_free_tag_set(&d->tags);
 if (readl(d->p+DB)) goto quarantine;
 writel(0,d->p+RUN);
 if (readl_poll_timeout(d->p+RUN,v,!v,5,10000)) goto quarantine;
 writel(d->low,d->p+LIST);
 if (readl(d->p+LIST)!=d->low) goto quarantine;
 writel(1,d->p+RUN);
 dev_info(d->dev,"KL-DATA disk detached run=%u idle=%u\n",readl(d->p+RUN),!readl(d->p+DB));
 dma_free_coherent(d->dev,LEN,d->buf,d->dma);
 return;
quarantine:
 dev_err(d->dev,"KL-DATA stalled, retaining DMA allocation\n");
}

static const struct of_device_id match[]={{.compatible="hisilicon,hufs"},{}};
static struct platform_driver rodiag={.driver={.name="kl-ufs-stage",.of_match_table=match,
 .suppress_bind_attrs=true},.probe=probe,.remove=remove_ufs,.shutdown=stop_io};
module_platform_driver(rodiag);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("L420 LUN3 verified Ubuntu root partition only");
