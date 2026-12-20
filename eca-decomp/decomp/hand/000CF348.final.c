/* hand-written: 0xCF348 (kernel, Real3D) builds the current node's viewport: called by 0xCFC20
   with r16 = its dirty flags, r18 = the node buffer (0x1E043C) and r19 = a scratch word (0x1E02F0);
   every float goes into the buffer little-endian through r19. The viewport position and size
   (0x1E0368 / 0x1E0364, origins 0x1E0370 / 0x1E036C) are scaled by the constants at 0x170AF8 /
   0x170AFC into fixed-point fields at +104 (14 + 14 bits) and +80 (12 + 12 bits, size - 1).
   Flag 30 set: a frustum from four angles (0x1E0354 / 58 / 5C / 60, through 0xCBEE0 to tangents):
   inverse widths at +32 / +36, centre offsets at +44 / +40, the field-of-view radius at +12 (via
   0xCC4A0), and each side's normal (0xCBD28: sine / cosine) at +48 .. +76; a side's slope uses the
   angle difference when the angles straddle the constant at 0x1500. Flag clear: a symmetric
   frustum from one angle (0x1E0350, halved) and the aspect ratio. Kernel assembly (no C
   convention): f12-f19 saved and restored as floats in three 16-byte frames, the fctiwz results
   go through the stack below r1 (stfiwx), and r0 / r2-r4 / f0-f2 / CR0 end as the original. */
#include "decomp_rt.h"

#define SDA(off) (c->r[13] - (off))
#define CF348_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)

static void cf348_out(cpu_t *c, fpr_t v, uint32_t off)   /* stfs to r19, lwbrx, stw to r18 + off */
{
    mem_wf32(c->r[19], (float)v);
    c->r[0] = BSWAP32(RD32(c->r[19]));
    WR32(c->r[18] + off, c->r[0]);
}
static void cf348_toint(cpu_t *c)   /* fctiwz f0,f13; stfiwx below r1; lwz r3 */
{
    c->f[0] = fctiwz(c->f[13]);
    c->r[1] -= 16u;
    WR32(c->r[1], FPR_INT_BITS(c->f[0]));
    c->r[3] = RD32(c->r[1]);
    c->r[1] += 16u;
}
static void cf348_patch(cpu_t *c, uint32_t off, uint32_t v, uint32_t mask)   /* lwbrx, rlwimi, stwbrx */
{
    c->r[2] = c->r[18] + off;
    c->r[0] = BSWAP32(RD32(c->r[2]));
    c->r[0] = (v & mask) | (c->r[0] & ~mask);
    WR32(c->r[2], BSWAP32(c->r[0]));
}

