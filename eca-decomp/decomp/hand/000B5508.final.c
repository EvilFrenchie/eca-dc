/* hand-written: 0xB5508, the frame sync. Waits for the vblank interrupt to change the byte at
   r13 - 0x7FC8 (0x1E0038), clears it, then acknowledges by writing 3 (byte-reversed) to the
   interrupt register 0xF118000C. Returns 3 in r3 (callers read it). The wait polls interrupts at
   0xB5514, as the recompiled loop does: frame pacing (AT_FRAME_SYNC) watches that address.
   Ghidra dropped the load in the wait (do {} while (true)). A leaf without a frame. */
#include "decomp_rt.h"

uint32_t frame_sync_vblank(void)
{
    cpu_t *c = g_cpu;
    uint32_t flag = c->r[13] - 0x7FC8u;
    uint32_t seen = RD8(flag);
    uint32_t now;
    for (;;) {
        now = RD8(flag);
        CMP_S(c, 0, (int32_t)now, (int32_t)seen);
        if (now != seen)
            break;
        IRQ_WAIT(c, 0xB5514u);
    }
    WR8(flag, 0);
    WR32(0xF118000Cu, BSWAP32(3u));
    c->r[4] = 0xF118000Cu;   /* the volatile registers the original leaves */
    return 3u;
}

void DECOMP_BRIDGE(f_000B5508)(cpu_t *c)
{
    TRACE_ENTER(c, 0xB5508u);
    c->r[3] = frame_sync_vblank();
}
