/* hand-written: 0x9A648 uploads a list of tile sets (16-bit set numbers, ended by a negative one)
   through 0x9A80C. For each it selects bank 4 (sets below 921) or 7 (set - 921) with 0xD35B8, uploads
   the set at the next free tile (r13 - 0x7FB8), records the set's first tile in the map at
   r13 - 0x79C0 and takes the next free tile from 0x9A80C's r5 (Ghidra lost it: the draft
   reused the bank number). Stops early at tile 0x4000; restores the previous bank at the end.
   Assembly-style, as the original: two frames (LR, r16-r18; r19) and r3-r6 pushed in a 16-byte
   frame around each 0xD35B8 call. Returns the last r3 (the end marker, or twice the last set). */
#include "decomp_rt.h"

/* push r3-r6, call 0xD35B8 (select a bank: returns the previous one), pop */
static uint32_t bank_9A648(cpu_t *c, uint32_t v, uint32_t r3, uint32_t r4, uint32_t r5, uint32_t r6)
{
    enum { DRET_ = 0x9A648 | 2 };
    c->r[1] -= 16u;
    uint32_t s = c->r[1];
    WR32(s, r3);
    WR32(s + 4u, r4);
    WR32(s + 8u, r5);
    WR32(s + 12u, r6);
    c->r[3] = v;
    c->lr = DRET_;
    rom_bank_select_ppc(c);
    uint32_t ret = c->r[3];
    if (!g_unwind)
        c->r[1] = s + 16u;
    return ret;
}

uint32_t tileset_upload_list(uint32_t list)
{
    enum { DFUNC_ = 0x9A648, DRET_ = 0x9A648 | 2 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    c->r[1] -= 16u;
    uint32_t sp1 = c->r[1];
    WR32(sp1, lr);
    WR32(sp1 + 4u, c->r[16]);
    WR32(sp1 + 8u, c->r[17]);
    WR32(sp1 + 12u, c->r[18]);
    c->r[1] -= 16u;
    uint32_t sp2 = c->r[1];
    WR32(sp2, c->r[19]);
    uint32_t p = list - 2u, map = c->r[13] - 0x79C0u, next_at = c->r[13] - 0x7FB8u;
    uint32_t r3 = list, r4 = RD32(next_at), r5 = c->r[5], r6 = c->r[6];
    uint32_t old = bank_9A648(c, 4u, r3, r4, r5, r6);
    if (g_unwind)
        return c->r[3];
    for (;;) {
        p += 2u;
        int32_t set = (int16_t)RD16(p);
        r3 = (uint32_t)set;
        CMP_S(c, 0, set, 0);
        if (set < 0)
            break;
        bank_9A648(c, set < 921 ? 4u : 7u, r3, r4, r5, r6);
        if (g_unwind)
            return c->r[3];
        r5 = set < 921 ? 4u : 7u;
        if (set >= 921)
            r3 = (uint32_t)set - 921u;
        /* the values the original keeps in callee-saved registers across the call */
        c->r[16] = p; c->r[17] = map; c->r[18] = (uint32_t)set; c->r[19] = old;
        c->r[3] = r3; c->r[4] = r4; c->r[5] = r5; c->r[6] = r6;
        c->lr = DRET_;
        tileset_upload_ppc(c);   /* r4: the set's first tile, r5: the next free tile */
        if (g_unwind)
            return c->r[3];
        r3 = (uint32_t)set << 1;
        WR16(map + r3, c->r[4]);
        r4 = r5 = c->r[5];
        r6 = c->r[6];
        CMP_S(c, 0, (int32_t)r4, 0x4000);
        if ((int32_t)r4 >= 0x4000)
            break;
        IRQ_POLL(c, 0x9A730u);
    }
    WR32(next_at, r4);
    bank_9A648(c, old, r3, r4, r5, r6);
    if (g_unwind)
        return c->r[3];
    c->r[19] = RD32(sp2);
    c->r[18] = RD32(sp1 + 12u);
    c->r[17] = RD32(sp1 + 8u);
    c->r[16] = RD32(sp1 + 4u);
    c->r[0] = RD32(sp1);
    c->lr = c->r[0];
    c->r[1] = sp1 + 16u;
    c->r[4] = r4; c->r[5] = r5; c->r[6] = r6;
    return r3;
}

void DECOMP_BRIDGE(f_0009A648)(cpu_t *c)
{
    TRACE_ENTER(c, 0x9A648u);
    c->r[3] = tileset_upload_list((uint32_t)c->r[3]);
}
