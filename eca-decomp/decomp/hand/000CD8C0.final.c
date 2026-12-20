/* hand-written: 0xCD8C0, the decrementer interrupt handler (the frame tick). Reloads DEC from
   r13 - 0x7FCC, runs the tick routines 0xCDB7C, 0xCDBDC, 0xCDC6C (inputs) and 0xCDA30, then the
   callback at r13 - 0x7FE8 if one is set (called with the real return address 0xCD8F4: handlers may
   return through lr_jump), counts the tick in the byte at r13 - 0x7FC8 (what the frame syncs wait
   on) and acknowledges: writes 2 to the interrupt controller (0xF1180010, byte-reversed) until bit
   1 of 0xFE100018 clears, polling interrupts at 0xCD928 as the original. Its frame is a plain
   addi r1, -16 (no back chain) holding LR. Leaves r2 = the callback, r4 = 2, r5 = 0xF1180010. */
#include "decomp_rt.h"

void frame_tick_irq(void)
{
    enum { DFUNC_ = 0xCD8C0, DRET_ = 0xCD8C0 | 2 };
    cpu_t *c = g_cpu;
    c->r[3] = RD32(c->r[13] - 0x7FCCu);
    spr_write(c, 22, c->r[3]);
    uint32_t lr = c->lr, sp0 = c->r[1], sp = sp0 - 16u;
    c->r[1] = sp;
    c->r[0] = lr;
    WR32(sp, lr);
    static void (*const tick[4])(cpu_t *) = { f_000CDB7C, f_000CDBDC, f_000CDC6C, r3d_read_status_ppc };
    for (int k = 0; k < 4; k++) {
        c->lr = DRET_;
        tick[k](c);
        if (g_unwind)
            return;
    }
    c->r[2] = RD32(c->r[13] - 0x7FE8u);
    CMP_S(c, 0, (int32_t)c->r[2], 0);
    if (c->r[2]) {
        c->lr = 0xCD8F4u;
        call_indirect(c, c->r[2]);
        if (g_unwind == 0xCD8F4u)
            g_unwind = 0;
        else if (g_unwind)
            return;
    }
    c->r[0] = RD32(sp);
    c->lr = c->r[0];
    c->r[1] = sp0;
    uint32_t tickb = c->r[13] - 0x7FC8u;
    c->r[3] = RD8(tickb) + 1u;
    WR8(tickb, c->r[3]);
    c->r[4] = 2u;
    c->r[5] = 0xF1180010u;
    for (;;) {
        WR32(0xF1180010u, BSWAP32(2u));
        c->r[3] = RD8(0xFE100018u) & 2u;
        CR0_SET(c, (int32_t)c->r[3]);
        if (!c->r[3])
            break;
        IRQ_POLL(c, 0xCD928u);
    }
}

void DECOMP_BRIDGE(f_000CD8C0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCD8C0u);
    frame_tick_irq();
}
