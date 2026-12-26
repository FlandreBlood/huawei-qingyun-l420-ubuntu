// SPDX-License-Identifier: GPL-2.0
/* One synchronous UFS slot. The native probe is compiled without a write
 * opcode unless built for the fixed tail probe or DATA slice. */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of_address.h>
#include <linux/dma-mapping.h>
#include <linux/iopoll.h>
#include <linux/unaligned.h>
#include <linux/crc32.h>
#include <linux/blk-mq.h>
#include <linux/highmem.h>
#include <ufs/ufshci.h>
#include <scsi/scsi_proto.h>
#define LIST 0x50
#ifdef KL_DATA
#define START_LBA (d->start_lba)
#define EXPOSED (d->nblocks)
#else
#define START_LBA 0U
#define EXPOSED BLOCKS
#endif
#define RUN 0x60
#define DB 0x58
#define MAX_BLOCKS 32U
#define PAYLOAD 8192
#define LEN (PAYLOAD + MAX_BLOCKS * 4096)
struct diag {
 void __iomem *p;
 struct device *dev;
 void *buf;
 dma_addr_t dma;
 u32 low, high;
 u32 start_lba, nblocks;
 bool failed;
 struct mutex lock;
 struct gendisk *disk;
 struct blk_mq_tag_set tags;
};
static unsigned long reads, writes, flushes, multi, faults;
module_param(reads,ulong,0444);
module_param(writes,ulong,0444);
module_param(flushes,ulong,0444);
module_param(multi,ulong,0444);
module_param(faults,ulong,0444);

