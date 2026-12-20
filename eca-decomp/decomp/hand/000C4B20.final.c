/* hand-written: 0xC4B20 (Real3D JTAG: one clock) drives the JTAG pins in system register 0x0C:
   TDI (r3 bit 0 -> bit 5), TMS (r4 bit 0 -> bit 2), TRST high (bit 7), first with TCK low, then
   high after the delay 0xC4C7C, and returns TDO (register 0x10, bit 5) as read before the rising
   edge. Unoptimised code: it keeps everything as bytes in its 48-byte frame (r31 + 8 TDI, + 9 TMS,
   + 10 TMS bit, + 11 TCK bit, + 12 TDI bit, + 13 TDO, + 14 TRST bit), and its caller's caller
   0xC4C9C later reads a word there before writing it (its first TDI bit): the converted version
   kept these in C variables, so the stale word differed and the Real3D ID check failed on the
   Dreamcast, depending on timing. This writes the same frame bytes and leaves the registers as the
   original does (r26-r31 changed during the delay call, restored after). */
#include "decomp_rt.h"

uint32_t jtag_clock(uint32_t tdi, uint32_t tms)
{
    cpu_t *c = g_cpu;
    const uint32_t sp0 = c->r[1], f = sp0 - 48u, lr = c->lr;
    const uint32_t r26 = c->r[26], r27 = c->r[27], r28 = c->r[28], r29 = c->r[29], r31 = c->r[31];
    WR32(f, sp0);
    WR32(f + 24u, r26);
    WR32(f + 28u, r27);
    WR32(f + 32u, r28);
    WR32(f + 36u, r29);
    WR32(f + 40u, c->r[30]);
    WR32(f + 44u, r31);
    WR32(f + 52u, lr);
    c->r[1] = f;
    c->r[31] = f;
    c->r[28] = tdi;
    c->r[29] = tms;
    c->r[27] = tdi;
    c->r[26] = tms;
    WR8(f + 8u, tdi);
    WR8(f + 9u, tms);
    WR8(f + 10u, (RD8(f + 9u) & 1u) << 2);    /* TMS */
    WR8(f + 12u, (RD8(f + 8u) & 1u) << 5);    /* TDI */
    WR8(f + 14u, 0x80u);                      /* TRST high */
    WR8(f + 11u, 0u);                         /* TCK low */
    uint32_t v = RD8(f + 10u) | RD8(f + 11u) | RD8(f + 12u) | RD8(f + 14u);
    WR8(0xFE10000Cu, v);
    WR8(f + 13u, RD8(0xFE100010u) & 0x20u);   /* TDO */
    WR8(f + 13u, RD8(f + 13u) >> 5);
    c->lr = 0xC4C04u;
    f_000C4C7C(c);
    if (g_unwind == 0xC4C04u)
        g_unwind = 0;
    else if (__builtin_expect(g_unwind != 0, 0))
        return c->r[3];
    WR8(f + 11u, 0x40u);                      /* TCK high */
    v = RD8(f + 10u) | RD8(f + 11u) | RD8(f + 12u) | RD8(f + 14u);
    c->r[9] = 0xFE10000Cu;
    c->r[10] = v;
    WR8(0xFE10000Cu, v);
    c->r[3] = RD8(f + 13u);
    c->r[11] = sp0;
    c->r[0] = lr;
    c->lr = lr;
    c->r[26] = r26;
    c->r[27] = r27;
    c->r[28] = r28;
    c->r[29] = r29;
    c->r[31] = r31;
    c->r[1] = sp0;
    return c->r[3];
}

void DECOMP_BRIDGE(f_000C4B20)(cpu_t *c)
{
    TRACE_ENTER(c, 0xC4B20u);
    c->r[3] = jtag_clock(c->r[3], c->r[4]);
}
