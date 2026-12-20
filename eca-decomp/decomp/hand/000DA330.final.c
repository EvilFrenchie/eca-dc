/* 0xDA330: resets the game heap (one free block). Its generated C, plus one hook: character mesh
   work waiting for the next step's draw decision (0x6BD58, ECA_SKIP_DRAW) runs first. */
#include "decomp_rt.h"

void d_000DA330(void)
    {
#ifdef ECA_SKIP_DRAW
    { extern void skin_before_free(uint32_t lo, uint32_t hi);   /* the whole heap goes: waiting character mesh work runs first */
      skin_before_free(0u, 0x800000u); }
#endif
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0xDA330, DRET_ = 0xDA332 };
    GFRAME(16);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(16u, 1, 0x1F01000Cu, 0x00000000u);
    (void)0;
        uint32_t puVar1;
        uint32_t puVar2;
        int32_t iVar3;
        uint32_t puVar4;
        uint32_t uVar5;
        int32_t iVar6;
        (puVar2 = (uint32_t)((RD32(0x173808u) + (uint32_t)((-0x3b352c)) * 1u)));
        if ((RD32(0x3B352Cu) != 0))
            {
                (puVar4 = (uint32_t)((uint32_t)(0x3B352Cu)));
                while (1)
                {
                    DPOLL();
                    {
                        (uVar5 = (uint32_t)(RD32(puVar4)));
                        if ((uVar5 == 0))
                            {
                                DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)(0x14)); uint32_t da1_ = (uint32_t)((uint32_t)(0x14)); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_);, d_000D94FC(da0_, da1_));
                                RCALL(g_cpu->r[3] = (uint32_t)(0x14D650u); g_cpu->lr = DRET_; f_000D92BC(g_cpu);, g_cpu->r[3]);
                                do
                                {
                                    DPOLL();
                                    {
                                    }
                                } while (1);
                            }
                        if ((uVar5 == 1))
                            break;
                        WR32(puVar4, 0);
                        (puVar4 = (uint32_t)((puVar4 + (uint32_t)(((uVar5 & (((int32_t)((~uVar5))) >> 0x1f)) | ((-uVar5) & (~(((int32_t)((~uVar5))) >> 0x1f))))) * 4u)));
                    }
                }
            }
        (iVar6 = (int32_t)(0));
        (iVar3 = (int32_t)(0));
        do
        {
            DPOLL();
            {
                (iVar6 = (int32_t)((iVar6 + 1)));
                WR32((uint32_t)((((int32_t)(0x3B30A4u)) + iVar3)), 0);
                WR32((uint32_t)((((int32_t)(0x3B2F7Cu)) + iVar3)), 0);
                (puVar1 = (uint32_t)(RD32(0x3B3514u)));
                (iVar3 = (int32_t)((iVar3 + 4)));
            }
        } while ((iVar6 < 8));
        WR32(0x3B309Cu, 0);
        WR32(0x3B30C8u, 0);
        WR32(0x3B2F78u, 0);
        WR32(0x3B34E0u, 1);
        WR32(0x3B352Cu, 4);
        WR32(0x3B3530u, 4);
        WR32(0x3B3534u, 4);
        WR32(0x3B3538u, 4);
        WR32((uint32_t)((0x3B3528u + (uint32_t)(((((uint32_t)(puVar2)) >> 2) * 4)) * 1u)), 1);
        WR32(0x3B353Cu, (5 - (((uint32_t)(puVar2)) >> 2)));
        WR32(0x3B3540u, 0);
        WR32(0x3B3544u, 0);
        WR32(0x3B34E8u, (-RD32S(0x3B353Cu)));
        WR32((0x3B3538u + (uint32_t)((-RD32S(0x3B353Cu))) * 4u), RD32S(0x3B353Cu));
        WR32(0x3B3098u, 0x10000);
        if ((puVar1 != (uint32_t)(0x0)))
            {
                DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(puVar1)); int32_t da1_ = (int32_t)((uint32_t)(RD32(puVar1))); uint32_t da2_ = (uint32_t)((uint32_t)(RD32((puVar1 + (uint32_t)(1) * 4u)))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_);, d_000DA4BC(da0_, da1_, da2_));
            }
        return;
    }

void DECOMP_BRIDGE(f_000DA330)(cpu_t *c)
{
    TRACE_ENTER(c, 0xDA330u);
    d_000DA330();
}
