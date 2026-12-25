// SPDX-License-Identifier: GPL-2.0
/* Accept only the two idle transfer/task list layouts from KLVV firmware.
 * Controller has 32 transfer slots and 8 task slots, 32 and 80 bytes each.
 * This check does not touch or dereference the firmware lists. */
static inline int kl_list_gap(unsigned int lo, unsigned int hi,
			      unsigned int task, unsigned int task_hi)
{
	if (hi || task_hi || !lo || (lo & 1023U) || (task & 1023U) ||
	    task <= lo || task > 0xffffffffU - 1023U)
		return 0;
	return task - lo == 4096U || task - lo == 8192U ? (int)(task - lo) : 0;
}
