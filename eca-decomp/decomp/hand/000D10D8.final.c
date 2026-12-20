/* hand-written: 0xD10D8 runs the tile queue (r13 - 0x6A00 up to the write pointer at r13 - 0x7FB0;
   0x9A1D8 / 0x9A278 fill it): each 16-byte entry {handler, tile address, colour, value} is called
   as handler(r3 = colour, r4 = value) with the tile address in r11 and the handler in r5 (the draft
   dropped r11 and r5). Then it resets the queue (write pointer back to the start, limit
   r13 - 0x6000 at r13 - 0x7FAC). Assembly-style frames: LR, then r16 / r17. */
#include "decomp_rt.h"

void tile_queue_run(void)
{
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr, sp0 = c->r[1], s1 = sp0 - 16u, s2 = s1 - 16u;
    WR32(s1, lr);
    WR32(s2, c->r[16]);
    WR32(s2 + 4u, c->r[17]);
    c->r[1] = s2;
    uint32_t start = c->r[13] - 0x6A00u, wptr = c->r[13] - 0x7FB0u;
    uint32_t p = start, e = RD32(wptr);
    if (__builtin_expect(e > c->r[13] - 0x6000u || e < start, 0)) {   /* past the queue's end (r13 - 0x6000) */
        extern void rt_diag(const char *fmt, ...);
        extern uint32_t g_r3d_frames;
        static unsigned n_;
        if (n_++ < 20)
            rt_diag("tile queue: write pointer %08X, past its end %08X (%d entries) at Real3D %u, interrupted at %08X\n",
                    e, c->r[13] - 0x6000u, (int32_t)(e - start) / 16, g_r3d_frames, g_where);
    }
    CMP_S(c, 0, (int32_t)p, (int32_t)e);
    if (p != e) {
        p -= 4u;
        e -= 4u;
        for (;;) {
            p += 4u; c->r[5] = RD32(p);
            p += 4u; c->r[11] = RD32(p);
            p += 4u; c->r[3] = RD32(p);
            p += 4u; c->r[4] = RD32(p);
            c->r[16] = p;
            c->r[17] = e;
            c->lr = 0xD1120u;   /* the real return address: some handlers return through lr_jump */
            call_indirect(c, c->r[5]);
            if (g_unwind == 0xD1120u)
                g_unwind = 0;
            else if (g_unwind)
                return;
            CMP_S(c, 0, (int32_t)p, (int32_t)e);
            if (!((int32_t)p < (int32_t)e))
                break;
            IRQ_POLL(c, 0xD1124u);
        }
    }
    WR32(wptr, start);
    WR32(c->r[13] - 0x7FACu, c->r[13] - 0x6000u);
    c->r[17] = RD32(s2 + 4u);
    c->r[16] = RD32(s2);
    c->r[0] = RD32(s1);
    c->lr = c->r[0];
    c->r[1] = sp0;
}

void DECOMP_BRIDGE(f_000D10D8)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD10D8u);
    tile_queue_run();
}
