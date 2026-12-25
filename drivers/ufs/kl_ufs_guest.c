// SPDX-License-Identifier: GPL-2.0
/* Isolated PCI QEMU emulator only. No SoC resource binding. */
#include <linux/pci.h>
#define KL_VM 1
#define BLOCKS 124692480U
#define KL_DATA 1
#include "queue.h"
#include "stage.h"
static int attach(struct pci_dev *pdev,const struct pci_device_id *id)
{
 struct device *dev=&pdev->dev;
 struct diag *d;
 u32 v;
 int ret;
 void *data;
 if (!of_machine_is_compatible("linux,dummy-virt") || of_machine_is_compatible("hisilicon,baltimore"))
  return -ENODEV;
 d=devm_kzalloc(dev,sizeof(*d),GFP_KERNEL);
 if (!d) return -ENOMEM;
 d->dev=dev;
 ret=pcim_enable_device(pdev);
 if (ret) return ret;
 d->p=pcim_iomap_region(pdev,0,"klvm-ufs");
 if (IS_ERR(d->p)) return PTR_ERR(d->p);
 if (dma_set_mask_and_coherent(dev,DMA_BIT_MASK(32))) return -ENODEV;
 d->buf=dmam_alloc_coherent(dev,LEN,&d->dma,GFP_KERNEL);
 if (!d->buf) return -ENOMEM;
 pci_set_master(pdev);
 writel(1,d->p+0x34);
 ret=readl_poll_timeout(d->p+0x30,v,v&8,10,1500000);
 if (ret) goto fail;
 writel(UIC_CMD_DME_LINK_STARTUP,d->p+0x90);
 ret=readl_poll_timeout(d->p+0x30,v,(v&3)==3,10,1500000);
 if (ret) goto fail;
 writel(lower_32_bits(d->dma),d->p+LIST);
 writel(0,d->p+LIST+4);
 writel(1,d->p+RUN);
 data=d->buf+PAYLOAD;
 ret=issue(d,READ_CAPACITY,0);
 if (ret==-EAGAIN) ret=issue(d,READ_CAPACITY,0);
 if (ret) goto fail;
 dev_info(dev,"VM LUN3 N=%u B=%u\n",get_unaligned_be32(data)+1,get_unaligned_be32(data+4));
 if (get_unaligned_be32(data)!=BLOCKS-1 || get_unaligned_be32(data+4)!=4096) {
  ret=-ERANGE;
  goto fail;
 }
 ret=verify_volume(d);
 if (ret) goto fail;
 ret=publish(d);
 if (ret) goto fail;
 pci_set_drvdata(pdev,d);
 return 0;
fail:
 dev_err(dev,"attach error %d HCS=%x IS=%x\n",ret,readl(d->p+0x30),readl(d->p+0x20));
 pci_clear_master(pdev);
 return ret;
}
static void detach(struct pci_dev *pdev)
{
 struct diag *d=pci_get_drvdata(pdev);
 del_gendisk(d->disk);
 flush_final(d);
 put_disk(d->disk);
 blk_mq_free_tag_set(&d->tags);
 writel(0,d->p+RUN);
 pci_clear_master(pdev);
}
static const struct pci_device_id ids[]={{PCI_DEVICE(PCI_VENDOR_ID_REDHAT,0x0013)},{}};
static struct pci_driver guest={.name="klvm-ufs",.id_table=ids,.probe=attach,.remove=detach};
module_pci_driver(guest);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("KVM lab QEMU PCI UFS LUN3, virtual DATA slice only");
