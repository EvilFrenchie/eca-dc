/* hand-written: 0xD239C (kernel) queues a word (r3) for the serial port. The queue's state word at
   0x1E0064 (r13 - 0x7F9C) holds the count (bits 0-7) and the write offset (bits 16-23) over a
   128-byte ring at 0x1E0190 (r13 - 0x7E70); it waits while the count would pass 32, stores the
   word, advances the offset (mod 128), and updates the state with lwarx / stwcx. (always
   succeeding here). The first word queued enables the transmitter interrupt (39 to 0xFE080004).
   Registers r4-r8 and CR0 as the original leaves them. */
#include "decomp_rt.h"

void serial_queue_word(void)
{
    cpu_t *c = g_cpu;
    for (;;) {
        c->r[4] = c->r[13] - 0x7F9Cu;
        c->r[5] = RD32(c->r[4]);                     /* lwarx */
        c->r[6] = c->r[5] & 0xFFu;
        c->r[7] = (c->r[5] >> 16) & 0xFFu;
        c->r[6] += 1u;
        CMP_S(c, 0, (int32_t)c->r[6], 32);
        if ((int32_t)c->r[6] > 32) {                 /* full: wait */
            IRQ_POLL(c, 0xD23B4u);
            continue;
        }
        c->r[8] = c->r[13] - 0x7E70u;
        WR32(c->r[7] + c->r[8], c->r[3]);
        c->r[7] += 4u;
        c->r[7] &= 0x7Fu;
        CR0_SET(c, (int32_t)c->r[7]);
        c->r[5] = (c->r[6] & 0xFFu) | (c->r[5] & 0xFFFFFF00u);
        c->r[5] = ((c->r[7] << 16) & 0xFF0000u) | (c->r[5] & 0xFF00FFFFu);
        WR32(c->r[4], c->r[5]);                      /* stwcx.: succeeds */
        CR_SETFIELD(c, 0, 2 | (c->so & 1));
        break;
    }
    CMP_S(c, 0, (int32_t)c->r[6], 1);
    if (c->r[6] == 1u) {
        c->r[4] = 0xFE080000u;
        c->r[5] = 39u;
        WR8(c->r[4] + 4u, c->r[5]);
    }
}

void DECOMP_BRIDGE(f_000D239C)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD239Cu);
    serial_queue_word();
}
