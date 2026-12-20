/* 0x9BBFC (task: tyre marks): its generated C, plus one hook. The first loop draws the 100 marks
   (0x9BB98: the mark's stored matrix, then its Real3D node); the second lays new marks under the
   wheels (state: the ring of marks, the sounds). ECA_SKIP_DRAW: on a step whose frame is not drawn
   (skipdraw_now, rt.c) the first loop is not run, as the draw-only object handlers in 0xDC164. */
#include "decomp_rt.h"

void d_0009BBFC(int32_t param_1)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x9BBFC, DRET_ = 0x9BBFE };
    GFRAME(32);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(32u, 1, 0x1B05000Cu, 0x00000000u);
    (void)0;
        int32_t iVar1;
        uint32_t uVar2;
        int32_t iVar3;
        int32_t iVar4;
        (uVar2 = (uint32_t)(RD32((uint32_t)((param_1 + 0x34)))));
        (iVar3 = (int32_t)(0x48));
        (iVar4 = (int32_t)(param_1));
#ifdef ECA_SKIP_DRAW
        extern int skipdraw_now(void);
        if (!skipdraw_now())   /* the marks are only drawn: not on a step whose frame is not drawn */
#endif
        do
        {
            DPOLL();
            {
                if (((-1) < RD32S((uint32_t)((iVar4 + 0x48)))))
                    {
                        DCALLVR(int32_t da0_ = (int32_t)((uint32_t)((param_1 + iVar3))); g_cpu->r[3] = (uint32_t)(da0_);, d_0009BB98(da0_));
                    }
                (iVar4 = (int32_t)((iVar4 + 0x3c)));
                (iVar3 = (int32_t)((iVar3 + 0x3c)));
            }
        } while ((iVar4 <= (param_1 + 0x1734)));
        (iVar3 = (int32_t)(0));
        (iVar4 = (int32_t)(param_1));
        do
        {
            DPOLL();
            {
                (iVar1 = (int32_t)(DCALLR(int32_t da0_ = (int32_t)((uint32_t)(uVar2)); int32_t da1_ = (int32_t)((uint32_t)(iVar3)); int32_t da2_ = (int32_t)((uint32_t)(RD32((uint32_t)((iVar4 + 0x38))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_);, d_0009B9B0(da0_, da1_, da2_))));
                WR32((uint32_t)((iVar4 + 0x38)), ((uint32_t)((iVar1 != 0))));
                if (((iVar1 != 0) != 0))
                    {
                        DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(param_1)); int32_t da1_ = (int32_t)((uint32_t)(uVar2)); int32_t da2_ = (int32_t)((uint32_t)(iVar3)); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_);, d_0009BA3C(da0_, da1_, da2_));
                    }
                (iVar3 = (int32_t)((iVar3 + 1)));
                (iVar4 = (int32_t)((iVar4 + 4)));
            }
        } while ((iVar3 < 4));
        return;
    }

void DECOMP_BRIDGE(f_0009BBFC)(cpu_t *c)
{
    TRACE_ENTER(c, 0x9BBFCu);
    d_0009BBFC((int32_t)c->r[3]);
}
