/* hand-written: 0xCAEB0 returns in r11 (not r3: hand-written assembly) the TileGen address of
   column x (r3), row y (r4) in the layer chosen by the first flag set in r5: bit 0 -> 0xF10F8000,
   bit 2 -> 0xF10FC000, bit 1 -> 0xF10FA000, none -> 0xF10FE000. The offset is (y << 7) with
   (x << 1) in its low 7 bits (rlwinm / rlwimi). It keeps r10 in a 16-byte frame (dead stack after
   the return; written as the original does) and leaves CR0 from its last andi. test.
   Ghidra drafted it empty (an r11 result is outside the C convention). */
#include "decomp_rt.h"

void tile_address(uint32_t x, uint32_t y, uint32_t flags)
{
    cpu_t *c = g_cpu;
    WR32(c->r[1] - 16u, c->r[10]);
    static const uint32_t bit[3] = { 1u, 4u, 2u }, layer[3] = { 0xF10F8000u, 0xF10FC000u, 0xF10FA000u };
    uint32_t base = 0xF10FE000u;
    for (int k = 0; k < 3; k++) {   /* andi. rT, r5, bit; ble next */
        uint32_t t = flags & bit[k];
        CR0_SET(c, (int32_t)t);
        if (t) {
            base = layer[k];
            break;
        }
    }
    c->r[11] = (((y << 7) & 0xFFFFFF80u) | ((x << 1) & 0x7Fu)) + base;
}

void DECOMP_BRIDGE(f_000CAEB0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCAEB0u);
    tile_address((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5]);
}
