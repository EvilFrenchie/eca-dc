/* hand-written: 0x74E30 loads entry i of the table at 0x3AEAF4 (8 little-endian floats, byte-swapped
   into a stack buffer) and returns all eight in f1-f8, f2 / f4 / f6 / f8 replaced by
   f1 + 1/f2, f3 + 1/f4, ... (four ranges given as start and 1/span). Assembly-style: f9 / f10 go
   through single-precision stores (so they come back rounded to single), r25 / r26 / r29-r31 are
   saved in stacked 16-byte frames, r2 is left at the end of the entry. The C convention returns f1
   only: callers read f2-f8 as left here (0x74F0C, 0x747E4's extraout_f2..). */
#include "decomp_rt.h"

double_t_ table8_load(uint32_t idx)
{
    cpu_t *c = g_cpu;
    uint32_t sp = c->r[1];
    uint32_t fsave = sp - 16u, rsave = fsave - 16u, buf = rsave - 32u, low = buf - 16u;
    WRF32(fsave, (float)c->f[9]);
    WRF32(fsave + 4u, (float)c->f[10]);
    WR32(rsave, c->r[31]);
    WR32(rsave + 4u, c->r[30]);
    WR32(rsave + 8u, c->r[29]);
    WR32(low, c->r[26]);
    WR32(low + 4u, c->r[25]);
    uint32_t src = 0x3AEAF4u + idx * 32u;
    c->r[1] = low;   /* interrupts in the copy build their frames below, as in the original */
    for (int k = 0; k < 8; k++) {
        c->r[0] = RD32(src + 4u * k);
        WR32(buf + 4u * k, BSWAP32(c->r[0]));
        CR0_SET(c, 7 - k);
        if (k < 7)
            IRQ_POLL(c, 0x74E94u);
    }
    c->r[1] = sp;
    c->r[2] = src + 32u;
    for (int k = 0; k < 8; k++)
        c->f[1 + k] = RDF32(buf + 4u * k);
    c->f[9] = RDF32(0x1504u);   /* 1.0 */
    for (int k = 2; k <= 8; k += 2) {
        c->f[k] = RS(c->f[9] / c->f[k]);
        c->f[k] = RS(c->f[k - 1] + c->f[k]);
    }
    c->f[10] = RDF32(fsave + 4u);
    c->f[9] = RDF32(fsave);
    return (double_t_)c->f[1];
}

void DECOMP_BRIDGE(f_00074E30)(cpu_t *c)
{
    TRACE_ENTER(c, 0x74E30u);
    c->f[1] = (fpr_t)table8_load((uint32_t)c->r[3]);
}
