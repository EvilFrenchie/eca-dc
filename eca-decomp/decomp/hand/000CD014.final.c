/* hand-written: 0xCD014 carries between two fields (clock / date arithmetic, assembly): with
   a, b, c, d, m, n = r3..r8:
     if n: s = a + b; q = s / n; r4 = s - q * n; a += q
     a += c; q2 = a / m; r5 = a - q2 * m; r6 = d + q2; r3 = a
   (signed divw; the recompiler's divide by zero gives 0, kept). Ghidra kept only r3 = a + c and
   the first division. r16 / r17 are saved in a 16-byte frame; r0 and r17's last values are left as
   the original leaves them (r17 is restored). */
#include "decomp_rt.h"

uint32_t clock_carry(uint32_t a, uint32_t b, uint32_t cc, uint32_t d, uint32_t m, uint32_t n)
{
    cpu_t *c = g_cpu;
    uint32_t sp = c->r[1] - 16u;
    WR32(sp, c->r[16]);
    WR32(sp + 4u, c->r[17]);
    c->r[4] = b; c->r[7] = m; c->r[8] = n;   /* as left when called with C arguments */
    CMP_S(c, 0, (int32_t)n, 0);
    if (n) {
        uint32_t s = a + b;
        uint32_t q = (uint32_t)((int32_t)s / (int32_t)n);
        c->r[0] = (uint32_t)((int32_t)q * (int32_t)n);
        c->r[4] = s - c->r[0];
        a += q;
    }
    a += cc;
    uint32_t q2 = m ? (uint32_t)((int32_t)a / (int32_t)m) : 0;
    c->r[0] = (uint32_t)((int32_t)q2 * (int32_t)m);
    c->r[5] = a - c->r[0];
    c->r[6] = d + q2;
    c->r[17] = RD32(sp + 4u);
    c->r[16] = RD32(sp);
    return a;
}

void DECOMP_BRIDGE(f_000CD014)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCD014u);
    c->r[3] = clock_carry(c->r[3], c->r[4], c->r[5], c->r[6], c->r[7], c->r[8]);
}
