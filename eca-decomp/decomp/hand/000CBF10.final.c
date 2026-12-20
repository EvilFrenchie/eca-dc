/* hand-written: 0xCBF10 (kernel math, assembly) turns f1 into an integer through the piecewise-linear
   table in ROM at 0xFF830008: |x| + 1.0 picks the segment from its exponent and top mantissa bits
   (leading ones of the bits shifted left 9, capped at 9; then 8 mantissa bits), the value is
   |x| * slope + offset (fmadds) for |x| < 1.0, else the constant at 0x170A10; the sign of x is put
   back (fnabs) and fctiw rounds to the integer returned in r3. Transliterated with its register
   effects: f1 rounded to single, f2-f5, r4-r6, r2 (on the >= 1.0 path), CR0 from its compare,
   CR2 / CR4 used and then restored from the saved CR (mtcrf 0x28). */
#include "decomp_rt.h"

uint32_t float_to_int_table(double_t_ x)
{
    cpu_t *c = g_cpu;
    c->f[1] = (fpr_t)x;
    uint32_t sp = c->r[1] - 16u;
    c->r[6] = c->cr;
    c->f[3] = RDF32(0x1504u);               /* 1.0 */
    WR32(sp + 4u, c->r[6]);
    c->f[4] = FABS(c->f[1]);
    c->f[5] = RS(c->f[3] + c->f[4]);
    WRF32(sp, (float)c->f[5]);
    c->f[1] = RS(c->f[1]);
    c->r[3] = RD32(sp);
    CR_SETFIELD(c, 4, FPCC_OF(c->f[1]));     /* frsp.: the sign of x in CR4 */
    c->r[4] = ~((c->r[3] << 9) & 0xFFFFFE00u);
    FCMP(c, 2, c->f[4], c->f[3]);            /* |x| against 1.0 in CR2 */
    c->r[4] = c->r[4] ? (uint32_t)__builtin_clz(c->r[4]) : 32u;
    CMP_S(c, 0, (int32_t)c->r[4], 9);
    c->r[5] = c->r[4] + 20u;
    if (!((c->cr >> 31) & 1)) {              /* not below 9: cap */
        c->r[4] = 9u;
        c->r[5] = 29u;
    }
    c->r[4] = ROTL32(c->r[4], 10);
    c->r[5] = ROTL32(c->r[3], c->r[5] & 31) & 0x7F8u;
    c->r[6] = 0xFF830008u;
    c->r[5] = c->r[4] + c->r[5] + c->r[6];
    c->f[2] = RDF32(c->r[5]);
    c->f[3] = RDF32(c->r[5] + 4u);
    if ((c->cr >> 23) & 1)                   /* |x| < 1.0 */
        c->f[4] = RS(FMADD_(c->f[4], c->f[2], c->f[3]));
    else {
        c->r[2] = 0x170000u;
        c->f[4] = RDF32(0x170A10u);
    }
    if ((c->cr >> 15) & 1)                   /* x negative */
        c->f[4] = -FABS(c->f[4]);
    c->f[4] = fctiw(c->f[4]);
    WR32(sp, FPR_INT_BITS(c->f[4]));
    c->r[3] = RD32(sp);
    c->r[6] = RD32(sp + 4u);
    c->cr = (c->r[6] & 0xF0F000u) | (c->cr & 0xFF0F0FFFu);
    return c->r[3];
}

void DECOMP_BRIDGE(f_000CBF10)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCBF10u);
    c->r[3] = float_to_int_table((double_t_)c->f[1]);
}
