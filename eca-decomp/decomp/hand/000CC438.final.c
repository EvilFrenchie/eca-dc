/* hand-written: 0xCC438 calls 0xCC4A0 (f1 in, f1 out) keeping f5-f11 for its assembly callers: they
   go through single-precision stores in two stacked 16-byte frames (so they come back rounded to
   single), under a 16-byte frame holding LR. The C version dropped the saves. */
#include "decomp_rt.h"
#if defined(__sh__) && defined(MATHLIB_FAST)
#include <sh4zam/shz_scalar.h>
#endif

/* Fast path for a positive normal x (the usual case): 0xCC4A0 and 0xCC520 done here, with every
   register they and this wrapper leave (f1-f11, r0, r3, LR, CR0/CR1) and the same words in the
   guest stack (a later callee may read them as uninitialised locals), stored through the frame's
   host address, without the reloads and the calls. */
static inline int cc438_fast(cpu_t *c, double_t_ x)
{
    const float xs = (float)x;
    uint32_t b;
    __builtin_memcpy(&b, &xs, 4);
    if (b - 0x00800000u >= 0x7F000000u)           /* zero, denormal, negative, infinity or NaN */
        return 0;
    const uint32_t lr = c->lr, sp0 = c->r[1];
    const float f5 = (float)c->f[5], f6 = (float)c->f[6], f7 = (float)c->f[7], f8 = (float)c->f[8];
    const float f9 = (float)c->f[9], f10 = (float)c->f[10], f11 = (float)c->f[11];
    uint8_t *p = gframe_ptr(sp0, 48u);
    if (__builtin_expect(p != 0, 1)) {             /* p = the host address of sp0 */
        RW(p - 16)->w = lr;
        RW(p - 32)->w = F2BITS(f5); RW(p - 28)->w = F2BITS(f6); RW(p - 24)->w = F2BITS(f7); RW(p - 20)->w = F2BITS(f8);
        RW(p - 48)->w = F2BITS(f9); RW(p - 44)->w = F2BITS(f10); RW(p - 40)->w = F2BITS(f11);
    } else {
        mem_w32(sp0 - 16u, lr);
        mem_wf32(sp0 - 32u, f5); mem_wf32(sp0 - 28u, f6); mem_wf32(sp0 - 24u, f7); mem_wf32(sp0 - 20u, f8);
        mem_wf32(sp0 - 48u, f9); mem_wf32(sp0 - 44u, f10); mem_wf32(sp0 - 40u, f11);
    }
    c->f[9] = f9; c->f[10] = f10; c->f[11] = f11;
    c->f[1] = RS(x);                               /* 0xCC4A0 */
    CR_SETFIELD(c, 1, FPCC_OF(c->f[1]));
    CR_SETFIELD(c, 0, FPCLASS_C(c->f[1]));
    c->f[2] = mem_rf32(0x1508u);
    c->f[3] = RS(c->f[2] + c->f[2]);
    c->r[3] = 0xCC438u | 2;
    c->f[3] = RS(c->f[3] + c->f[2]);
    c->f[4] = (c->f[2] * c->f[1]);                 /* 0xCC520 */
#if defined(__sh__) && defined(MATHLIB_FAST)
    c->f[1] = shz_inv_sqrtf_fsrra(c->f[1]);
#else
    c->f[1] = (FONE / FSQRT(c->f[1]));
#endif
    for (int k = 0; k < 3; k++) {
        c->f[5] = (c->f[1] * c->f[1]);
        c->f[5] = (-FMA3(c->f[5], c->f[4], -c->f[3]));
        c->f[1] = (c->f[1] * c->f[5]);
    }
    c->f[1] = RS(c->f[1]);                         /* back in 0xCC4A0 */
    c->f[5] = f5; c->f[6] = f6; c->f[7] = f7; c->f[8] = f8;
    c->r[0] = lr;
    c->lr = lr;
    return 1;
}

double_t_ inv_sqrt(double_t_ x)
{
    enum { DFUNC_ = 0xCC438, DRET_ = 0xCC438 | 2 };
    cpu_t *c = g_cpu;
#ifndef ECA_CC438_SLOW
    if (cc438_fast(c, x))
        return (double_t_)c->f[1];
#endif
    uint32_t lr = c->lr;
    uint32_t sp0 = c->r[1], s1 = sp0 - 16u, s2 = s1 - 16u, s3 = s2 - 16u;
    WR32(s1, lr);
    for (int k = 0; k < 4; k++)
        WRF32(s2 + 4u * k, (float)c->f[5 + k]);
    for (int k = 0; k < 3; k++)
        WRF32(s3 + 4u * k, (float)c->f[9 + k]);
    c->r[1] = s3;
    c->f[1] = (fpr_t)x;
    c->lr = DRET_;
    inv_sqrt_full_ppc(c);
    if (g_unwind)
        return (double_t_)c->f[1];
    for (int k = 0; k < 3; k++)
        c->f[9 + k] = RDF32(s3 + 4u * k);
    for (int k = 0; k < 4; k++)
        c->f[5 + k] = RDF32(s2 + 4u * k);
    c->r[0] = RD32(s1);
    c->lr = c->r[0];
    c->r[1] = sp0;
    return (double_t_)c->f[1];
}

void DECOMP_BRIDGE(f_000CC438)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCC438u);
    c->f[1] = (fpr_t)inv_sqrt((double_t_)c->f[1]);
}