static int submit_slot(struct diag *d,u8 op,u32 lba,unsigned int n)
{
 struct utp_transfer_req_desc *td=d->buf;
 struct utp_transfer_cmd_desc *ucd=d->buf+4096;
 struct utp_upiu_req *rq=(void *)ucd->command_upiu;
 struct utp_upiu_rsp *rp=(void *)ucd->response_upiu;
 struct ufshcd_sg_entry *sg=(void *)ucd->prd_table;
 u32 bytes=0,v;
 int ret;
 bool out=false;
 if (readl(d->p+DB)||readl(d->p+RUN)!=1 || readl(d->p+LIST)!=lower_32_bits(d->dma) ||
     readl(d->p+LIST+4)!=upper_32_bits(d->dma) || readl(d->p+0x24)) return -EBUSY;
 memset(d->buf,0,PAYLOAD);
 switch(op) {
 case READ_CAPACITY:bytes=8;break;
#if defined(KL_VM) || defined(KL_WINDOW) || defined(KL_DATA)
 case SYNCHRONIZE_CACHE:break;
 case WRITE_10:
#ifdef KL_DATA
  if (!n || n>MAX_BLOCKS || lba<START_LBA || EXPOSED<n || lba-START_LBA>EXPOSED-n) return -EPERM;
#endif
#ifdef KL_WINDOW
  if (lba!=124692320U || n!=32 || !armed) return -EPERM;
#endif
  out=true;
  fallthrough;
#endif
 case READ_10:
  if (!n || n>MAX_BLOCKS || n>BLOCKS || lba>BLOCKS-n) return -ERANGE;
  bytes=n*4096;
  put_unaligned_be32(lba,rq->sc.cdb+2);
  put_unaligned_be16(n,rq->sc.cdb+7);
  break;
 default:return -EOPNOTSUPP;
 }
 td->header.command_type=UTP_CMD_TYPE_UFS_STORAGE;
 td->header.data_direction=bytes?(out?UTP_HOST_TO_DEVICE:UTP_DEVICE_TO_HOST):UTP_NO_DATA_TRANSFER;
 td->header.interrupt=1;
 td->header.ocs=OCS_INVALID_COMMAND_STATUS;
 td->command_desc_base_addr=cpu_to_le64(d->dma+4096);
 td->response_upiu_length=cpu_to_le16(128);
 td->response_upiu_offset=cpu_to_le16(128);
 td->prd_table_offset=cpu_to_le16(256);
 rq->header.transaction_code=UPIU_TRANSACTION_COMMAND;
 rq->header.flags=bytes?(out?UPIU_CMD_FLAGS_WRITE:UPIU_CMD_FLAGS_READ):UPIU_CMD_FLAGS_NONE;
 rq->header.lun=3;
 rq->sc.cdb[0]=op;
 rq->sc.exp_data_transfer_len=cpu_to_be32(bytes);
 if (bytes) {
  td->prd_table_length=cpu_to_le16(1);
  sg->addr=cpu_to_le64(d->dma+PAYLOAD);
  sg->size=cpu_to_le32(bytes-1);
 }
#ifdef KL_WINDOW
 if (out && (op!=WRITE_10 || get_unaligned_be32(rq->sc.cdb+2)!=124692320U ||
     get_unaligned_be16(rq->sc.cdb+7)!=32 || bytes!=131072 || rq->header.lun!=3))
  return -EINVAL;
#endif
#ifdef KL_DATA
 if (out && (op!=WRITE_10 || get_unaligned_be32(rq->sc.cdb+2)!=lba ||
             get_unaligned_be16(rq->sc.cdb+7)!=n || bytes!=n*4096 ||
             rq->header.lun!=3 || lba<START_LBA || EXPOSED<n || lba-START_LBA>EXPOSED-n))
  return -EACCES;
#endif
 dma_wmb();
 writel(1,d->p+DB);
 ret=readl_poll_timeout(d->p+DB,v,!v,15,5000000);
 if (ret) return ret;
 dma_rmb();
 if (readl(d->p+0x20)&INT_FATAL_ERRORS) return -EIO;
 if (td->header.ocs || rp->header.transaction_code!=UPIU_TRANSACTION_RESPONSE ||
     rp->header.task_tag || rp->header.lun!=3 || rp->header.response || rp->header.status ||
     (rp->header.flags&0x60) || rp->sr.residual_transfer_count) {
  dev_err(d->dev,"cmd=%02x lba=%u n=%u ocs=%u upiu=%x lun=%u status=%02x sense=%02x/%02x\n",
    op,lba,n,td->header.ocs,rp->header.transaction_code,rp->header.lun,
    rp->header.status,rp->sr.sense_data[2],rp->sr.sense_data[12]);
  return rp->header.status==2 && !td->header.ocs ? -EAGAIN : -EIO;
 }
 if (op==READ_10) reads++;
 if (n>1) multi++;
#if defined(KL_VM) || defined(KL_WINDOW) || defined(KL_DATA)
 if (out) writes++;
 if (op==SYNCHRONIZE_CACHE) flushes++;
#endif
 return 0;
}
static int issue(struct diag *d,u8 op,u32 sector)
{
 return submit_slot(d,op,sector,op==READ_10);
}
static int copy_data(struct diag *d,struct request *rq,bool to_device)
{
 struct req_iterator it;
 struct bio_vec seg;
 unsigned int offset=0, size=blk_rq_bytes(rq);
 rq_for_each_segment(seg,rq,it) {
  void *m,*ptr=d->buf+PAYLOAD+offset;
  if (seg.bv_len>size-offset) return -EINVAL;
  m=bvec_kmap_local(&seg);
  if (to_device) memcpy(ptr,m,seg.bv_len);
  else memcpy(m,ptr,seg.bv_len);
  kunmap_local(m);
  if (!to_device) flush_dcache_page(seg.bv_page);
  offset+=seg.bv_len;
 }
 return offset==size?0:-EINVAL;
}
static blk_status_t kl_request(struct blk_mq_hw_ctx *ctx,const struct blk_mq_queue_data *bd)
{
 struct request *req=bd->rq;
 struct diag *d=req->q->queuedata;
 sector_t pos=blk_rq_pos(req);
 unsigned int blocks=blk_rq_bytes(req)>>12;
 int ret=-EIO;
 bool out=false, flush=false;
 switch (req_op(req)) {
 case REQ_OP_READ:break;
#if defined(KL_VM) || defined(KL_DATA)
 case REQ_OP_WRITE:out=true;break;
 case REQ_OP_FLUSH:flush=true;break;
#endif
 default:return BLK_STS_NOTSUPP;
 }
 if (!flush && (!blocks || blocks>MAX_BLOCKS || (pos&7) || (blk_rq_bytes(req)&4095) ||
      (pos>>3)>EXPOSED-blocks)) return BLK_STS_IOERR;
 blk_mq_start_request(req);
 mutex_lock(&d->lock);
 if (!d->failed) {
  if (flush) ret=submit_slot(d,SYNCHRONIZE_CACHE,0,0);
  else {
   ret=out?copy_data(d,req,true):0;
   if (!ret) ret=submit_slot(d,out?WRITE_10:READ_10,START_LBA+(pos>>3),blocks);
   if (!ret && !out) ret=copy_data(d,req,false);
  }
  if (ret) {
   d->failed=true;
   faults++;
   dev_err(d->dev,"I/O halted on error %d (op %u)\n",ret,req_op(req));
  }
 }
 mutex_unlock(&d->lock);
 blk_mq_end_request(req,ret?BLK_STS_IOERR:BLK_STS_OK);
 return BLK_STS_OK;
}
static const struct blk_mq_ops mqops={.queue_rq=kl_request};
static const struct block_device_operations diskops={.owner=THIS_MODULE};
static __maybe_unused int publish(struct diag *d)
{
 struct queue_limits lim={.logical_block_size=4096,.physical_block_size=4096,
  .max_hw_sectors=MAX_BLOCKS*8,.max_segments=MAX_BLOCKS};
 int ret;
#if defined(KL_VM) || defined(KL_DATA)
 /* No FUA advertised: let the block layer sequence a real post-flush. */
 lim.features=BLK_FEAT_WRITE_CACHE;
#endif
 mutex_init(&d->lock);
 ret=blk_mq_alloc_sq_tag_set(&d->tags,&mqops,1,BLK_MQ_F_BLOCKING);
 if (ret) return ret;
 d->disk=blk_mq_alloc_disk(&d->tags,&lim,d);
 if (IS_ERR(d->disk)) {ret=PTR_ERR(d->disk);goto free;}
 d->disk->fops=&diskops;
#ifdef KL_DATA
 strscpy(d->disk->disk_name,"klstage",DISK_NAME_LEN);
 d->disk->flags|=GENHD_FL_NO_PART;
#elif defined(KL_VM)
 strscpy(d->disk->disk_name,"klvm",DISK_NAME_LEN);
 d->disk->flags|=GENHD_FL_NO_PART;
#else
 strscpy(d->disk->disk_name,"l420ufs0",DISK_NAME_LEN);
 set_disk_ro(d->disk,true);
#endif
 set_capacity(d->disk,(sector_t)EXPOSED*8);
 ret=device_add_disk(d->dev,d->disk,NULL);
 if (!ret) return 0;
 put_disk(d->disk);
free:
 blk_mq_free_tag_set(&d->tags);
 return ret;
}
