/* hand-written: 0x100, the reset vector. Sets the small-data base r13 = 0x1E8000, sets HID0 bit 0,
   identifies the board (0xD329C), clears bits 6 and 10-11 of the PCI bridge's register 0xA8 (read
   and written back through 0xD340C / 0xD34C4, 4 bytes), then sets SRR1 = 0x3002 and SRR0 = the C
   entry 0xD2FF4 and returns from the exception (rfi) into it: here a return, the runtime resumes at
   SRR0 as for the recompiled vector. Register-level by nature. */
#include "decomp_rt.h"

#define V100_CALL(ra, fn)                                 \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)

void vec_reset(void)
{
    cpu_t *c = g_cpu;
    c->r[13] = 0x1E8000u;
    c->r[3] = spr_read(c, 1008) | 1u;   /* HID0 */
    spr_write(c, 1008, c->r[3]);
    V100_CALL(0x11Cu, board_identify_ppc);
    c->r[4] = 0u;
    c->r[5] = 0u;
    c->r[6] = 0u;
    c->r[3] = 168u;
    c->r[8] = 4u;
    V100_CALL(0x134u, pci_config_read_ppc);
    c->r[3] = 0xFFFFF3BFu;
    c->r[7] &= c->r[3];
    c->r[3] = 0u;
    c->r[7] |= c->r[3];
    c->r[3] = 168u;
    c->r[8] = 4u;
    V100_CALL(0x150u, pci_config_write_ppc);
    c->r[3] = 0x3002u;
    spr_write(c, 27, c->r[3]);           /* SRR1 */
    c->r[3] = 0xD2FF4u;
    spr_write(c, 26, c->r[3]);           /* SRR0 */
    /* rfi */
}

void DECOMP_BRIDGE(f_00000100)(cpu_t *c)
{
    TRACE_ENTER(c, 0x100u);
    vec_reset();
}
