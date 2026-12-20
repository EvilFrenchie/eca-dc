/* hand-written: 0xD2FE0 is a bare blr (a stub: the routine after it, 0xD2FE4, is separate). Its
   caller passes two arguments and reads r3 afterwards, which is the first argument, untouched. */
#include "decomp_rt.h"

uint32_t stub_return_arg(uint32_t a, uint32_t b)
{
    (void)b;
    return a;
}

void DECOMP_BRIDGE(f_000D2FE0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD2FE0u);
    c->r[3] = stub_return_arg((uint32_t)c->r[3], (uint32_t)c->r[4]);
}
