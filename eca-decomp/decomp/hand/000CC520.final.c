/* hand-written: 0xCC520 (math library) 1 / sqrt(f1) by Newton-Raphson: f4 = f2 * f1 (f2 = 0.5 by
   its callers), an estimate (frsqrte; here the exact value, as the recompiled code uses), then
   three steps y = y * (f3 - y * y * f4) with f3 = 1.5, each fnmsub fused as the machine code's.
   Leaves f1 (the result), f4 and f5 as the original. Ghidra's draft says SQRT for the estimate. */
#include "decomp_rt.h"
#if defined(__sh__) && defined(MATHLIB_FAST)
#include <sh4zam/shz_scalar.h>   /* the estimate by FSRRA (the -Os build called newlib's bit-by-bit sqrtf) */
#endif

double_t_ inv_sqrt_newton(void)
{
    cpu_t *c = g_cpu;
    c->f[4] = (c->f[2] * c->f[1]);
#if defined(__sh__) && defined(MATHLIB_FAST)
    c->f[1] = shz_inv_sqrtf_fsrra(c->f[1]);   /* then the same three Newton steps */
#else
    c->f[1] = (FONE / FSQRT(c->f[1]));
#endif
    for (int k = 0; k < 3; k++) {
        c->f[5] = (c->f[1] * c->f[1]);
        c->f[5] = (-FMA3(c->f[5], c->f[4], -c->f[3]));
        c->f[1] = (c->f[1] * c->f[5]);
    }
    return c->f[1];
}

void DECOMP_BRIDGE(f_000CC520)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCC520u);
    c->f[1] = (fpr_t)inv_sqrt_newton();
}
