/* hand-edited (generated C of 0xDAFC4, otherwise unchanged): the collision test walks its table of
   boxes and triangles (in ROM) through one read cursor (decomp_rt.h RCUR32) instead of a ROM block
   lookup per word: it made ~40% of the game's ROM reads in stage 1 driving. */
#include "decomp_rt.h"

int32_t collision_test(uint32_t param_1, double_t_ param_2, double_t_ param_3, double_t_ param_4, double_t_ param_5, double_t_ param_6, double_t_ param_7)
    {
#undef DUNW_RET
#define DUNW_RET return 0
    enum { DFUNC_ = 0xDAFC4, DRET_ = 0xDAFC6 };
    GFRAME(176);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(176u, 0, 0x1D030014u, 0x0E120020u);
    (void)0;
        rcur_t rc_ = RCUR_INIT;   /* the collision table (ROM): one cursor */
        float fVar1;
        float fVar2;
        float fVar3;
        float fVar4;
        uint32_t piVar5;
        int32_t iVar6;
        int32_t iVar7;
        uint32_t pfVar8;
        int32_t iVar9;
        uint32_t piVar10;
        double_t_ dVar11;
        double_t_ dVar12;
        double_t_ dVar13;
        double_t_ dVar14;
        double_t_ dVar15;
        double_t_ dVar16;
        double_t_ dVar17;
        double_t_ dVar18;
        double_t_ dVar19;
        double_t_ dVar20;
        double_t_ dVar21;
        double_t_ dVar22;
        double_t_ dVar23;
        double_t_ dVar24;
        double_t_ unaff_f24 = (double_t_)g_cpu->f[24];
        double_t_ dVar25;
        double_t_ dVar26;
        double_t_ dVar27;
        WR32(0x3B34ECu, 0);
        WR32(0x3B34FCu, (uint32_t)(0x0));
        (dVar25 = (double_t_)(((double_t_)(RDF32(0x14D7D8u)))));
        if ((param_2 < param_5))
            {
                (dVar19 = (double_t_)(param_5));
                (dVar20 = (double_t_)(param_2));
            }
        else
            {
                (dVar19 = (double_t_)(param_2));
                (dVar20 = (double_t_)(param_5));
            }
        if ((param_3 < param_6))
            {
                (dVar21 = (double_t_)(param_6));
                (dVar22 = (double_t_)(param_3));
            }
        else
            {
                (dVar21 = (double_t_)(param_3));
                (dVar22 = (double_t_)(param_6));
            }
        if ((param_4 < param_7))
            {
                (dVar23 = (double_t_)(param_7));
                (dVar24 = (double_t_)(param_4));
            }
        else
            {
                (dVar23 = (double_t_)(param_4));
                (dVar24 = (double_t_)(param_7));
            }
        (iVar6 = (int32_t)(((int32_t)RCUR32(&rc_, param_1))));
        (piVar5 = (uint32_t)((param_1 + (uint32_t)(1) * 4u)));
        do
        {
            DPOLL();
            {
                (iVar6 = (int32_t)((iVar6 + (-1))));
                if ((iVar6 < 0))
                    {
                        return RD32S(0x3B34ECu);
                    }
                if (((((dVar20 <= ((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar5 + (uint32_t)(1) * 4u))))))) && (dVar22 <= ((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar5 + (uint32_t)(2) * 4u)))))))) && (dVar24 <= ((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar5 + (uint32_t)(3) * 4u)))))))) && (((((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar5 + (uint32_t)(4) * 4u)))))) <= dVar19) && (((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar5 + (uint32_t)(5) * 4u)))))) <= dVar21)) && ((pfVar8 = (uint32_t)((uint32_t)((piVar5 + (uint32_t)(7) * 4u)))), ((((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar5 + (uint32_t)(6) * 4u)))))) <= dVar23) && ((iVar7 = (int32_t)((((int32_t)RCUR32(&rc_, piVar5)) + (-1)))), ((-1) < iVar7)))))))
                    {
                        (piVar10 = (uint32_t)((piVar5 + (uint32_t)(0x18) * 4u)));
                        do
                        {
                            DPOLL();
                            {
                                (dVar26 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0x10) * 4u))))))));
                                (dVar11 = (double_t_)(((double_t_)(BITS2F(RCUR32(&rc_, pfVar8))))));
                                (dVar27 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0xf) * 4u))))))));
                                (fVar1 = (float)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0xe) * 4u))))));
                                (dVar16 = (double_t_)(((double_t_)((((float)(((float)RS(FMADD_(dVar27, param_4, ((double_t_)(((float)(((float)RS(FMADD_(dVar11, param_2, ((double_t_)(((float)((dVar26 * param_3))))))))))))))))) + fVar1)))));
                                if ((dVar16 <= dVar25))
                                    {
                                        (dVar18 = (double_t_)(((double_t_)((((float)(((float)RS(FMADD_(dVar27, param_7, ((double_t_)(((float)(((float)RS(FMADD_(dVar11, param_5, ((double_t_)(((float)((dVar26 * param_6))))))))))))))))) + fVar1)))));
                                        if ((dVar25 < dVar18))
                                            {
                                                (dVar16 = (double_t_)((-dVar16)));
                                                LAB_000db1b4:
                                                (fVar2 = (float)((RDF32(0x14D7DCu) / ((float)((dVar16 + dVar18))))));
                                                (iVar9 = (int32_t)(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0xd) * 4u)))));
                                                (fVar3 = (float)((((float)(((float)RS(FMADD_(dVar16, param_5, ((double_t_)(((float)((dVar18 * param_2)))))))))) * fVar2)));
                                                (dVar13 = (double_t_)(((double_t_)(fVar3))));
                                                (fVar4 = (float)((((float)(((float)RS(FMADD_(dVar16, param_6, ((double_t_)(((float)((dVar18 * param_3)))))))))) * fVar2)));
                                                (dVar12 = (double_t_)(((double_t_)(fVar4))));
                                                (fVar2 = (float)((((float)(((float)RS(FMADD_(dVar16, param_7, ((double_t_)(((float)((dVar18 * param_4)))))))))) * fVar2)));
                                                (dVar16 = (double_t_)(((double_t_)(fVar2))));
                                                if ((iVar9 == 1))
                                                    {
                                                        (dVar27 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-10) * 4u))))))));
                                                        (dVar18 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-9) * 4u))))))));
                                                        (dVar11 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0xc) * 4u))))))));
                                                        (dVar17 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-7) * 4u))))))));
                                                        if ((dVar25 <= ((double_t_)(((float)((dVar26 * ((double_t_)(((float)RS(FMADD_(((float)((dVar27 - dVar16))), ((float)((dVar18 - dVar11))), -(fpr_t)((((float)((dVar11 - dVar13))) * ((float)((dVar17 - dVar27)))))))))))))))))
                                                            {
                                                                (dVar14 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-6) * 4u))))))));
                                                                (dVar15 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-4) * 4u))))))));
                                                                if ((dVar25 <= ((double_t_)(((float)((dVar26 * ((double_t_)(((float)RS(FMADD_(((float)((dVar17 - dVar16))), ((float)((dVar14 - dVar18))), -(fpr_t)((((float)((dVar18 - dVar13))) * ((float)((dVar15 - dVar17)))))))))))))))))
                                                                    {
                                                                        (dVar18 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-3) * 4u))))))));
                                                                        (dVar17 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-1) * 4u))))))));
                                                                        if ((dVar25 <= ((double_t_)(((float)((dVar26 * ((double_t_)(((float)RS(FMADD_(((float)((dVar15 - dVar16))), ((float)((dVar18 - dVar14))), -(fpr_t)((((float)((dVar14 - dVar13))) * ((float)((dVar17 - dVar15)))))))))))))))))
                                                                            {
                                                                                (dVar11 = (double_t_)(((double_t_)(((float)((dVar26 * ((double_t_)(((float)RS(FMADD_(((float)((dVar17 - dVar16))), ((float)((dVar11 - dVar18))), -(fpr_t)((((float)((dVar18 - dVar13))) * ((float)((dVar27 - dVar17)))))))))))))))));
                                                                                LAB_000db408:
                                                                                if ((dVar25 <= dVar11))
                                                                                    goto LAB_000db410;
                                                                            }
                                                                    }
                                                            }
                                                    }
                                                else
                                                    if ((iVar9 < 2))
                                                        {
                                                            if ((iVar9 != 0))
                                                                goto LAB_000db410;
                                                            (dVar27 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0xb) * 4u))))))));
                                                            (dVar18 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-7) * 4u))))))));
                                                            (dVar26 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-10) * 4u))))))));
                                                            (dVar17 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-8) * 4u))))))));
                                                            if ((dVar25 <= ((double_t_)(((float)((dVar11 * ((double_t_)(((float)RS(FMADD_(((float)((dVar27 - dVar12))), ((float)((dVar18 - dVar26))), -(fpr_t)((((float)((dVar26 - dVar16))) * ((float)((dVar17 - dVar27)))))))))))))))))
                                                                {
                                                                    (dVar14 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-4) * 4u))))))));
                                                                    (dVar15 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-5) * 4u))))))));
                                                                    if ((dVar25 <= ((double_t_)(((float)((dVar11 * ((double_t_)(((float)RS(FMADD_(((float)((dVar17 - dVar12))), ((float)((dVar14 - dVar18))), -(fpr_t)((((float)((dVar18 - dVar16))) * ((float)((dVar15 - dVar17)))))))))))))))))
                                                                        {
                                                                            (dVar18 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-1) * 4u))))))));
                                                                            (dVar17 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-2) * 4u))))))));
                                                                            if ((dVar25 <= ((double_t_)(((float)((dVar11 * ((double_t_)(((float)RS(FMADD_(((float)((dVar15 - dVar12))), ((float)((dVar18 - dVar14))), -(fpr_t)((((float)((dVar14 - dVar16))) * ((float)((dVar17 - dVar15)))))))))))))))))
                                                                                {
                                                                                    (dVar11 = (double_t_)(((double_t_)(((float)((dVar11 * ((double_t_)(((float)RS(FMADD_(((float)((dVar17 - dVar12))), ((float)((dVar26 - dVar18))), -(fpr_t)((((float)((dVar18 - dVar16))) * ((float)((dVar27 - dVar17)))))))))))))))));
                                                                                    { DPOLL(); goto LAB_000db408; }
                                                                                }
                                                                        }
                                                                }
                                                        }
                                                    else
                                                        if ((iVar9 == 2))
                                                            {
                                                                (dVar26 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0xc) * 4u))))))));
                                                                (dVar18 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-8) * 4u))))))));
                                                                (dVar11 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0xb) * 4u))))))));
                                                                (dVar17 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-9) * 4u))))))));
                                                                if ((dVar25 <= ((double_t_)(((float)((dVar27 * ((double_t_)(((float)RS(FMADD_(((float)((dVar26 - dVar13))), ((float)((dVar18 - dVar11))), -(fpr_t)((((float)((dVar11 - dVar12))) * ((float)((dVar17 - dVar26)))))))))))))))))
                                                                    {
                                                                        (dVar14 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-5) * 4u))))))));
                                                                        (dVar15 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-6) * 4u))))))));
                                                                        if ((dVar25 <= ((double_t_)(((float)((dVar27 * ((double_t_)(((float)RS(FMADD_(((float)((dVar17 - dVar13))), ((float)((dVar14 - dVar18))), -(fpr_t)((((float)((dVar18 - dVar12))) * ((float)((dVar15 - dVar17)))))))))))))))))
                                                                            {
                                                                                (dVar18 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-2) * 4u))))))));
                                                                                (dVar17 = (double_t_)(((double_t_)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-3) * 4u))))))));
                                                                                if ((dVar25 <= ((double_t_)(((float)((dVar27 * ((double_t_)(((float)RS(FMADD_(((float)((dVar15 - dVar13))), ((float)((dVar18 - dVar14))), -(fpr_t)((((float)((dVar14 - dVar12))) * ((float)((dVar17 - dVar15)))))))))))))))))
                                                                                    {
                                                                                        (dVar11 = (double_t_)(((double_t_)(((float)((dVar27 * ((double_t_)(((float)RS(FMADD_(((float)((dVar17 - dVar13))), ((float)((dVar11 - dVar18))), -(fpr_t)((((float)((dVar18 - dVar12))) * ((float)((dVar26 - dVar17)))))))))))))))));
                                                                                        { DPOLL(); goto LAB_000db408; }
                                                                                    }
                                                                            }
                                                                    }
                                                            }
                                                        else
                                                            {
                                                                LAB_000db410:
                                                                if ((RD32S(0x3B34ECu) == 0))
                                                                    {
                                                                        (dVar11 = (double_t_)(((double_t_)(((float)RS(FMADD_(((float)((param_6 - dVar12))), ((float)((param_6 - dVar12))), ((float)RS(FMADD_(((float)((param_7 - dVar16))), ((float)((param_7 - dVar16))), (((float)((param_5 - dVar13))) * ((float)((param_5 - dVar13))))))))))))));
                                                                    }
                                                                else
                                                                    {
                                                                        (dVar11 = (double_t_)(((double_t_)(((float)RS(FMADD_(((float)((param_6 - dVar12))), ((float)((param_6 - dVar12))), ((float)RS(FMADD_(((float)((param_7 - dVar16))), ((float)((param_7 - dVar16))), (((float)((param_5 - dVar13))) * ((float)((param_5 - dVar13))))))))))))));
                                                                        if ((unaff_f24 <= dVar11))
                                                                            goto LAB_000db4a4;
                                                                    }
                                                                WR32(0x3B34ECu, ((int32_t)RCUR32(&rc_, piVar10)));
                                                                WRF32(0x3B34F0u, ((float)(dVar11)));
                                                                (unaff_f24 = (double_t_)(dVar11));
                                                                WRF32(0x3B34F4u, fVar3);
                                                                WRF32(0x3B34F8u, BITS2F(RCUR32(&rc_, pfVar8)));
                                                                WR32(0x3B34FCu, pfVar8);
                                                                WRF32(0x3B3500u, fVar1);
                                                                WRF32(0x3B3504u, fVar4);
                                                                WRF32(0x3B3508u, BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0x10) * 4u)))));
                                                                WRF32(0x3B350Cu, fVar2);
                                                                WRF32(0x3B3510u, BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)(-0xf) * 4u)))));
                                                            }
                                            }
                                    }
                                else
                                    if ((RD32S(0x173B5Cu) != 0))
                                        {
                                            (dVar18 = (double_t_)(((double_t_)((((float)(((float)RS(FMADD_(dVar27, param_7, ((double_t_)(((float)(((float)RS(FMADD_(dVar11, param_5, ((double_t_)(((float)((dVar26 * param_6))))))))))))))))) + fVar1)))));
                                            if ((dVar18 < dVar25))
                                                {
                                                    (dVar18 = (double_t_)((-dVar18)));
                                                    { DPOLL(); goto LAB_000db1b4; }
                                                }
                                        }
                                LAB_000db4a4:
                                (iVar7 = (int32_t)((iVar7 + (-1))));
                                (piVar10 = (uint32_t)((piVar10 + (uint32_t)(0x12) * 4u)));
                                (pfVar8 = (uint32_t)((pfVar8 + (uint32_t)(0x12) * 4u)));
                            }
                        } while (((-1) < iVar7));
                    }
                (piVar5 = (uint32_t)(((piVar5 + (uint32_t)((((int32_t)RCUR32(&rc_, piVar5)) * 0x12)) * 4u) + (uint32_t)(7) * 4u)));
            }
        } while (1);
    }

void DECOMP_BRIDGE(f_000DAFC4)(cpu_t *c)
{
    TRACE_ENTER(c, 0xDAFC4u);
    c->r[3] = (uint32_t)collision_test((uint32_t)c->r[3], (double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3], (double_t_)c->f[4], (double_t_)c->f[5], (double_t_)c->f[6]);
}
