/* hand-written: 0xD2F28 (kernel) tests one memory word at r3 (little-endian access): keeps its
   value, writes 0x55555555 and then 0xAAAAAAAA, reading each back (r9 / r8 = the bits that came
   back wrong), restores the word, and folds the error bits into r4: any error in a byte sets that
   byte's top bit, and bits 30-28 copy the second to fourth bytes' flags into the top nibble.
   Leaves r4, r5, r8, r9, r10 as the original does (no frame, no calls). */
#include "decomp_rt.h"

uint32_t mem_test_word(void)
{
    cpu_t *c = g_cpu;
    const uint32_t a = c->r[3];
    c->r[10] = BSWAP32(RD32(a));
    c->r[4] = 0x55555555u;
    WR32(a, BSWAP32(c->r[4]));
    c->r[5] = BSWAP32(RD32(a));
    c->r[9] = c->r[5] ^ c->r[4];
    c->r[4] = ROTL32(c->r[4], 1);
    WR32(a, BSWAP32(c->r[4]));
    c->r[5] = BSWAP32(RD32(a));
    c->r[8] = c->r[5] ^ c->r[4];
    WR32(a, BSWAP32(c->r[10]));
    c->r[4] = c->r[8] | c->r[9];
    c->r[5] = c->r[4] << 4;
    c->r[4] |= c->r[5];
    c->r[5] = c->r[4] << 2;
    c->r[4] |= c->r[5];
    c->r[5] = c->r[4] << 1;
    c->r[4] |= c->r[5];
    c->r[4] = (ROTL32(c->r[4], 7) & 0x40000000u) | (c->r[4] & 0xBFFFFFFFu);
    c->r[4] = (ROTL32(c->r[4], 14) & 0x20000000u) | (c->r[4] & 0xDFFFFFFFu);
    c->r[4] = (ROTL32(c->r[4], 21) & 0x10000000u) | (c->r[4] & 0xEFFFFFFFu);
    return c->r[3];   /* the address, as passed (callers read it) */
}

void DECOMP_BRIDGE(f_000D2F28)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD2F28u);
    c->r[3] = mem_test_word();
}
