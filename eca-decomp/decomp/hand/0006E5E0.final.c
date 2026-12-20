/* hand-written: 0x6E5E0 steps the counter at 0x1F0330 through 0, 1, 2 ((n + 1) % 3, signed: mulhw by
   0x55555556) and leaves the new value in r3. It is reached through a table (0x12F6F8) whose caller
   reads r3, which the draft (void) did not keep. Also leaves r10 = 0x1F0000, r9 = the sign word,
   r0 = 3 * quotient, as the original. */
#include "decomp_rt.h"

uint32_t counter_step3(void)
{
    cpu_t *c = g_cpu;
    int32_t n = (int32_t)RD32(COUNTER3) + 1;
    int32_t q = n / 3;
    c->r[10] = 0x1F0000u;
    c->r[9] = (uint32_t)(n >> 31);
    c->r[0] = (uint32_t)(q * 3);
    WR32(COUNTER3, (uint32_t)(n - q * 3));
    return (uint32_t)(n - q * 3);
}

void DECOMP_BRIDGE(f_0006E5E0)(cpu_t *c)
{
    TRACE_ENTER(c, 0x6E5E0u);
    c->r[3] = counter_step3();
}
