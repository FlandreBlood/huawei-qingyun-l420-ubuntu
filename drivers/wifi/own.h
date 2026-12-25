/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/interrupt.h>
/* One-shot interrupt gate until a real cause is decoded. The handler cannot
 * access registers after link loss. A live, unhandled line is masked. */
struct kl_intx { atomic_t count,gated; };
static irqreturn_t kl_first_irq(int irq,void *arg)
{
 struct kl_intx *s=arg;
 atomic_inc(&s->count);
 if(!atomic_xchg(&s->gated,1)) disable_irq_nosync(irq);
 return IRQ_HANDLED;
}
#include "rx.h"
static int kl_own(struct hw *x,struct pci_dev *ep,int irq)
{
 struct kl_intx line={.count=ATOMIC_INIT(0)};
 struct rx_burst burst={};
 int rc=-ENXIO;
 bool pending=false;
 unsigned int mask=BIT(0)|BIT(2);
 if(!ep->resource[0].parent || !ep->resource[2].parent ||
    pci_resource_start(ep,0)!=0xec800000 || pci_resource_len(ep,0)!=0x800000 ||
    pci_resource_start(ep,2)!=0xed000000 || pci_resource_len(ep,2)!=0x4000 ||
    !up_now(x) || (readl(x->cfg+4)&7))return -EINVAL;
 rc=pci_request_selected_regions_exclusive(ep,mask,"kl-hi1105");
 if(rc)return rc;
 rc=-ENOMEM;
 x->itcm=pci_iomap_range(ep,0,0,0x300000);
 x->epatu=pci_iomap_range(ep,2,0,0x4000);
 if(!x->itcm||!x->epatu)goto release;
 rc=irq_get_irqchip_state(irq,IRQCHIP_STATE_PENDING,&pending);
 if(rc || pending){rc=rc?:-EBUSY;goto release;}
 rc=request_irq(irq,kl_first_irq,IRQF_NO_THREAD|IRQF_NO_AUTOEN,"kl-hi1105",&line);
 if(rc)goto release;
 pr_info("KL-OWN acquired BAR0 BAR2 irq=%d master=off\n",irq);
 enable_irq(irq);
 burst.irq=irq;burst.line=&line;
 rc=rx_prepare(x,ep,&burst);
 if(!rc){x->burst=&burst;rc=win_probe(x);x->burst=NULL;}
 if(burst.unsafe || burst.driving){
  pr_err("KL-HCC quarantined, no unmap or power transition\n");
  for(;;)msleep(1000);
 }
 rc=rx_return(ep,&burst,rc);
 disable_irq(irq);
 free_irq(irq,&line);
 pr_info("KL-OWN irq events=%d windows rc=%d\n",atomic_read(&line.count),rc);
 if(!transfer && atomic_read(&line.count))rc=-EINTR;
release:
 if(x->itcm)pci_iounmap(ep,x->itcm);
 if(x->epatu)pci_iounmap(ep,x->epatu);
 x->itcm=NULL;x->epatu=NULL;
 pci_release_selected_regions(ep,mask);
 pr_info("KL-OWN released rc=%d\n",rc);
 return rc;
}
