/* hand-written: 0xD23F0 (kernel, serial transmitter interrupt) sends the next byte of the queue
   0xD239C fills: state word 0x1E0064 = count (bits 0-7) and read offset (bits 8-15) over the ring at
   0x1E0190. Each queued word gives three bytes (the read offset skips the first byte of a word);
   after a word's last byte the count drops, and when it reaches 0 the interrupt is turned off (6 to
   0xFE080004). Registers r3-r9 and CR0 as the original leaves them. */
#include "decomp_rt.h"

void serial_tx_irq(void)
{
    cpu_t *c = g_cpu;
    c->r[3] = c->r[13] - 0x7F9Cu;
    c->r[4] = RD32(c->r[3]);                         /* lwarx */
    c->r[5] = c->r[4] & 0xFFu;
    c->r[6] = (c->r[4] >> 8) & 0xFFu;
    c->r[7] = c->r[6] & 3u;
    CR0_SET(c, (int32_t)c->r[7]);
    if (c->r[7] == 0u)
        c->r[6] += 1u;
    c->r[8] = c->r[13] - 0x7E70u;
    c->r[8] = RD8(c->r[6] + c->r[8]);
    c->r[9] = 0xFE080000u;
    WR8(c->r[9], c->r[8]);
    c->r[6] += 1u;
    c->r[6] &= 0x7Fu;
    CR0_SET(c, (int32_t)c->r[6]);
    CMP_S(c, 0, (int32_t)c->r[7], 3);
    if (c->r[7] == 3u) {
        uint32_t a = c->r[5];
        c->r[5] = a - 1u;
        c->ca = c->r[5] < a;
        CR0_SET(c, (int32_t)c->r[5]);
    }
    c->r[4] = (c->r[5] & 0xFFu) | (c->r[4] & 0xFFFFFF00u);
    c->r[4] = ((c->r[6] << 8) & 0xFF00u) | (c->r[4] & 0xFFFF00FFu);
    WR32(c->r[3], c->r[4]);
    WR32(c->r[3], c->r[4]);                          /* stwcx.: succeeds */
    CR_SETFIELD(c, 0, 2 | (c->so & 1));
    CMP_S(c, 0, (int32_t)c->r[5], 0);
    if (!((int32_t)c->r[5] > 0)) {
        c->r[9] = 0xFE080000u;
        c->r[8] = 6u;
        WR8(c->r[9] + 4u, c->r[8]);
    }
}

void DECOMP_BRIDGE(f_000D23F0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD23F0u);
    serial_tx_irq();
}
