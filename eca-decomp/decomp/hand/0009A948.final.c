/* hand-written: 0x9A948 queues a 16-byte message {a, b, n, d} in the 128-entry ring at 0x2B03BC
   (write offset at r13 - 0x7F88, masked to 0x7FF; count at r13 - 0x7F8C). While the ring holds 127
   it waits, polling interrupts at 0x9A98C: frame pacing (AT_FRAME_SYNC) watches that address.
   The update runs between 0xCD708 and 0xCD6D0 (interrupts off / on). Returns a + 2n in r3 and leaves
   b + 4n in r4, n in r5 (the caller 0x9A80C walks its source and destination on).
   Assembly-style frames as the original: two 16-byte frames, LR and r16-r18 in the first, r19-r22
   in the second, r1 lowered while it waits so interrupt frames land where they do there. */
#include "decomp_rt.h"

uint32_t copy_queue_push(uint32_t a, uint32_t b, uint32_t n, uint32_t d)
{
    enum { DFUNC_ = 0x9A948, DRET_ = 0x9A948 | 2 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    c->r[1] -= 16u;
    uint32_t sp1 = c->r[1];
    WR32(sp1, lr);
    WR32(sp1 + 4u, c->r[16]);
    WR32(sp1 + 8u, c->r[17]);
    WR32(sp1 + 12u, c->r[18]);
    c->r[1] -= 16u;
    uint32_t sp2 = c->r[1];
    WR32(sp2, c->r[19]);
    WR32(sp2 + 4u, c->r[20]);
    WR32(sp2 + 8u, c->r[21]);
    WR32(sp2 + 12u, c->r[22]);
    uint32_t count = c->r[13] - 0x7F8Cu, wpos = c->r[13] - 0x7F88u;
    for (;;) {
        uint32_t k = RD32(count);
        CMP_S(c, 0, (int32_t)k, 127);
        if (k != 127u)
            break;
        IRQ_WAIT(c, 0x9A98Cu);
    }
    c->lr = DRET_;
    irq_off_ppc(c);   /* interrupts off */
    if (g_unwind)
        return c->r[3];
    uint32_t pos = RD32(wpos);
    uint32_t e = 0x2B03BCu + pos;
#ifdef ECA_TSLOG
    { extern uint32_t g_r3d_frames, g_irq_delivered; extern void rt_diag(const char *fmt, ...);
      if (b - 0xF1100000u < 0x20000u) rt_diag("CQPUSH dst %08X n %u count %u bankstate %02X d %X f %u irq %u\n", b, n, RD32(count), RD8(0x1E0061u), d, g_r3d_frames, g_irq_delivered); }
#endif
    WR32(e, a);
    WR32(e + 4u, b);
    WR32(e + 8u, n);
    WR32(e + 12u, d);
    if (b - 0xF1100000u < 0x20000u && (RD8(0x1E0061u) & 0x8Fu) == (d & 0xFu)) {
        /* TileGen palette entries, read now from the bank the queue will read them from: shown at
           once (runtime/tilegen.c, tilegen_palette_preview; the queue still copies them) */
        extern void tilegen_palette_preview(uint32_t index, uint32_t c);
        for (uint32_t j = 0; j < n; j++)
            tilegen_palette_preview(((b - 0xF1100000u) >> 2) + j, RD16(a + 2u + 2u * j));
    }
    pos = (pos + 16u) & 0x7FFu;
    CR0_SET(c, (int32_t)pos);
    WR32(wpos, pos);
    WR32(count, RD32(count) + 1u);
    a += n << 1;
    b += n << 2;
    c->r[6] = n << 2;
    c->lr = DRET_;
    irq_restore_ppc(c);   /* interrupts on */
    if (g_unwind)
        return c->r[3];
    c->r[4] = b;
    c->r[5] = n;
    c->r[1] = sp1 + 16u;
    c->r[0] = RD32(sp1);
    c->lr = c->r[0];
    return a;
}

void DECOMP_BRIDGE(f_0009A948)(cpu_t *c)
{
    TRACE_ENTER(c, 0x9A948u);
    c->r[3] = copy_queue_push((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (uint32_t)c->r[6]);
}
