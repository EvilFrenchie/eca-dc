/* hand-written: 0xBB334 appends { value, obj->word48 } to the object's queue (up to 7 entries of 8
   bytes from +60; the count at +124). A full queue is fatal: it sets the text colour (0xD94FC),
   prints the error message at 0x143D70 (0xD92BC, printf-style) and stops there, still taking
   interrupts (Ghidra dropped that loop as a "do nothing" infinite loop, so the draft could not be
   converted). */
#include "decomp_rt.h"

void obj_queue_push(uint32_t obj, uint32_t value)
{
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0xBB334, DRET_ = 0xBB336 };
    cpu_t *c = g_cpu;
    GFRAME(16);
    WR32(sp0_ - 16u, sp0_);
    WR32(sp0_ + 4u, c->lr);
    if ((int32_t)RD32(obj + 124u) == 7) {
        uint32_t lr = c->lr;
        c->r[3] = 20; c->r[4] = 20;
        c->lr = DRET_;
        f_000D94FC(c);
        if (g_unwind) { c->lr = lr; return; }
        c->r[3] = 0x143D70u;
        c->cr &= ~(1u << (31 - 6));   /* crclr 6: no floating-point arguments (varargs) */
        c->lr = DRET_;
        f_000D92BC(c);
        if (g_unwind) { c->lr = lr; return; }
        for (;;)
            DPOLL();
    }
    WR32(obj + RD32(obj + 124u) * 8u + 64u, value);
    WR32(obj + RD32(obj + 124u) * 8u + 60u, RD32(obj + 48u));
    WR32(obj + 124u, RD32(obj + 124u) + 1u);
}

void DECOMP_BRIDGE(f_000BB334)(cpu_t *c)
{
    TRACE_ENTER(c, 0xBB334u);
    obj_queue_push((uint32_t)c->r[3], (uint32_t)c->r[4]);
}
