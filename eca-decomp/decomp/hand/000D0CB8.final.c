/* hand-written: 0xD0CB8, the kernel's tile-map copy, transliterated with every register effect
   (its callers rely on them: assembly convention). Map n (r3) of the table at r13 - 0x7FBC (8 bytes
   per map, pointer at +4) is {u16 width, u16 rows, u16 cells...}; each cell + value (r4) goes to the
   destination (r11, from 0xCAEB0) as big-endian halfwords, rows 128 bytes apart. Four paths: the
   destination word-aligned or not (r11 & 2) and an even or odd width; unaligned rows start one
   halfword early and merge the neighbouring halfword back. Leaves r11 at the row after the last,
   r5 at the last row, r7 = 0, r6 / r8 / r9 / r10 / r0 / CTR / CA / CR0 as the original, and polls
   interrupts at the same addresses. */
#include "decomp_rt.h"

#define D0CB8_PAIRS(poll)                                                         \
    for (;;) {                                                                    \
        r8 += 2u; r0 = RD16(r8);                                                  \
        r8 += 2u; r10 = RD16(r8);                                                 \
        r10 = ((r0 << 16) | (r10 & 0xFFFFu)) + r9;                                \
        WR32(r11, BSWAP32(r10));                                                  \
        r11 += 4u;                                                                \
        if (!--ctr) break;                                                        \
        IRQ_POLL(c, (poll));                                                      \
    }
#define D0CB8_LAST()   /* the odd last cell into the high halfword of the next word */ \
    do {                                                                          \
        r8 += 2u; r10 = RD16(r8);                                                 \
        r0 = r10 + val;                                                           \
        r10 = BSWAP32(RD32(r11));                                                 \
        r10 = (r0 << 16) | (r10 & 0xFFFFu);                                       \
        WR32(r11, BSWAP32(r10));                                                  \
    } while (0)
#define D0CB8_FIRST()  /* unaligned: the first cell into the low halfword of the word before */ \
    do {                                                                          \
        r0 = BSWAP32(RD32(r11));                                                  \
        r8 += 2u; r10 = RD16(r8);                                                 \
        r10 = (r0 & 0xFFFF0000u) | ((r10 + val) & 0xFFFFu);                      \
        WR32(r11, BSWAP32(r10));                                                  \
    } while (0)
#define D0CB8_ROW_END(poll)                                                       \
    r11 = r5 + 128u;                                                              \
    c->ca = r7 != 0; r7 -= 1u; CR0_SET(c, (int32_t)r7);                           \
    if (!r7) break;                                                               \
    IRQ_POLL(c, (poll));

void tilemap_copy(uint32_t n, uint32_t val, uint32_t dst)
{
    cpu_t *c = g_cpu;
    uint32_t r0, r5, r6, r7, r8, r9 = c->r[9], r10 = c->r[10], r11 = dst, ctr = c->ctr;
    r5 = n << 3;
    r8 = RD32(RD32(c->r[13] - 0x7FBCu) + r5 + 4u);
    r6 = RD16(r8);
    r7 = RD16(r8 + 2u);
    if (__builtin_expect(r7 == 0 || r6 == 0, 0)) {
        /* an empty map: the original's count registers would wrap (2^32 iterations). The arcade
           never passes one; on the Dreamcast a few long runs did (map
           data read in a bad state). Logged, and the copy is skipped instead of hanging. */
        extern void rt_diag(const char *fmt, ...);
        static unsigned logged;
        if (logged++ < 20)
            rt_diag("tilemap_copy: empty map %u (table %08X, map %08X: %u x %u) val %04X dst %08X, "
                   "interrupted at %08X lr %08X r13 %08X, bank state %02X (CROM bank register %X)\n",
                   n, RD32(c->r[13] - 0x7FBCu), r8, r6, r7, val, dst, g_where, c->lr, c->r[13],
                   RD8(0x1E0061u), g_crom_bank);
        return;
    }
    r0 = r11 & 2u; CR0_SET(c, (int32_t)r0);
    int unaligned = r0 != 0;
    r0 = r6 & 1u; CR0_SET(c, (int32_t)r0);
    int odd = r0 != 0;
    if (!odd && !unaligned) {               /* 0xD0CF0: aligned, even width */
        r9 = (val << 16) | val;
        r6 >>= 1;
        for (;;) {
            ctr = r6; r5 = r11;
            for (;;) {
                r8 += 4u; r10 = RD32(r8) + r9;
                WR32(r11, BSWAP32(r10));
                r11 += 4u;
                if (!--ctr) break;
                IRQ_POLL(c, 0xD0D14u);
            }
            D0CB8_ROW_END(0xD0D20u)
        }
    } else if (odd && !unaligned) {         /* 0xD0D28: aligned, odd width */
        r8 += 2u;
        r9 = (val << 16) | val;
        r6 >>= 1;
        for (;;) {
            ctr = r6; r5 = r11;
            CR0_SET(c, (int32_t)r6);
            if (r6) { D0CB8_PAIRS(0xD0D60u) }
            D0CB8_LAST();
            D0CB8_ROW_END(0xD0D80u)
        }
    } else if (!odd) {                      /* 0xD0D88: unaligned, even width */
        r8 += 2u;
        r9 = (val << 16) | val;
        r6 = (r6 >> 1) - 1u;
        r11 -= 2u;
        for (;;) {
            ctr = r6; r5 = r11;
            D0CB8_FIRST();
            r11 += 4u;
            CR0_SET(c, (int32_t)r6);
            if (r6) { D0CB8_PAIRS(0xD0DE0u) }
            D0CB8_LAST();
            D0CB8_ROW_END(0xD0E00u)
        }
    } else {                                /* 0xD0E08: unaligned, odd width */
        r8 += 2u;
        r9 = (val << 16) | val;
        r6 >>= 1;
        r11 -= 2u;
        for (;;) {
            ctr = r6; r5 = r11;
            D0CB8_FIRST();
            CR0_SET(c, (int32_t)r6);
            if (r6) { r11 += 4u; D0CB8_PAIRS(0xD0E5Cu) }
            D0CB8_ROW_END(0xD0E68u)
        }
    }
    c->r[0] = r0; c->r[5] = r5; c->r[6] = r6; c->r[7] = r7; c->r[8] = r8;
    c->r[9] = r9; c->r[10] = r10; c->r[11] = r11; c->ctr = ctr;
    c->r[3] = n; c->r[4] = val;
}

void DECOMP_BRIDGE(f_000D0CB8)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD0CB8u);
    tilemap_copy(c->r[3], c->r[4], c->r[11]);
}
