/* SPDX-License-Identifier: GPL-2.0-only */
/* Fixed OEM WiFi ITCM or DTCM payload. No jump, quit, calibration,
 * persistent media, PMU, boot vectors or host DMA. */
static int kl_stage(void __iomem *base, const u32 *fw,u32 *shadow,
                    u32 words,int (*ready)(void *),void *ctx)
{
 u32 i,n=0,tries;
 int rc=-EIO;
 if(!base || !fw || !shadow || !words || words>524136/4 || !ready || !ready(ctx))
  return -EINVAL;
 for(i=0;i<words;i++) {
  if(!(i&255) && !ready(ctx)) return -ENOLINK;
  shadow[i]=readl(base+4*i);
 }
 /* No writes to changing RAM. */
 for(i=0;i<words;i++){
  if(!(i&255) && !ready(ctx)) return -ENOLINK;
  if(shadow[i]!=readl(base+4*i)) return -EBUSY;
 }
 for(i=0;i<words;i++){
  if(!(i&255) && !ready(ctx)) goto undo;
  n++;
  writel(fw[i],base+4*i);
 }
 for(i=0;i<words;i++){
  if(!(i&255) && !ready(ctx)) goto undo;
  if(fw[i]!=readl(base+4*i)) goto undo;
 }
 rc=0;
undo:
 for(tries=0;tries<2;tries++) {
  for(i=0;i<n;i++) {
   if(!(i&255) && !ready(ctx)) break;
   writel(shadow[i],base+4*i);
  }
  if(i!=n) { rc=-ENOLINK; continue; }
  for(i=0;i<n;i++) {
   if(!(i&255) && !ready(ctx)) break;
   if(shadow[i]!=readl(base+4*i)) break;
  }
  if(i==n && ready(ctx)) return rc;
  rc=-EIO;
 }
 return -EIO;
}
