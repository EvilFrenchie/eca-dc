/* hand-written: 0xCE2AC (kernel, Real3D DMA set-up) finds the DMA device on the PCI bus and enables
   it. Kernel assembly with its own register convention: 0xD340C reads a PCI configuration word
   (register r3, bus / device / function r4-r6 = 13, 0, 0, size r8) and returns it in r7; 0xD34C4
   writes r7 the same way. Ghidra compared its parameter instead of the value read. The frame has no
   back chain (r1 -= 16, r28-r31 saved at r1 + 0..12) and LR waits in r31; the C keeps r28-r31 as
   they are (the original restores them) and writes the same four stack words.
   Returns 1 when the device is Sega's (vendor 0x11DB, device 0x1786) and now set up, else 0. */
#include "decomp_rt.h"

#define CE2AC_CALL(ra, fn)                       \
    do {                                         \
        c->lr = (ra);                            \
        fn(c);                                   \
        if (g_unwind == (ra))                    \
            g_unwind = 0;                        \
        else if (__builtin_expect(g_unwind != 0, 0)) \
            return 0;                            \
    } while (0)

uint32_t r3d_dma_setup(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr = c->lr, sp = c->r[1] - 16u, flags = c->r[13] - 0x7FA0u;
    uint32_t ok = 0;
    c->r[3] = RD8(flags) & 0x7Fu;
    WR8(flags, c->r[3]);   /* DMA not ready while probing */
    WR32(sp + 0u, c->r[31]);
    WR32(sp + 4u, c->r[30]);
    WR32(sp + 8u, c->r[29]);
    WR32(sp + 12u, c->r[28]);
    c->r[1] = sp;
    c->r[4] = 13u;   /* PCI device 13 */
    c->r[5] = 0u;
    c->r[6] = 0u;
    c->r[3] = 0u;    /* vendor ID */
    c->r[8] = 2u;
    CE2AC_CALL(0xCE2ECu, pci_config_read_ppc);
    CMP_U(c, 0, c->r[7], 0x11DBu);
    if (c->r[7] == 0x11DBu) {   /* Sega */
        c->r[3] = 2u;           /* device ID */
        c->r[8] = 2u;
        CE2AC_CALL(0xCE304u, pci_config_read_ppc);
        CMP_U(c, 0, c->r[7], 0x1786u);
        if (c->r[7] == 0x1786u) {
            c->r[3] = 12u;      /* cache line size / latency timer */
            c->r[7] = 0xFF00u;
            c->r[8] = 4u;
            CE2AC_CALL(0xCE324u, pci_config_write_ppc);
            c->r[3] = 4u;       /* command: memory space, bus master, ... */
            c->r[7] = 334u;
            c->r[8] = 2u;
            CE2AC_CALL(0xCE334u, pci_config_write_ppc);
            c->r[3] = 16u;      /* base address 0: the device's registers at 0xC2000000 */
            c->r[7] = 0xC2000000u;
            c->r[8] = 4u;
            CE2AC_CALL(0xCE344u, pci_config_write_ppc);
            WR8(0xC200000Eu, 1u);
            WR8(0xC200000Du, 0xFFu);
            ok = 1;
            c->r[3] = RD8(flags) | 0x80u;
            WR8(flags, c->r[3]);   /* DMA ready */
        }
    }
    c->r[3] = 0u;
    c->r[4] = 0u;
    WR8(c->r[13] - 0x7A3Fu, 0u);
    WR8(c->r[13] - 0x7A40u, 0u);
    c->r[3] = ok;
    c->lr = lr;
    c->r[1] = sp + 16u;
    return ok;
}

void DECOMP_BRIDGE(f_000CE2AC)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCE2ACu);
    c->r[3] = r3d_dma_setup();
}
