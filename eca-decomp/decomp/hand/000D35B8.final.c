/* hand-written: 0xD35B8, the banked-ROM select: when the bank lock (bit 7 of 0x1E0061) is clear and
   the bank fits the window size (bits 4-6), stores the new bank in 0x1E0061's low nibble, writes
   the bank register (0xFE100008, active low), and waits 200 loop turns for the board to switch.
   Returns the previous bank. ECA_SKIP_DELAYS (the Dreamcast build) leaves the wait out: the bank
   register takes effect at once there, and the wait (with an interrupt poll each turn) was ~10%
   of the Dreamcast's game-thread time; it has 61 callers (sound commands, texture loads). */
#include "decomp_rt.h"

uint8_t rom_bank_select(uint32_t bank)
    {
#undef DUNW_RET
#define DUNW_RET return 0
    enum { DFUNC_ = 0xD35B8, DRET_ = 0xD35BA };
    (void)0;
        uint8_t bVar1;
        uint32_t uVar2;
        int32_t iVar3;
        (bVar1 = (uint8_t)(RD8(ROM_BANK_STATE)));
        if ((((RD8(ROM_BANK_STATE) & 0x80) == 0) && ((uVar2 = (uint32_t)(((RD8(ROM_BANK_STATE) >> 4) & 7))), ((bank & ((-4) << uVar2)) == 0))))
            {
                WR8(ROM_BANK_STATE, ((RD8(ROM_BANK_STATE) & 0xf0) | (((uint8_t)(bank)) & 0xf)));
                WR8(0xFE100008u, (~(((int8_t)(((bank & 3) << uVar2))) + ((int8_t)((bank >> 2))))));
                ((void)0);
#ifndef ECA_SKIP_DELAYS
                (iVar3 = (int32_t)(200));
                do
                {
                    DPOLL();
                    {
                        (iVar3 = (int32_t)((iVar3 + (-1))));
                    }
                } while ((iVar3 != 0));
#else
                (void)iVar3;
#endif
            }
        return (bVar1 & 0xf);
    }

void DECOMP_BRIDGE(f_000D35B8)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD35B8u);
    c->r[3] = (uint32_t)rom_bank_select((uint32_t)c->r[3]);
}
