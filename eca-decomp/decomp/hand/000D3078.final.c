/* hand-written: 0xD3078 (kernel, boot) sets the stack pointer. On board revision 2 (the upper half
   of the word at 0x84) the stack top is 0x7FCFC0, also kept in SPRG2, with SPRG3 = 0x7EFFC0;
   otherwise r1 = r13 + 0x7FC0. Register-level by nature (it sets r1 for its caller); CR0 and r3 /
   r4 as the original leaves them. */
#include "decomp_rt.h"

void boot_set_stack(void)
{
    cpu_t *c = g_cpu;
    c->r[3] = RD32(132u) >> 16;
    CMP_U(c, 0, c->r[3], 2u);
    if (c->r[3] == 2u) {
        c->r[3] = 0x7FCFC0u;
        c->r[4] = 0x7EFFC0u;
        spr_write(c, 274, c->r[3]);   /* SPRG2 */
        spr_write(c, 275, c->r[4]);   /* SPRG3 */
        c->r[1] = c->r[3];
        return;
    }
    c->r[1] = c->r[13] + 32704u;
}

void DECOMP_BRIDGE(f_000D3078)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD3078u);
    boot_set_stack();
}
