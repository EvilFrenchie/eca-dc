/* hand-written: 0xDB9F8 setjmp(r3 = buffer): saves r1, LR, XER (SO, CA), CTR, CR, r16-r31 and
   f12-f19 (as doubles) and returns 0. Its partner is 0xDBA88. When the 148-byte buffer lies in
   one allocated RAM page the words go there directly; the FPRs are converted as the prologues'
   saves are (rt.c rt_fpr_bits: no FPU precision switches on the Dreamcast). */
#include "decomp_rt.h"

uint32_t ctx_save(uint32_t buf)
{
    cpu_t *c = g_cpu;
    const uint32_t xer = (c->so << 31) | (c->ca << 29);
    uint8_t *p;
    if (buf < 0x800000u && !(buf & 3u) && (buf & 0xFFFFu) <= 0x10000u - 148u && (p = RAM_WPAGE(buf)) != 0) {
        uint32_t *w = (uint32_t *)(p + (buf & 0xFFFFu));
        w[0] = c->r[1]; w[1] = c->lr; w[2] = xer; w[3] = c->ctr; w[4] = c->cr;
        for (int r = 16; r <= 31; r++) w[5 + r - 16] = c->r[r];
        for (int f = 12; f <= 19; f++) rt_fpr_bits(c->f[f], w + 21 + 2 * (f - 12));
    } else {
        WR32(buf + 0u, c->r[1]);
        WR32(buf + 4u, c->lr);
        WR32(buf + 8u, xer);
        WR32(buf + 12u, c->ctr);
        WR32(buf + 16u, c->cr);
        for (int r = 16; r <= 31; r++)
            WR32(buf + 20u + 4u * (uint32_t)(r - 16), c->r[r]);
        for (int f = 12; f <= 19; f++)
            mem_wf64(buf + 84u + 8u * (uint32_t)(f - 12), c->f[f]);
    }
    c->r[0] = c->cr;
    c->r[3] = 0u;
    return 0u;
}

void DECOMP_BRIDGE(f_000DB9F8)(cpu_t *c)
{
    TRACE_ENTER(c, 0xDB9F8u);
    c->r[3] = ctx_save(c->r[3]);
}
