/* 0x25E54 (the player car: a bounding-box test against a list of boxes and their triangles, in
   ROM): its generated C with the list read through one read cursor (decomp_rt.h RCUR32) instead
   of a ROM block lookup per word, as 0xDAFC4. 12 reads. */
#include "decomp_rt.h"

uint32_t d_00025E54(uint32_t param_1, uint32_t param_2, double_t_ param_3, double_t_ param_4, double_t_ param_5, double_t_ param_6, double_t_ param_7, double_t_ param_8, double_t_ param_9)
    {
#undef DUNW_RET
#define DUNW_RET return 0
    enum { DFUNC_ = 0x25E54, DRET_ = 0x25E56 };
    GBASE(param_1, 0, 32);
    GFRAME(368);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(368u, 1, 0x180800C0u, 0x0E0600E0u);
        float fVar1;
        float fVar2;
        float fVar3;
        int32_t iVar4;
        uint32_t uVar5;
        int32_t iVar6;
        int32_t iVar7;
        uint32_t piVar8;
        int32_t iVar9;
        uint32_t piVar10;
        uint32_t pfVar11;
        double_t_ dVar12;
        double_t_ dVar13;
        double_t_ dVar14;
        double_t_ dVar15;
        rcur_t rc_ = RCUR_INIT;   /* the box list (ROM): one cursor */
        WRF32((sp0_ + (uint32_t)-188), ((float)(param_7)));
        WRF32((sp0_ + (uint32_t)-332), ((float)(param_8)));
        (dVar13 = (double_t_)((-param_9)));
        (uVar5 = (uint32_t)(0));
        (fVar1 = (float)(RDF32(0xF69E0u)));
        if ((BRD32S(bp_param_1, 0, param_1) != 0))
            {
                (fVar1 = (float)(BITS2F(BRD32S(bp_param_1, 28, (param_1 + (uint32_t)(7) * 4u)))));
            }
        (dVar14 = (double_t_)(((double_t_)(fVar1))));
        (dVar15 = (double_t_)(param_3));
        (dVar12 = (double_t_)(param_6));
        if ((param_6 < param_3))
            {
                (dVar15 = (double_t_)(param_6));
                (dVar12 = (double_t_)(param_3));
            }
        WRF32((sp0_ + (uint32_t)-316), ((float)((dVar12 + param_9))));
        WRF32((sp0_ + (uint32_t)-300), ((float)((dVar15 - param_9))));
        if ((param_4 <= ((double_t_)(RDF32((sp0_ + (uint32_t)-188))))))
            {
                (dVar12 = (double_t_)(((double_t_)(RDF32((sp0_ + (uint32_t)-188))))));
                (dVar15 = (double_t_)(param_4));
            }
        else
            {
                (dVar15 = (double_t_)(((double_t_)(RDF32((sp0_ + (uint32_t)-188))))));
                (dVar12 = (double_t_)(param_4));
            }
        WRF32((sp0_ + (uint32_t)-284), ((float)((dVar12 + param_9))));
        WRF32((sp0_ + (uint32_t)-268), ((float)((dVar15 - param_9))));
        if ((param_5 <= ((double_t_)(RDF32((sp0_ + (uint32_t)-332))))))
            {
                (dVar12 = (double_t_)(((double_t_)(RDF32((sp0_ + (uint32_t)-332))))));
                (dVar15 = (double_t_)(param_5));
            }
        else
            {
                (dVar15 = (double_t_)(((double_t_)(RDF32((sp0_ + (uint32_t)-332))))));
                (dVar12 = (double_t_)(param_5));
            }
        WRF32((sp0_ + (uint32_t)-252), ((float)((dVar12 + param_9))));
        WRF32((sp0_ + (uint32_t)-236), ((float)((dVar15 - param_9))));
        (iVar6 = (int32_t)(((int32_t)RCUR32(&rc_, param_2))));
        (piVar8 = (uint32_t)((param_2 + (uint32_t)(1) * 4u)));
        WRF64((sp0_ + (uint32_t)-224), param_6);
        WRF64((sp0_ + (uint32_t)-216), param_5);
        WRF64((sp0_ + (uint32_t)-208), param_4);
        /* the bounds and arguments the loops read back from the stack: written once above, and
           nothing in the loops writes them (0x26138 writes only its outputs at sp-360..-352) */
        const float b300_ = RDF32(sp0_ - 300u), b268_ = RDF32(sp0_ - 268u), b236_ = RDF32(sp0_ - 236u);
        const float b316_ = RDF32(sp0_ - 316u), b284_ = RDF32(sp0_ - 284u), b252_ = RDF32(sp0_ - 252u);
        const double_t_ a208_ = RDF64(sp0_ - 208u), a216_ = RDF64(sp0_ - 216u), a224_ = RDF64(sp0_ - 224u);
        const float a188_ = RDF32(sp0_ - 188u), a332_ = RDF32(sp0_ - 332u);
        while (((iVar6 = (int32_t)((iVar6 + (-1)))), ((-1) < iVar6)))
        {
            DPOLL();
            {
                (iVar7 = (int32_t)(((int32_t)RCUR32(&rc_, piVar8))));
                if ((((((b300_ <= BITS2F(((int32_t)RCUR32(&rc_, (piVar8 + (uint32_t)(1) * 4u))))) && (b268_ <= BITS2F(((int32_t)RCUR32(&rc_, (piVar8 + (uint32_t)(2) * 4u)))))) && (b236_ <= BITS2F(((int32_t)RCUR32(&rc_, (piVar8 + (uint32_t)(3) * 4u)))))) && ((BITS2F(((int32_t)RCUR32(&rc_, (piVar8 + (uint32_t)(4) * 4u)))) <= b316_) && (BITS2F(((int32_t)RCUR32(&rc_, (piVar8 + (uint32_t)(5) * 4u)))) <= b284_))) && ((pfVar11 = (uint32_t)((uint32_t)((piVar8 + (uint32_t)(7) * 4u)))), (BITS2F(((int32_t)RCUR32(&rc_, (piVar8 + (uint32_t)(6) * 4u)))) <= b252_))))
                    {
                        (piVar10 = (uint32_t)((piVar8 + (uint32_t)(0x18) * 4u)));
                        (iVar9 = (int32_t)(iVar7));
                        while (((iVar9 = (int32_t)((iVar9 + (-1)))), ((-1) < iVar9)))
                        {
                            DPOLL();
                            {
                                (fVar1 = (float)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)((-0x10)) * 4u))))));
                                (dVar15 = (double_t_)(((double_t_)(fVar1))));
                                (fVar2 = (float)(BITS2F(RCUR32(&rc_, pfVar11))));
                                (fVar3 = (float)(BITS2F(((int32_t)RCUR32(&rc_, (piVar10 + (uint32_t)((-0xf)) * 4u))))));
                                if ((((dVar15 <= ((double_t_)(RDF32(0xF69E4u)))) && ((dVar15 = (double_t_)(DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)(pfVar11)); uint32_t da1_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-360))); uint32_t da2_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-356))); uint32_t da3_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-352))); double_t_ da4_ = (double_t_)((fpr_t)(param_3)); double_t_ da5_ = (double_t_)((fpr_t)(a208_)); double_t_ da6_ = (double_t_)((fpr_t)(a216_)); double_t_ da7_ = (double_t_)((fpr_t)(((double_t_)(((float)(((float)RS(FMADD_(((double_t_)(fVar2)), dVar13, a224_))))))))); double_t_ da8_ = (double_t_)((fpr_t)(((double_t_)(((float)(((float)RS(FMADD_(dVar15, dVar13, ((double_t_)(a188_))))))))))); double_t_ da9_ = (double_t_)((fpr_t)(((double_t_)(((float)(((float)RS(FMADD_(((double_t_)(fVar3)), dVar13, ((double_t_)(a332_))))))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->f[1] = (fpr_t)(da4_); g_cpu->f[2] = (fpr_t)(da5_); g_cpu->f[3] = (fpr_t)(da6_); g_cpu->f[4] = (fpr_t)(da7_); g_cpu->f[5] = (fpr_t)(da8_); g_cpu->f[6] = (fpr_t)(da9_);, d_00026138(da0_, da1_, da2_, da3_, da4_, da5_, da6_, da7_, da8_, da9_)))), (RDF64(0xF69E8u) < dVar15))) && (dVar15 < dVar14)))
                                    {
                                        (uVar5 = (uint32_t)(1));
                                        (iVar4 = (int32_t)(((int32_t)RCUR32(&rc_, piVar10))));
                                        BWR32(bp_param_1, 4, (param_1 + (uint32_t)(1) * 4u), ((int32_t)F2BITS((float)(fVar2))));
                                        BWR32(bp_param_1, 8, (param_1 + (uint32_t)(2) * 4u), ((int32_t)F2BITS((float)(fVar1))));
                                        BWR32(bp_param_1, 12, (param_1 + (uint32_t)(3) * 4u), ((int32_t)F2BITS((float)(fVar3))));
                                        BWR32(bp_param_1, 0, param_1, iVar4);
                                        BWR32(bp_param_1, 16, (param_1 + (uint32_t)(4) * 4u), RD32S((sp0_ + (uint32_t)-360)));
                                        BWR32(bp_param_1, 20, (param_1 + (uint32_t)(5) * 4u), RD32S((sp0_ + (uint32_t)-356)));
                                        BWR32(bp_param_1, 24, (param_1 + (uint32_t)(6) * 4u), RD32S(((sp0_ + (uint32_t)-352) + (uint32_t)(0) * 4u)));
                                        BWR32(bp_param_1, 28, (param_1 + (uint32_t)(7) * 4u), ((int32_t)F2BITS((float)(((float)(dVar15))))));
                                        (dVar14 = (double_t_)(dVar15));
                                    }
                                (piVar10 = (uint32_t)((piVar10 + (uint32_t)(0x12) * 4u)));
                                (pfVar11 = (uint32_t)((pfVar11 + (uint32_t)(0x12) * 4u)));
                            }
                        }
                    }
                (piVar8 = (uint32_t)(((piVar8 + (uint32_t)((iVar7 * 0x12)) * 4u) + (uint32_t)(7) * 4u)));
            }
        }
        return uVar5;
    }

void DECOMP_BRIDGE(f_00025E54)(cpu_t *c)
{
    TRACE_ENTER(c, 0x25E54u);
    c->r[3] = (uint32_t)d_00025E54((uint32_t)c->r[3], (uint32_t)c->r[4], (double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3], (double_t_)c->f[4], (double_t_)c->f[5], (double_t_)c->f[6], (double_t_)c->f[7]);
}