void r3d_build_viewport(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[1] -= 16u;
    c->r[0] = c->lr;
    WR32(c->r[1], c->r[0]);
    c->r[1] -= 16u;
    for (int k = 0; k < 4; k++)
        mem_wf32(c->r[1] + 4u * (uint32_t)k, (float)c->f[12 + k]);
    c->r[1] -= 16u;
    for (int k = 0; k < 4; k++)
        mem_wf32(c->r[1] + 4u * (uint32_t)k, (float)c->f[16 + k]);
    /* the viewport in fixed point */
    c->r[2] = 0x170000u;
    c->f[12] = mem_rf32(0x170AF8u);
    c->f[14] = mem_rf32(SDA(0x7C98u));
    c->f[13] = RS(c->f[12] * c->f[14]);
    cf348_toint(c);
    cf348_patch(c, 104u, ROTL32(c->r[3], 16), 0x3FFF0000u);
    c->f[15] = mem_rf32(SDA(0x7C9Cu));
    c->f[13] = RS(c->f[12] * c->f[15]);
    cf348_toint(c);
    cf348_patch(c, 104u, c->r[3], 0x3FFFu);
    c->f[12] = mem_rf32(SDA(0x7C90u));
    c->f[14] = RS(c->f[12] - c->f[14]);
    c->f[12] = mem_rf32(SDA(0x7C94u));
    c->f[15] = RS(c->f[12] - c->f[15]);
    c->r[2] = 0x170000u;
    c->f[12] = mem_rf32(0x170AFCu);
    c->f[13] = RS(c->f[12] * c->f[14]);
    cf348_toint(c);
    cf348_patch(c, 80u, ROTL32(c->r[3], 16), 0x0FFF0000u);
    c->f[13] = RS(c->f[12] * c->f[15]);
    cf348_toint(c);
    c->r[3] -= 1u;
    cf348_patch(c, 80u, c->r[3], 0xFFFu);
    c->r[0] = ROTL32(c->r[16], 1) & 0x80000000u;
    CR0_SET(c, (int32_t)c->r[0]);
    if (c->r[0] != 0u) {
        /* flag 30: a frustum from four angles */
        c->r[3] = RD32(SDA(0x7CACu));
        CF348_CALL(0xCF458u, f_000CBEE0);
        c->f[16] = c->f[1];
        c->r[3] = RD32(SDA(0x7CA8u));
        CF348_CALL(0xCF464u, f_000CBEE0);
        c->f[17] = c->f[1];
        c->r[3] = RD32(SDA(0x7CA4u));
        CF348_CALL(0xCF470u, f_000CBEE0);
        c->f[18] = c->f[1];
        c->r[3] = RD32(SDA(0x7CA0u));
        CF348_CALL(0xCF47Cu, f_000CBEE0);
        c->f[19] = c->f[1];
        c->f[12] = RS(c->f[16] - c->f[17]);
        c->f[13] = RS(c->f[18] - c->f[19]);
        c->f[12] = RS(FONE / c->f[12]);
        c->f[13] = RS(FONE / c->f[13]);
        cf348_out(c, c->f[12], 32u);
        cf348_out(c, c->f[13], 36u);
        c->f[1] = RS(c->f[17] * c->f[12]);
        c->f[2] = RS(c->f[19] * c->f[13]);
        c->f[1] = -c->f[1];
        c->f[2] = -c->f[2];
        cf348_out(c, c->f[1], 44u);
        cf348_out(c, c->f[2], 40u);
        int fast = 0;
        c->f[1] = mem_rf32(0x1500u);
        FCMP(c, 0, c->f[17], c->f[1]);
        if ((c->cr >> 31) & 1u) {            /* f17 < k */
            FCMP(c, 0, c->f[16], c->f[1]);
            if ((c->cr >> 30) & 1u) {        /* f16 > k */
                c->f[12] = RS(c->f[12] * c->f[15]);
                c->f[12] = RS(FONE / c->f[12]);
                fast = 1;
            }
        }
        if (!fast) {
            c->r[3] = RD32(SDA(0x7CACu));
            c->r[4] = RD32(SDA(0x7CA8u));
            c->r[3] = c->r[3] - c->r[4];
            CF348_CALL(0xCF500u, f_000CBEE0);
            c->f[12] = c->f[1];
            c->f[12] = RS(c->f[12] / c->f[15]);
        }
        fast = 0;
        c->f[1] = mem_rf32(0x1500u);
        FCMP(c, 0, c->f[19], c->f[1]);
        if ((c->cr >> 31) & 1u) {            /* f19 < k */
            FCMP(c, 0, c->f[18], c->f[1]);
            if ((c->cr >> 30) & 1u) {        /* f18 > k */
                c->f[13] = RS(c->f[13] * c->f[14]);
                c->f[13] = RS(FONE / c->f[13]);
                fast = 1;
            }
        }
        if (!fast) {
            c->r[3] = RD32(SDA(0x7CA4u));
            c->r[4] = RD32(SDA(0x7CA0u));
            c->r[3] = c->r[3] - c->r[4];
            CF348_CALL(0xCF538u, f_000CBEE0);
            c->f[13] = c->f[1];
            c->f[13] = RS(c->f[13] / c->f[14]);
        }
        c->f[12] = RS(c->f[12] * c->f[12]);
        c->f[13] = RS(c->f[13] * c->f[13]);
        c->f[12] = RS(c->f[12] + c->f[13]);
        c->f[1] = c->f[12];
        CF348_CALL(0xCF554u, inv_sqrt_full_ppc);
        c->f[12] = c->f[1];
        cf348_out(c, c->f[12], 12u);
        static const struct { uint32_t sda, ra, a, b; int neg_sin; } sides[4] = {
            { 0x7CA8u, 0xCF56Cu, 48u, 52u, 1 }, { 0x7CA0u, 0xCF598u, 56u, 60u, 1 },
            { 0x7CACu, 0xCF5C4u, 64u, 68u, 0 }, { 0x7CA4u, 0xCF5F0u, 72u, 76u, 0 },
        };
        for (int k = 0; k < 4; k++) {
            c->r[3] = RD32(SDA(sides[k].sda));
            CF348_CALL(sides[k].ra, sin_cos16_ppc);
            c->f[12] = c->f[1];
            c->f[13] = c->f[2];
            if (sides[k].neg_sin)
                c->f[12] = -c->f[12];
            else
                c->f[13] = -c->f[13];
            cf348_out(c, c->f[12], sides[k].a);
            cf348_out(c, c->f[13], sides[k].b);
        }
    } else {
        /* a symmetric frustum from one angle and the aspect ratio */
        c->r[3] = RD32(SDA(0x7CB0u));
        c->r[3] = ROTL32(c->r[3], 31) & 0x7FFFFFFFu;
        CF348_CALL(0xCF624u, f_000CBEE0);
        c->f[16] = c->f[1];
        c->f[12] = RS(c->f[14] / c->f[15]);
        c->f[18] = RS(c->f[16] * c->f[12]);
        c->f[13] = mem_rf32(0x1508u);
        c->f[12] = RS(c->f[13] / c->f[16]);
        c->f[13] = RS(c->f[13] / c->f[18]);
        cf348_out(c, c->f[12], 32u);
        cf348_out(c, c->f[13], 36u);
        c->f[1] = mem_rf32(0x1508u);
        cf348_out(c, c->f[1], 44u);
        cf348_out(c, c->f[1], 40u);
        c->f[12] = RS(c->f[12] * c->f[15]);
        c->f[13] = RS(c->f[13] * c->f[14]);
        c->f[12] = RS(FONE / c->f[12]);
        c->f[13] = RS(FONE / c->f[13]);
        c->f[12] = RS(c->f[12] * c->f[12]);
        c->f[13] = RS(c->f[13] * c->f[13]);
        c->f[12] = RS(c->f[12] + c->f[13]);
        c->f[1] = c->f[12];
        CF348_CALL(0xCF694u, inv_sqrt_full_ppc);
        c->f[12] = c->f[1];
        cf348_out(c, c->f[12], 12u);
        c->r[3] = RD32(SDA(0x7CB0u));
        c->r[3] = ROTL32(c->r[3], 31) & 0x7FFFFFFFu;
        CF348_CALL(0xCF6B0u, sin_cos16_ppc);
        c->f[12] = c->f[1];
        c->f[13] = c->f[2];
        cf348_out(c, c->f[12], 64u);
        cf348_out(c, c->f[12], 48u);
        cf348_out(c, c->f[13], 52u);
        c->f[13] = -c->f[13];
        cf348_out(c, c->f[13], 68u);
        c->f[1] = c->f[18];
        CF348_CALL(0xCF6F4u, atan16_ppc);
        CF348_CALL(0xCF6F8u, sin_cos16_ppc);
        c->f[12] = c->f[1];
        c->f[13] = c->f[2];
        cf348_out(c, c->f[12], 72u);
        cf348_out(c, c->f[12], 56u);
        cf348_out(c, c->f[13], 60u);
        c->f[13] = -c->f[13];
        cf348_out(c, c->f[13], 76u);
    }
    for (int k = 3; k >= 0; k--)
        c->f[16 + k] = mem_rf32(c->r[1] + 4u * (uint32_t)k);
    c->r[1] += 16u;
    for (int k = 3; k >= 0; k--)
        c->f[12 + k] = mem_rf32(c->r[1] + 4u * (uint32_t)k);
    c->r[1] += 16u;
    c->r[0] = RD32(c->r[1]);
    c->lr = c->r[0];
    c->r[1] += 16u;
    if (c->lr != lr0)
        lr_jump(c);
}

void DECOMP_BRIDGE(f_000CF348)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCF348u);
    r3d_build_viewport();
}
