/* hand-written: 0xD329C (kernel, boot) identifies the board. Done once: the word at 0x80 keeps the
   CPU's PVR when it has run. It installs 0xD32E8 as a handler (0xD337C), assumes board revision 2
   (0x20000 at 0x84) and reads the PCI bridge's vendor ID (0xD340C: register 0, 2 bytes); if that
   is not Motorola's 0x1057 it tries revision 1, and with no bridge at all it stops (a loop, as the
   original). 0xD33D0 removes the handler. Then the word at 0x84 becomes the bridge's device ID
   (upper half) and revision (bits 8-15), and 0x80 the PVR. Kernel assembly: LR waits in r31, r30
   builds the board word (neither saved), registers as the original leaves them. */
#include "decomp_rt.h"

#define D329C_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)

static void d329c_pci_args(cpu_t *c, uint32_t reg, uint32_t size)
{
    c->r[3] = reg;
    c->r[4] = 0u;
    c->r[5] = 0u;
    c->r[6] = 0u;
    c->r[8] = size;
}

void board_identify(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[3] = RD32(128u);
    c->r[4] = spr_read(c, 287);   /* PVR */
    CMP_U(c, 0, c->r[3], c->r[4]);
    if (c->r[3] == c->r[4]) {
        if (c->lr != lr0)
            lr_jump(c);
        return;
    }
    c->r[31] = c->lr;
    c->r[3] = 0xD32E8u;
    D329C_CALL(0xD32BCu, f_000D337C);   /* install the handler */
    c->r[3] = 0x20000u;
    WR32(132u, c->r[3]);                /* try revision 2 */
    d329c_pci_args(c, 0u, 2u);
    D329C_CALL(0xD32DCu, pci_config_read_ppc);
    c->r[3] = c->r[7];
    CMP_U(c, 0, c->r[3], 4183u);
    if (c->r[3] == 4183u) {
        D329C_CALL(0xD3320u, f_000D33D0);
    } else {
        D329C_CALL(0xD32ECu, f_000D33D0);
        c->r[3] = 0x10000u;
        WR32(132u, c->r[3]);            /* revision 1 */
        d329c_pci_args(c, 0u, 2u);
        D329C_CALL(0xD330Cu, pci_config_read_ppc);
        c->r[3] = c->r[7];
        CMP_U(c, 0, c->r[3], 4183u);
        if (c->r[3] != 4183u) {
            for (;;)                    /* no bridge: stop */
                IRQ_POLL(c, 0xD3378u);
        }
    }
    c->r[30] = 0u;
    d329c_pci_args(c, 2u, 2u);          /* device ID */
    D329C_CALL(0xD333Cu, pci_config_read_ppc);
    c->r[3] = c->r[7];
    c->r[30] = (ROTL32(c->r[3], 16) & 0xFFFF0000u) | (c->r[30] & 0xFFFFu);
    d329c_pci_args(c, 8u, 1u);          /* revision */
    D329C_CALL(0xD335Cu, pci_config_read_ppc);
    c->r[3] = c->r[7];
    c->r[30] = (ROTL32(c->r[3], 8) & 0xFF00u) | (c->r[30] & 0xFFFF00FFu);
    WR32(132u, c->r[30]);
    c->r[3] = spr_read(c, 287);
    WR32(128u, c->r[3]);
    c->lr = c->r[31];
    if (c->lr != lr0)
        lr_jump(c);
}

void DECOMP_BRIDGE(f_000D329C)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD329Cu);
    board_identify();
}
