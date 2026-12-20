/* hand-written: 0xD1858 (kernel) formats a string, sprintf-style: format r5, output r10 (advanced;
   left on the terminating 0), arguments in an array read backwards from r4 (r30 steps down by 4
   per argument). Characters are copied until '%', which takes an optional '0' (zero fill: 0x30 in
   the top byte of the flags), a width and a '.precision' (decimal, parsed by 0xD1DD8: value in r3,
   r5 left after the digits, CR0.EQ when it read none; the precision goes in bits 8-15), then a
   conversion: d (0xD1A5C), x (0xD19BC), f (0xD1B58) and e (0xD1C60) with the float in f2 and the
   flags in r5 (2048 when no width was given), s (0xD1D80), and n (a table entry: index, then the
   table, printed with 0xD1D80). An unknown conversion is dropped. Kernel assembly with no C
   convention: the 32-byte frame holds LR at +0 (stwu r0), r4 at +4 and r28-r31 at +16. Ghidra
   typed its int pointers float* (the float round trip lost bytes: 0x44415547 -> 0x00415547), so
   this follows the machine code, CR0 included. */
#include "decomp_rt.h"

#define D1858_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)
#define D1858_EQ() ((c->cr >> 29) & 1u)   /* CR0.EQ */

static inline void d1858_next_arg(cpu_t *c, int reg)   /* lwzu reg, -4(r30) */
{
    c->r[30] -= 4u;
    c->r[reg] = RD32(c->r[30]);
}

void text_sprintf(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[0] = c->lr;
    c->r[1] -= 32u;
    WR32(c->r[1], c->r[0]);   /* stwu r0,-32(r1): LR where the back chain would be */
    WR32(c->r[1] + 4u, c->r[4]);
    for (int k = 28; k < 32; k++)
        WR32(c->r[1] + 16u + 4u * (uint32_t)(k - 28), c->r[k]);
    c->r[30] = c->r[4];
    c->r[31] = c->r[5] - 1u;
    for (;;) {
        c->r[31] += 1u;
        c->r[0] = RD8(c->r[31]);
        CMP_S(c, 0, (int32_t)c->r[0], 37);
        if (c->r[0] != 37u) {   /* a plain character, or the end */
            WR8(c->r[10], c->r[0]);
            c->r[10] += 1u;
            CMP_S(c, 0, (int32_t)c->r[0], 0);
            if (c->r[0] != 0u) {
                IRQ_POLL(c, 0xD1888u);
                continue;
            }
            c->r[10] -= 1u;
            c->r[0] = RD32(c->r[1]);
            c->lr = c->r[0];
            c->r[4] = RD32(c->r[1] + 4u);
            for (int k = 28; k < 32; k++)
                c->r[k] = RD32(c->r[1] + 16u + 4u * (uint32_t)(k - 28));
            c->r[1] += 32u;
            if (c->lr != lr0)
                lr_jump(c);
            return;
        }
        /* '%': flags, width, precision */
        c->r[29] = 0u;
        c->r[31] += 1u;
        c->r[0] = RD8(c->r[31]);
        c->r[28] = c->r[31];
        CMP_S(c, 0, (int32_t)c->r[0], 48);
        if (c->r[0] == 48u) {   /* '0': zero fill */
            c->r[31] += 1u;
            c->r[29] = ROTL32(c->r[0], 24);
        }
        c->r[5] = c->r[31];
        D1858_CALL(0xD18CCu, f_000D1DD8);
        if (!D1858_EQ()) {   /* a width */
            c->r[29] |= c->r[3];
            c->r[31] = c->r[5];
        }
        c->r[0] = RD8(c->r[31]);
        CMP_S(c, 0, (int32_t)c->r[0], 46);
        if (c->r[0] == 46u) {   /* '.precision' */
            c->r[5] = c->r[31] + 1u;
            D1858_CALL(0xD18ECu, f_000D1DD8);
            c->r[31] = c->r[5];
            if (!D1858_EQ()) {
                c->r[3] = ROTL32(c->r[3], 8);
                c->r[29] |= c->r[3];
            }
        }
        c->r[5] = c->r[29];
        c->r[0] = RD8(c->r[31]);
        CMP_S(c, 0, (int32_t)c->r[0], 100);
        if (c->r[0] == 100u) {          /* d */
            d1858_next_arg(c, 4);
            D1858_CALL(0xD1940u, f_000D1A5C);
            IRQ_POLL(c, 0xD1940u);
            continue;
        }
        CMP_S(c, 0, (int32_t)c->r[0], 120);
        if (c->r[0] == 120u) {          /* x */
            d1858_next_arg(c, 4);
            D1858_CALL(0xD194Cu, f_000D19BC);
            IRQ_POLL(c, 0xD194Cu);
            continue;
        }
        CMP_S(c, 0, (int32_t)c->r[0], 102);
        if (c->r[0] == 102u) {          /* f */
            CMP_S(c, 0, (int32_t)c->r[28], (int32_t)c->r[31]);
            c->r[30] -= 4u;
            c->f[2] = mem_rf32(c->r[30]);
            if (c->r[28] == c->r[31])
                c->r[5] = 2048u;
            D1858_CALL(0xD1964u, f_000D1B58);
            IRQ_POLL(c, 0xD1964u);
            continue;
        }
        CMP_S(c, 0, (int32_t)c->r[0], 101);
        if (c->r[0] == 101u) {          /* e */
            CMP_S(c, 0, (int32_t)c->r[28], (int32_t)c->r[31]);
            c->r[30] -= 4u;
            c->f[2] = mem_rf32(c->r[30]);
            if (c->r[28] == c->r[31])
                c->r[5] = 2048u;
            D1858_CALL(0xD197Cu, f_000D1C60);
            IRQ_POLL(c, 0xD197Cu);
            continue;
        }
        CMP_S(c, 0, (int32_t)c->r[0], 115);
        if (c->r[0] == 115u) {          /* s */
            d1858_next_arg(c, 4);
            D1858_CALL(0xD1988u, f_000D1D80);
            IRQ_POLL(c, 0xD1988u);
            continue;
        }
        CMP_S(c, 0, (int32_t)c->r[0], 110);
        if (c->r[0] == 110u) {          /* n: a string from a table */
            d1858_next_arg(c, 4);
            c->r[4] <<= 2;
            d1858_next_arg(c, 0);
            c->r[4] = RD32(c->r[4] + c->r[0]);
            D1858_CALL(0xD19A0u, f_000D1D80);
            IRQ_POLL(c, 0xD19A0u);
            continue;
        }
        IRQ_POLL(c, 0xD1934u);   /* unknown: dropped */
    }
}

void DECOMP_BRIDGE(f_000D1858)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD1858u);
    text_sprintf();
}
