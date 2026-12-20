/* hand-written: 0x9A54C uploads one tile set (0x9A648 does a list): bank 4 (sets below 921) or 7
   (set - 921) through 0xD35B8, 0x9A80C at the next free tile (r13 - 0x7FB8), the set's first tile
   into the map at r13 - 0x79C0, and 0x9A80C's r5 as the next free tile (Ghidra lost r4 / r5 here).
   As in the original, the bank it "restores" afterwards is 0x9A80C's r3 (the set number it was
   given), not the bank 0xD35B8 returned: kept. A negative set does nothing.
   Assembly-style frame (LR, r16-r18), r3-r6 pushed around the first 0xD35B8 call. */
#include "decomp_rt.h"

uint32_t tileset_upload_one(uint32_t set)
{
    enum { DFUNC_ = 0x9A54C, DRET_ = 0x9A54C | 2 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    c->r[1] -= 16u;
    uint32_t sp = c->r[1];
    WR32(sp, lr);
    WR32(sp + 4u, c->r[16]);
    WR32(sp + 8u, c->r[17]);
    WR32(sp + 12u, c->r[18]);
    uint32_t map = c->r[13] - 0x79C0u, next_at = c->r[13] - 0x7FB8u;
    uint32_t r3 = set, r4 = RD32(next_at);
    CMP_S(c, 0, (int32_t)set, 0);
    if ((int32_t)set >= 0) {
        uint32_t r5 = c->r[5], r6 = c->r[6];
        c->r[1] -= 16u;
        uint32_t s = c->r[1];
        WR32(s, r3);
        WR32(s + 4u, r4);
        WR32(s + 8u, r5);
        WR32(s + 12u, r6);
        c->r[16] = map;
        c->r[17] = set;
        c->r[3] = (int32_t)set < 921 ? 4u : 7u;
        c->lr = DRET_;
        rom_bank_select_ppc(c);
        if (g_unwind)
            return c->r[3];
        c->r[18] = c->r[3];   /* the previous bank (overwritten below, as in the original) */
        c->r[1] = s + 16u;
        c->r[3] = (int32_t)set < 921 ? set : set - 921u;
        c->r[4] = r4;
        c->r[5] = (int32_t)set < 921 ? 4u : 7u;
        c->r[6] = r6;
        c->lr = DRET_;
        tileset_upload_ppc(c);
        if (g_unwind)
            return c->r[3];
        uint32_t keep = c->r[3];
        c->r[18] = keep;
        WR16(map + (set << 1), c->r[4]);
        r4 = c->r[5];
        c->r[4] = r4;
        WR32(next_at, r4);
        CMP_S(c, 0, (int32_t)r4, 0x4000);
        c->r[3] = keep;
        c->lr = DRET_;
        rom_bank_select_ppc(c);
        if (g_unwind)
            return c->r[3];
        r3 = c->r[3];
    } else {
        c->r[4] = r4;
    }
    c->r[18] = RD32(sp + 12u);
    c->r[17] = RD32(sp + 8u);
    c->r[16] = RD32(sp + 4u);
    c->r[0] = RD32(sp);
    c->lr = c->r[0];
    c->r[1] = sp + 16u;
    return r3;
}

void DECOMP_BRIDGE(f_0009A54C)(cpu_t *c)
{
    TRACE_ENTER(c, 0x9A54Cu);
    c->r[3] = tileset_upload_one((uint32_t)c->r[3]);
}
