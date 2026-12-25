/* SPDX-License-Identifier: GPL-2.0-only */
static int adc_mc(unsigned long adc, long *mc)
{
 if (adc < 464 || adc > 780)
  return -ERANGE;
 *mc = ((long)adc - 464) * 165000 / (780 - 464) - 40000;
 return 0;
}
