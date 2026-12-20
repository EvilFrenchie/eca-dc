/* hand-written: 0xB5538, the frame sync used in the game loop (assembly-style: a 16-byte frame with
   LR at r1 + 0, CTR, r30, r31). Waits while the decrementer is negative (interrupts polled at 0xB5560),
   acknowledges with 3 (byte-reversed) at 0xF118000C, then waits for the vblank interrupt to change
   the byte at r13 - 0x7FC5 (polled at 0xB5580: frame pacing watches that address, AT_FRAME_SYNC).
   From two frames on it counts a dropped frame (r13 - 0x7FF3) and sets the word at 0x1F0470. Clears
   the flag, the byte at r13 - 0x7FF2 and the word at r13 - 0x7FC4. The time-base reads are kept
   (their difference is computed and dropped, as in the original). r1 moves as in the original, so
   interrupts delivered in the waits build their frames where they do there. Leaves r3 = 0, r4 = 0.
   ECA_STREAM_WHEN_LATE (the Dreamcast build) leaves 0x1F0470 alone: it makes the texture streamer
   (0x9D7D4) skip a frame after a dropped one, and on the Dreamcast every frame is late, so a
   stage's briefing textures never arrived (stage 1's intro drew the transmission-select screen's
   textures on its street). */
#include "decomp_rt.h"

void frame_sync(void)
{
    cpu_t *c = g_cpu;
    uint32_t lr = c->lr;
    c->r[1] -= 16u;
    uint32_t sp = c->r[1];
    WR32(sp, lr);
    WR32(sp + 4u, c->ctr);
    WR32(sp + 8u, c->r[30]);
    WR32(sp + 12u, c->r[31]);
    uint32_t t0 = timebase(c, 0);
    for (;;) {
        uint32_t d = spr_read(c, 22);
        CMP_S(c, 0, (int32_t)d, 0);
        if ((int32_t)d >= 0)
            break;
        IRQ_POLL(c, 0xB5560u);
    }
    WR32(0xF118000Cu, BSWAP32(3u));
    uint32_t flag = c->r[13] - 0x7FC5u;
    uint32_t seen = RD8(flag), now;
    for (;;) {
        now = RD8(flag);
        CMP_S(c, 0, (int32_t)now, (int32_t)seen);
        if (now != seen)
            break;
        IRQ_WAIT(c, 0xB5580u);
    }
    CMP_S(c, 0, (int32_t)now, 2);
    if ((int32_t)now >= 2) {
        uint32_t dropped = c->r[13] - 0x7FF3u;
        WR8(dropped, RD8(dropped) + 1u);
        c->r[2] = 0x1F0000u;
#ifndef ECA_STREAM_WHEN_LATE
        WR32(FRAME_DROPPED, 1u);
#endif
    }
    WR8(flag, 0);
    uint32_t t1 = timebase(c, 0);
    (void)(t1 - t0);
    WR8(c->r[13] - 0x7FF2u, 0);
    WR32(c->r[13] - 0x7FC4u, 0);
    c->r[31] = RD32(sp + 12u);
    c->r[30] = RD32(sp + 8u);
    c->ctr = RD32(sp + 4u);
    c->r[0] = RD32(sp);
    c->lr = c->r[0];
    c->r[1] = sp + 16u;
    c->r[3] = 0;
    c->r[4] = 0;
}

void DECOMP_BRIDGE(f_000B5538)(cpu_t *c)
{
    TRACE_ENTER(c, 0xB5538u);
    frame_sync();
}
