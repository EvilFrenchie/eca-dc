/* hand-written: 0x298C0 picks one of four slots of an object's part list (obj + 0x30 -> base,
   slots of 0x120 bytes from base + 0x158) with 0xC3C10() % 10 (values 4-9: nothing), loads the
   matrix at 0x39B898 (0xCB64C), and calls the handler for the slot's kind (0x2A750 of its word at
   +0x4C) from the table at 0xF6D58 (12-byte entries; none: nothing) with (base, slot, index) and,
   in r6, the kind: the draft passed three arguments, so the handler got a stale r6. CR bit 6 is
   cleared before the call (the varargs convention), as the original does. */
#include "decomp_rt.h"

void obj_part_pick(uint32_t obj)
{
    enum { DFUNC_ = 0x298C0, DRET_ = 0x298C0 | 2 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr, s29 = c->r[29], s30 = c->r[30], s31 = c->r[31];
    GFRAME(32);
    WR32(sp0_ - 32u, sp0_);
    WR32(sp0_ - 12u, s29);
    WR32(sp0_ - 8u, s30);
    WR32(sp0_ - 4u, s31);
    WR32(sp0_ + 4u, lr);
    uint32_t base = RD32(obj + 48u);
    c->r[29] = base;
    c->lr = DRET_;
    rng_next_ppc(c);
    if (g_unwind)
        return;
    int32_t v = (int32_t)c->r[3];
    int32_t m = v - (v / 10) * 10;   /* mulhw by 0x66666667, srawi 2, minus the sign: C's / and % */
    c->r[30] = (uint32_t)m;
    CMP_S(c, 1, m, 3);
    if (m <= 3) {
        c->r[3] = 0x39B898u;
        c->lr = DRET_;
        mtx_load_ppc(c);
        if (g_unwind)
            return;
        for (int32_t i = 0;; i++) {
            c->r[31] = (uint32_t)i;
            CMP_S(c, 1, i, 3);
            if (i > 3)
                break;
            CMP_S(c, 1, i, m);
            if (i == m) {
                uint32_t slot = base + (uint32_t)i * 288u + 344u;
                c->r[30] = slot;
                c->r[3] = RD32(slot + 76u);
                c->lr = DRET_;
                bit_number_ppc(c);
                if (g_unwind)
                    return;
                uint32_t kind = c->r[3];
                uint32_t fn = RD32(0xF6D58u + kind * 12u);
                CMP_S(c, 1, (int32_t)fn, 0);
                if (fn) {
                    c->r[3] = base;
                    c->r[4] = slot;
                    c->r[5] = (uint32_t)i;
                    c->r[6] = kind;
                    CRBIT_SET(c, 6, 0);
                    c->lr = 0x29978u;   /* the real return address (handlers may return through lr_jump) */
                    call_indirect(c, fn);
                    if (g_unwind == 0x29978u)
                        g_unwind = 0;
                    else if (g_unwind)
                        return;
                }
                break;
            }
            IRQ_POLL(c, 0x2992Cu);
        }
    }
    c->r[29] = s29;
    c->r[30] = s30;
    c->r[31] = s31;
    c->r[0] = lr;
    c->lr = lr;
}

void DECOMP_BRIDGE(f_000298C0)(cpu_t *c)
{
    TRACE_ENTER(c, 0x298C0u);
    obj_part_pick((uint32_t)c->r[3]);
}
