/* hand-written: 0xCC4A0 (math library) 1 / sqrt(x) for a float: rounds f1 to single, classifies it
   (mcrfs: CR1 = FPCC, CR0's last bit = the class bit C, set for zero / denormal / NaN), then
   zero or denormal -> +infinity, NaN -> 0xCC6A8 (a tail), negative -> +infinity, +infinity -> 0,
   else 0xCC520 with f2 = 0.5 (the constant at 0x1508) and f3 = 1.5, rounded to single. The
   constants go through the stack below r1 as the original (stwu / lfs). LR waits in r3. */
#include "decomp_rt.h"

static double_t_ cc4a0_const(cpu_t *c, uint32_t bits)
{
    c->r[0] = bits;
    c->r[1] -= 16u;
    WR32(c->r[1], c->r[0]);
    c->f[1] = mem_rf32(c->r[1]);
    c->r[1] += 16u;
    return c->f[1];
}

double_t_ inv_sqrt_full(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->f[1] = RS(c->f[1]);
    CR_SETFIELD(c, 1, FPCC_OF(c->f[1]));
    CR_SETFIELD(c, 0, FPCLASS_C(c->f[1]));
    c->f[2] = mem_rf32(0x1508u);
    c->f[3] = RS(c->f[2] + c->f[2]);
    c->r[3] = c->lr;
    c->f[3] = RS(c->f[3] + c->f[2]);
    if ((c->cr >> 28) & 1u) {                 /* zero, denormal or NaN */
        if (!((c->cr >> 24) & 1u))
            return cc4a0_const(c, 0x7F800000u);
        f_000CC6A8(c);                        /* NaN: a tail */
        return c->f[1];
    }
    if (!((c->cr >> 26) & 1u))                /* not > 0 */
        return cc4a0_const(c, 0x7F800000u);
    if ((c->cr >> 24) & 1u)                   /* +infinity */
        return cc4a0_const(c, 0u);
    c->lr = 0xCC4CCu;
    inv_sqrt_newton_ppc(c);
    if (g_unwind == 0xCC4CCu)
        g_unwind = 0;
    else if (__builtin_expect(g_unwind != 0, 0))
        return c->f[1];
    c->lr = c->r[3];
    c->f[1] = RS(c->f[1]);
    if (c->lr != lr0)
        lr_jump(c);
    return c->f[1];
}

void DECOMP_BRIDGE(f_000CC4A0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCC4A0u);
    c->f[1] = (fpr_t)inv_sqrt_full();
}
