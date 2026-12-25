/* SPDX-License-Identifier: GPL-2.0-only */
/* PL061, inverted WLAN -> host. Separate line from the PCI INTa data interrupt. */
static irqreturn_t wake_irq(int irq,void *cookie)
{
 int n=atomic_inc_return(&falling);
 if(n<=2*samples+60)complete(&w_ack);
 if(n==2*samples+61)disable_irq_nosync(irq);
 return IRQ_HANDLED;
}
static int w_patch(struct wi *w)
{
 int n,rc;
 struct gpio_desc *d=gpio_to_desc(loan->wake);
 if(!d || gpiod_get_direction(d)!=1 || w_gpio()!=1)return -EINVAL;
 n=gpiod_to_irq(d);
 if(n<=0)return n?:-EINVAL;
 if(!irq_get_irq_data(n) || irqd_to_hwirq(irq_get_irq_data(n))!=4)return -EXDEV;
 rc=request_irq(n,wake_irq,IRQF_TRIGGER_FALLING|IRQF_NO_THREAD,"kl-wlan-wake",&falling);
 if(rc)return rc;
 pr_info("KL-GPIO irq=%d offset=4 falling enabled\n",n);
 rc=w_run(w);
 free_irq(n,&falling);
 pr_info("KL-GPIO release events=%d rc=%d\n",atomic_read(&falling),rc);
 return rc;
}
