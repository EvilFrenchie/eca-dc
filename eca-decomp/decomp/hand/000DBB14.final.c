/* hand-edited (generated C of 0xDBB14, otherwise unchanged): the triangle walk reads its table
   through one read cursor (decomp_rt.h RCUR32) instead of an accessor call and page lookup per word:
   it was the largest caller of the memory accessors in stage 1 (1.5% of the game thread). */
#include "decomp_rt.h"

int32_t d_000DBB14(uint32_t param_1, double_t_ param_2, double_t_ param_3, double_t_ param_4)
    {
#undef DUNW_RET
#define DUNW_RET return 0
    enum { DFUNC_ = 0xDBB14, DRET_ = 0xDBB16 };
    GFRAME(112);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(112u, 0, 0x150B0014u, 0x1A060040u);
    (void)0;
        rcur_t rc_ = RCUR_INIT;   /* the triangle table (RAM): one cursor */
        float fVar1;
        float fVar2;
        uint32_t piVar3;
        int32_t iVar4;
        int32_t iVar5;
        uint32_t pfVar6;
        uint32_t piVar7;
        double_t_ dVar8;
        double_t_ dVar9;
        double_t_ dVar10;
        double_t_ dVar11;
        double_t_ dVar12;
        double_t_ dVar13;
        double_t_ dVar14;
        double_t_ unaff_f28 = (double_t_)g_cpu->f[28];
        (iVar4 = (int32_t)((RD32S(param_1) + (-1))));
        WR32(0x3B34ECu, 0);
        (piVar3 = (uint32_t)((param_1 + (uint32_t)(1) * 4u)));
        if (((-1) < iVar4))
            {
                do
                {
                    DPOLL();
                    {
                        if (((((param_2 <= ((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar3 + (uint32_t)(1) * 4u)))))))) && (param_4 <= ((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar3 + (uint32_t)(3) * 4u))))))))) && (((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar3 + (uint32_t)(4) * 4u))))))) <= param_2)) && (((((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar3 + (uint32_t)(5) * 4u))))))) <= param_3) && ((pfVar6 = (uint32_t)((uint32_t)((piVar3 + (uint32_t)(7) * 4u)))), (((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar3 + (uint32_t)(6) * 4u))))))) <= param_4))) && ((iVar5 = (int32_t)((((int32_t)RCUR32(&rc_, (uint32_t)(piVar3))) + (-1)))), ((-1) < iVar5)))))
                            {
                                (piVar7 = (uint32_t)((piVar3 + (uint32_t)(0x18) * 4u)));
                                do
                                {
                                    DPOLL();
                                    {
                                        (fVar1 = (float)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-0x10)) * 4u)))))));
                                        if ((RDF32(0x14D7E8u) < fVar1))
                                            {
                                                LAB_000dbc3c:
                                                (fVar2 = (float)(((-(((float)(((float)RS(FMADD_(((double_t_)(BITS2F(RCUR32(&rc_, (uint32_t)(pfVar6))))), param_2, ((double_t_)(((float)((((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-0xf)) * 4u))))))) * param_4)))))))))) + BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-0xe)) * 4u))))))) / fVar1)));
                                                (dVar8 = (double_t_)(((double_t_)(fVar2))));
                                                if ((dVar8 <= param_3))
                                                    {
                                                        (dVar10 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-10)) * 4u)))))))));
                                                        (dVar12 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-9)) * 4u)))))))));
                                                        (dVar9 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-0xc)) * 4u)))))))));
                                                        (dVar14 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-7)) * 4u)))))))));
                                                        if ((RDF32(0x14D7E8u) <= (fVar1 * ((float)RS(FMADD_(((float)((dVar10 - param_4))), ((float)((dVar12 - dVar9))), -(fpr_t)((((float)((dVar9 - param_2))) * ((float)((dVar14 - dVar10)))))))))))
                                                            {
                                                                (dVar11 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-6)) * 4u)))))))));
                                                                (dVar13 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-4)) * 4u)))))))));
                                                                if ((RDF32(0x14D7E8u) <= (fVar1 * ((float)RS(FMADD_(((float)((dVar14 - param_4))), ((float)((dVar11 - dVar12))), -(fpr_t)((((float)((dVar12 - param_2))) * ((float)((dVar13 - dVar14)))))))))))
                                                                    {
                                                                        (dVar12 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-3)) * 4u)))))))));
                                                                        (dVar14 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-1)) * 4u)))))))));
                                                                        if ((RDF32(0x14D7E8u) <= (fVar1 * ((float)RS(FMADD_(((float)((dVar13 - param_4))), ((float)((dVar12 - dVar11))), -(fpr_t)((((float)((dVar11 - param_2))) * ((float)((dVar14 - dVar13)))))))))))
                                                                            {
                                                                                if ((RDF32(0x14D7E8u) <= (fVar1 * ((float)RS(FMADD_(((float)((dVar14 - param_4))), ((float)((dVar9 - dVar12))), -(fpr_t)((((float)((dVar12 - param_2))) * ((float)((dVar10 - dVar14)))))))))))
                                                                                    {
                                                                                        if ((RD32S(0x3B34ECu) == 0))
                                                                                            {
                                                                                                (dVar8 = (double_t_)(((double_t_)(((float)((param_3 - dVar8)))))));
                                                                                            }
                                                                                        else
                                                                                            {
                                                                                                (dVar8 = (double_t_)(((double_t_)(((float)((param_3 - dVar8)))))));
                                                                                                if ((unaff_f28 <= dVar8))
                                                                                                    goto LAB_000dbd5c;
                                                                                            }
                                                                                        WR32(0x3B34ECu, ((int32_t)RCUR32(&rc_, (uint32_t)(piVar7))));
                                                                                        WRF32(0x3B34F0u, ((float)((dVar8 * dVar8))));
                                                                                        WRF32(0x3B34F4u, ((float)(param_2)));
                                                                                        WRF32(0x3B350Cu, ((float)(param_4)));
                                                                                        (unaff_f28 = (double_t_)(dVar8));
                                                                                        WRF32(0x3B34F8u, BITS2F(RCUR32(&rc_, (uint32_t)(pfVar6))));
                                                                                        WR32(0x3B34FCu, pfVar6);
                                                                                        WRF32(0x3B3500u, BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-0xe)) * 4u))))));
                                                                                        WRF32(0x3B3504u, fVar2);
                                                                                        WRF32(0x3B3508u, fVar1);
                                                                                        WRF32(0x3B3510u, BITS2F(((int32_t)RCUR32(&rc_, (uint32_t)((piVar7 + (uint32_t)((-0xf)) * 4u))))));
                                                                                    }
                                                                            }
                                                                    }
                                                            }
                                                    }
                                            }
                                        else
                                            if (((RD32S(0x173B5Cu) != 0) && (fVar1 != RDF32(0x14D7E8u))))
                                                { DPOLL(); goto LAB_000dbc3c; }
                                        LAB_000dbd5c:
                                        (iVar5 = (int32_t)((iVar5 + (-1))));
                                        (piVar7 = (uint32_t)((piVar7 + (uint32_t)(0x12) * 4u)));
                                        (pfVar6 = (uint32_t)((pfVar6 + (uint32_t)(0x12) * 4u)));
                                    }
                                } while (((-1) < iVar5));
                            }
                        (iVar4 = (int32_t)((iVar4 + (-1))));
                        (piVar3 = (uint32_t)(((piVar3 + (uint32_t)((((int32_t)RCUR32(&rc_, (uint32_t)(piVar3))) * 0x12)) * 4u) + (uint32_t)(7) * 4u)));
                    }
                } while (((-1) < iVar4));
            }
        return RD32S(0x3B34ECu);
    }

void DECOMP_BRIDGE(f_000DBB14)(cpu_t *c)
{
    TRACE_ENTER(c, 0xDBB14u);
    c->r[3] = (uint32_t)d_000DBB14((uint32_t)c->r[3], (double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3]);
}
