/* hand-written: 0x98D94 resets the tile-upload state (bank 4 selected around it): the tile pointer
   0x1E0040 = *(0xFF000000), the set table 0x1E0044 = 0xFF000010, 0x1E0058 = 0x16E954, the queue
   counters at 0x1E0074 / 78 / 7C = 0. Assembly quirks kept: it restores the bank as
   old | r0, r0 being whatever 0xD35B8 left there (or r3, r17, r0: Ghidra took it for the link register
   saved in r0 on entry, uVar1 | in_LR), and it
   uses r17 without saving it. The link register is the one it was called with (exact from
   recompiled callers). */
#include "decomp_rt.h"

void tile_upload_reset(void)
{
    enum { DFUNC_ = 0x98D94, DRET_ = 0x98D94 | 2 };
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr, sp0 = c->r[1], sp = sp0 - 16u;
    WR32(sp, lr);
    WR32(sp + 4u, c->r[16]);
    c->r[1] = sp;
    c->r[0] = lr;
    c->r[3] = 4u;
    c->lr = DRET_;
    rom_bank_select_ppc(c);
    if (g_unwind)
        return;
    c->r[17] = c->r[3];
    WR32(c->r[13] - 0x7FC0u, RD32(0xFF000000u));
    WR32(c->r[13] - 0x7FBCu, 0xFF000010u);
    WR32(c->r[13] - 0x7FA8u, 0x16E954u);
    WR32(c->r[13] - 0x7F8Cu, 0);
    WR32(c->r[13] - 0x7F88u, 0);
    WR32(c->r[13] - 0x7F84u, 0);
    c->r[3] = c->r[17] | c->r[0];   /* r0 as 0xD35B8 left it (the link register on entry) */
    c->lr = DRET_;
    rom_bank_select_ppc(c);
    if (g_unwind)
        return;
    c->r[16] = RD32(sp + 4u);
    c->r[0] = RD32(sp);
    c->lr = c->r[0];
    c->r[1] = sp0;
}

void DECOMP_BRIDGE(f_00098D94)(cpu_t *c)
{
    TRACE_ENTER(c, 0x98D94u);
    tile_upload_reset();
}
