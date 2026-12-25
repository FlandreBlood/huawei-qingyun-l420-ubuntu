/* Halted xHCI only. Never reset a running, inaccessible or not-ready host. */
enum handoff_result { STOP, REGISTER, RESET };
static inline enum handoff_result handoff(unsigned int st, unsigned int cmd, int recover)
{
 if (st == ~0U || cmd == ~0U || !(st & 1) || (st & 0x804) || (cmd & 3))
  return STOP;
 if (st & 0x1000)
  return recover ? RESET : STOP;
 return REGISTER;
}
