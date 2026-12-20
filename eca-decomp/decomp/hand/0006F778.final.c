/* hand-edited (generated C of 0x6F778, otherwise unchanged): the grid lookup reads its table's
   6-word header (in ROM) once, through a read cursor, instead of 12 ROM reads; it made ~25% of the
   game's ROM reads in stage 1 driving. */
#include "decomp_rt.h"

uint32_t grid_lookup(uint32_t param_1, uint32_t param_2, uint32_t param_3, uint32_t param_4, uint32_t param_5, double_t_ param_6, double_t_ param_7, double_t_ param_8, double_t_ param_9)
    {
#undef DUNW_RET
#define DUNW_RET return 0
    enum { DFUNC_ = 0x6F778, DRET_ = 0x6F77A };
    GFRAME(32);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(32u, 0, 0x1C040010u, 0x00000000u);
    (void)0;
        /* the grid header, read once (nothing is written before the end) through a cursor */
        rcur_t rc_ = RCUR_INIT;
        const float h0_ = BITS2F(RCUR32(&rc_, param_1)), h1_ = BITS2F(RCUR32(&rc_, param_1 + 4u));
        const float h2_ = BITS2F(RCUR32(&rc_, param_1 + 8u)), h3_ = BITS2F(RCUR32(&rc_, param_1 + 12u));
        const uint32_t w4_ = RCUR32(&rc_, param_1 + 16u), w5_ = RCUR32(&rc_, param_1 + 20u);
        int32_t iVar1;
        uint32_t uVar2;
        uint32_t uVar3;
        uint32_t uVar4;
        uint32_t uVar5;
        uint32_t uVar6;
        (iVar1 = (int32_t)(((int32_t)F2I((((float)((param_6 - ((double_t_)(h0_))))) / h2_)))));
        (uVar2 = (uint32_t)(((uint32_t)F2I((((float)((param_8 - ((double_t_)(h0_))))) / h2_)))));
        (uVar6 = (uint32_t)(((uint32_t)F2I((((float)((param_9 - ((double_t_)(h1_))))) / h3_)))));
        (uVar3 = (uint32_t)(uVar2));
        if ((iVar1 < ((int32_t)(uVar2))))
            {
                (uVar4 = (uint32_t)((uVar2 - 1)));
            }
        else
            {
                (uVar4 = (uint32_t)(uVar2));
                if ((((int32_t)(uVar2)) < iVar1))
                    {
                        (uVar3 = (uint32_t)((uVar2 + 1)));
                    }
            }
        (uVar5 = (uint32_t)(uVar6));
        if ((((int32_t)F2I((((float)((param_7 - ((double_t_)(h1_))))) / h3_))) < ((int32_t)(uVar6))))
            {
                (uVar6 = (uint32_t)((uVar6 - 1)));
            }
        else
            if ((((int32_t)(uVar2)) < iVar1))
                {
                    (uVar5 = (uint32_t)((uVar6 + 1)));
                }
        (uVar4 = (uint32_t)((uVar4 & (((int32_t)((~uVar4))) >> 0x1f))));
        (uVar6 = (uint32_t)((uVar6 & (((int32_t)((~uVar6))) >> 0x1f))));
        (uVar2 = (uint32_t)((-((uint32_t)((((int32_t)(uVar3)) < ((int32_t)w4_)))))));
        (uVar3 = (uint32_t)(((uVar3 & uVar2) | ((((int32_t)w4_) - 1u) & (~uVar2)))));
        (uVar2 = (uint32_t)((-((uint32_t)((((int32_t)(uVar5)) < ((int32_t)w5_)))))));
        (uVar2 = (uint32_t)(((uVar5 & uVar2) | ((((int32_t)w5_) - 1u) & (~uVar2)))));
        if (((((int32_t)(uVar4)) <= ((int32_t)(uVar3))) && (((int32_t)(uVar6)) <= ((int32_t)(uVar2)))))
            {
                WR32(param_2, uVar4);
                WR32(param_3, uVar6);
                WR32(param_4, uVar3);
                WR32(param_5, uVar2);
            }
        return ((uint32_t)(((((int32_t)(uVar4)) <= ((int32_t)(uVar3))) && (((int32_t)(uVar6)) <= ((int32_t)(uVar2))))));
    }

void DECOMP_BRIDGE(f_0006F778)(cpu_t *c)
{
    TRACE_ENTER(c, 0x6F778u);
    c->r[3] = (uint32_t)grid_lookup((uint32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (uint32_t)c->r[6], (uint32_t)c->r[7], (double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3], (double_t_)c->f[4]);
}
