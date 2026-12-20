/* 0xDADAC: the game heap's free (the block starts 12 bytes before the pointer; its first word is its
   size in words). Its generated C, plus one hook: character mesh work waiting for the next step's
   draw decision (0x6BD58, ECA_SKIP_DRAW) runs first if it reads this block. */
#include "decomp_rt.h"

void d_000DADAC(int32_t param_1)
    {
#ifdef ECA_SKIP_DRAW
    { extern void skin_before_free(uint32_t lo, uint32_t hi);   /* character meshes waiting (0x6BD58) run before their memory goes */
      skin_before_free((uint32_t)param_1 - 12u, (uint32_t)param_1 - 12u + (RD32((uint32_t)(param_1 - 12)) & 0x3FFFFFFFu) * 4u); }
#endif
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0xDADAC, DRET_ = 0xDADAE };
    GFRAME(16);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(16u, 0, 0x1F01000Cu, 0x00000000u);
    (void)0;
        int32_t iVar1;
        int32_t iVar2;
        int32_t iVar3;
        int32_t iVar4;
        (iVar2 = (int32_t)((param_1 + (-0xc))));
        (iVar1 = (int32_t)(((((int32_t)(0xFFC4CAC8u)) + param_1) >> 2)));
        WR32(0x3B34E8u, (RD32S(0x3B34E8u) + RD32S((uint32_t)((param_1 + (-0xc))))));
        if ((RD32S((uint32_t)((param_1 + (-0x10)))) < 0))
            {
                if ((RD32S((uint32_t)((iVar2 + (RD32S((uint32_t)((param_1 + (-0xc)))) * 4)))) < 0))
                    {
                        WR32(0x3B34E0u, (RD32S(0x3B34E0u) + (-1)));
                        (iVar1 = (int32_t)((iVar2 + (RD32S((uint32_t)((param_1 + (-0xc)))) * 4))));
                        WR32((0x3B3534u + (uint32_t)(RD32S((uint32_t)((iVar1 + 4)))) * 4u), RD32((uint32_t)((iVar1 + 8))));
                        WR32((0x3B3530u + (uint32_t)(RD32S((uint32_t)((iVar1 + 8)))) * 4u), RD32((uint32_t)((iVar1 + 4))));
                        (iVar1 = (int32_t)((RD32S((uint32_t)((param_1 + (-0x10)))) * 4)));
                        (iVar3 = (int32_t)((RD32S((uint32_t)((iVar2 + iVar1))) + (RD32S((uint32_t)((iVar2 + (RD32S((uint32_t)((param_1 + (-0xc)))) * 4)))) - RD32S((uint32_t)((param_1 + (-0xc))))))));
                        WR32((uint32_t)((iVar2 + iVar1)), iVar3);
                    }
                else
                    {
                        (iVar1 = (int32_t)((RD32S((uint32_t)((param_1 + (-0x10)))) * 4)));
                        (iVar3 = (int32_t)((RD32S((uint32_t)((iVar2 + iVar1))) - RD32S((uint32_t)((param_1 + (-0xc)))))));
                        WR32((uint32_t)((iVar2 + iVar1)), iVar3);
                    }
                (iVar2 = (int32_t)((iVar2 + iVar1)));
                WR32((uint32_t)(((iVar2 + (iVar3 * (-4))) + (-4))), iVar3);
            }
        else
            {
                (iVar3 = (int32_t)((RD32S((uint32_t)((param_1 + (-0xc)))) * 4)));
                (iVar4 = (int32_t)(RD32S((uint32_t)((iVar2 + iVar3)))));
                (iVar3 = (int32_t)((iVar3 + iVar2)));
                if ((iVar4 < 0))
                    {
                        (iVar4 = (int32_t)((iVar4 - RD32S((uint32_t)((param_1 + (-0xc)))))));
                        WR32((uint32_t)((param_1 + (-0xc))), iVar4);
                        WR32((uint32_t)(((iVar2 + (iVar4 * (-4))) + (-4))), iVar4);
                        WR32((0x3B3534u + (uint32_t)(RD32S((uint32_t)((iVar3 + 4)))) * 4u), iVar1);
                        WR32((0x3B3530u + (uint32_t)(RD32S((uint32_t)((iVar3 + 8)))) * 4u), iVar1);
                        WR32((uint32_t)((param_1 + (-8))), RD32((uint32_t)((iVar3 + 4))));
                        WR32((uint32_t)((param_1 + (-4))), RD32((uint32_t)((iVar3 + 8))));
                    }
                else
                    {
                        WR32(0x3B34E0u, (RD32S(0x3B34E0u) + 1));
                        (iVar4 = (int32_t)(RD32S((uint32_t)((param_1 + (-0xc))))));
                        (iVar3 = (int32_t)((-iVar4)));
                        WR32((uint32_t)((param_1 + (-0xc))), iVar3);
                        WR32((uint32_t)((((iVar4 * 4) + iVar2) + (-4))), iVar3);
                        (iVar3 = (int32_t)(RD32(0x3B3530u)));
                        WR32((uint32_t)((param_1 + (-4))), 0);
                        WR32((uint32_t)((param_1 + (-8))), iVar3);
                        WR32((0x3B3534u + (uint32_t)(RD32(0x3B3530u)) * 4u), iVar1);
                        WR32(0x3B3530u, iVar1);
                    }
            }
        WR32((0x3B3534u + (uint32_t)(RD32S((uint32_t)((iVar2 + 4)))) * 4u), RD32((uint32_t)((iVar2 + 8))));
        WR32((0x3B3530u + (uint32_t)(RD32S((uint32_t)((iVar2 + 8)))) * 4u), RD32((uint32_t)((iVar2 + 4))));
        WR32((uint32_t)((iVar2 + 4)), 0);
        WR32((uint32_t)((iVar2 + 8)), RD32(0x3B3534u));
        (iVar1 = (int32_t)(((((int32_t)(0xFFC4CAD4u)) + iVar2) >> 2)));
        WR32((0x3B3530u + (uint32_t)(RD32(0x3B3534u)) * 4u), iVar1);
        WR32(0x3B3534u, iVar1);
        return;
    }

void DECOMP_BRIDGE(f_000DADAC)(cpu_t *c)
{
    TRACE_ENTER(c, 0xDADACu);
    d_000DADAC((int32_t)c->r[3]);
}
