/* hand-written: 0xDBA88 longjmp(r3 = buffer, r4 = value): restores what 0xDB9F8 saved (r1, LR,
   XER, CTR, CR, r16-r31, f12-f19) and returns r4 to the saved LR, i.e. from that setjmp call: a
   non-local return, taken through lr_jump as the recompiled code does. A buffer in one RAM page
   is read directly, its doubles converted from their bits (rt.c rt_fpr_from_bits). */
#include "decomp_rt.h"

uint32_t ctx_restore(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr, buf = c->r[3];
    if (buf < 0x800000u && !(buf & 3u) && (buf & 0xFFFFu) <= 0x10000u - 148u) {
        const uint32_t *w = (const uint32_t *)RAM_RPTR(buf);
        c->r[1] = w[0]; c->lr = w[1];
        c->so = w[2] >> 31; c->ca = (w[2] >> 29) & 1u;
        c->ctr = w[3]; c->cr = w[4]; c->r[0] = w[4];
        for (int r = 16; r <= 31; r++) c->r[r] = w[5 + r - 16];
        for (int f = 12; f <= 19; f++) c->f[f] = rt_fpr_from_bits(w + 21 + 2 * (f - 12));
    } else {
        c->r[1] = RD32(buf + 0u);
        c->r[0] = RD32(buf + 4u);
        c->lr = c->r[0];
        c->r[0] = RD32(buf + 8u);
        c->so = c->r[0] >> 31;
        c->ca = (c->r[0] >> 29) & 1u;
        c->r[0] = RD32(buf + 12u);
        c->ctr = c->r[0];
        c->r[0] = RD32(buf + 16u);
        c->cr = c->r[0];
        for (int r = 16; r <= 31; r++)
            c->r[r] = RD32(buf + 20u + 4u * (uint32_t)(r - 16));
        for (int f = 12; f <= 19; f++)
            c->f[f] = mem_rf64(buf + 84u + 8u * (uint32_t)(f - 12));
    }
    c->r[3] = c->r[4];
    if (c->lr != lr0)
        lr_jump(c);
    return c->r[3];
}

void DECOMP_BRIDGE(f_000DBA88)(cpu_t *c)
{
    TRACE_ENTER(c, 0xDBA88u);
    c->r[3] = ctx_restore();
}
