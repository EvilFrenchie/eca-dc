/* hand-written: 0xD1238 (kernel) draws a string into a tile map: r3 = the string, r11 = the
   destination (two 16-bit cells per word, little-endian; bit 1 of r11 = start on the odd half).
   Each character goes through 0xD12C8 (r10 = the character, r9 = 0 for the first cell of a pair,
   1 for the second): it returns the cell's tile in r5 / r6, adds the width to r11, or handles a
   control code, and the string's end makes it pop this function's frames (r30 at r1, then LR,
   CTR, CR, r31) and return to this function's caller, a non-local return. Cells keep bits 14-15
   from r30 (0 here). The frames, CR1 (r13 - 0x7FF8 bit 1 == 2) and CR7 (r11 bit 1 == 0) are
   laid out as the original's, since 0xD12C8's handlers read them. */
#include "decomp_rt.h"

#define D1238_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)

void tilemap_draw_string(void)
{
    cpu_t *c = g_cpu;
    c->r[10] = c->cr;
    c->r[1] -= 16u;
    c->r[0] = c->lr;
    WR32(c->r[1] + 0u, c->r[0]);
    c->r[0] = c->ctr;
    WR32(c->r[1] + 4u, c->r[0]);
    WR32(c->r[1] + 8u, c->r[10]);
    WR32(c->r[1] + 12u, c->r[31]);
    c->r[1] -= 16u;
    WR32(c->r[1] + 0u, c->r[30]);
    c->r[30] = 0u;
    c->r[10] = RD32(c->r[13] - 0x7FF8u) & 2u;
    CMP_S(c, 1, (int32_t)c->r[10], 2);
    c->r[10] = c->r[11] & 2u;
    CMP_S(c, 7, (int32_t)c->r[10], 0);
    c->r[31] = c->r[11];
    c->r[3] -= 1u;
    c->r[11] = c->r[31] & 0xFFFFFFFCu;
    int odd = !((c->cr >> 1) & 1u);   /* CR7.EQ clear: start on the second cell of a word */
    for (;;) {
        if (odd) {
            c->r[5] = BSWAP32(RD32(c->r[11]));
            c->r[5] = (c->r[5] >> 16) & 0xFFFFu;   /* keep the word's first cell */
            IRQ_POLL(c, 0xD1420u);
            odd = 0;
        } else {
            c->r[3] += 1u;
            c->r[5] = RD8(c->r[3]);
            c->r[10] = (uint32_t)(int32_t)(int8_t)c->r[5];
            c->r[9] = 0u;
            D1238_CALL(0xD1298u, text_format_dispatch_ppc);
            c->r[5] &= 0x7Fu;
            c->r[5] = (c->r[30] & 0xC000u) | (c->r[5] & 0xFFFF3FFFu);
        }
        c->r[3] += 1u;
        c->r[6] = RD8(c->r[3]);
        c->r[10] = (uint32_t)(int32_t)(int8_t)c->r[6];
        c->r[9] = 1u;
        D1238_CALL(0xD12B0u, text_format_dispatch_ppc);
        c->r[6] &= 0x7Fu;
        c->r[6] = (c->r[30] & 0xC000u) | (c->r[6] & 0xFFFF3FFFu);
        c->r[6] = (c->r[5] << 16) | (c->r[6] & 0xFFFFu);
        WR32(c->r[11], BSWAP32(c->r[6]));
        c->r[11] += 4u;
        IRQ_POLL(c, 0xD12C4u);
    }
}

void DECOMP_BRIDGE(f_000D1238)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD1238u);
    tilemap_draw_string();
}
