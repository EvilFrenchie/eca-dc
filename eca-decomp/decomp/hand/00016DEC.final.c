/* 0x16DEC (object scripts: the crowds): its generated C with the first loop iteration's poll and
   wait counter ahead of the base pointer and the constants (most calls only count down and return). */
#include "decomp_rt.h"

void d_00016DEC(uint32_t param_1)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x16DEC, DRET_ = 0x16DEE };
    GFRAME(256);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(256u, 1, 0x17090054u, 0x0F050078u);
        float fVar1;
        float fVar2;
        float fVar3;
        double_t_ dVar4;
        int32_t iVar5;
        uint32_t puVar6;
        uint32_t uVar7;
        uint32_t pcVar8;
        uint32_t uVar9;
        double_t_ dVar10;
        double_t_ dVar11;
        double_t_ dVar12;
        /* the first iteration's poll and wait counter before the rest of the entry: most calls only
           count down (the same accesses in the same order; the base pointer and the constants are
           reads with no effect, made after) */
        DPOLL();
        (iVar5 = (int32_t)(RD32((param_1 + (uint32_t)(0x25) * 4u))));
        WR32((param_1 + (uint32_t)(0x25) * 4u), (iVar5 + (-1)));
        if ((0 < iVar5))
            return;
        GBASE(param_1, 0, 396);
        (dVar4 = (double_t_)(RDF64(0xF3538u)));
        (dVar12 = (double_t_)(((double_t_)(RDF32(0xF3528u)))));
        goto first_;
        do
        {
            DPOLL();
            {
                (iVar5 = (int32_t)(BRD32(bp_param_1, 148, (param_1 + (uint32_t)(0x25) * 4u))));
                BWR32(bp_param_1, 148, (param_1 + (uint32_t)(0x25) * 4u), (iVar5 + (-1)));
                if ((0 < iVar5))
                    {
                        return;
                    }
                first_:;
                if ((0x4b < RD32((uint32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))))))
                    {
                        switchD_00016ea8_caseD_3:
                        DCALLV(d_000D806C());
                        goto LAB_000182ec;
                    }
                switch (RD32((uint32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)))))
                    {
                        case 0:
                            BWR32(bp_param_1, 220, (param_1 + (uint32_t)(0x37) * 4u), 0);
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                            BWR32(bp_param_1, 20, (param_1 + (uint32_t)(5) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))));
                            break;
                        case 1:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            BWR32(bp_param_1, 220, (param_1 + (uint32_t)(0x37) * 4u), 1);
                            goto LAB_00017014;
                        case 2:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            BWR32(bp_param_1, 220, (param_1 + (uint32_t)(0x37) * 4u), 2);
                            LAB_00017014:
                            (uVar9 = (uint32_t)(RD32((uint32_t)((iVar5 + 0x14)))));
                            BWR32(bp_param_1, 216, (param_1 + (uint32_t)(0x36) * 4u), 0);
                            BWR32(bp_param_1, 212, (param_1 + (uint32_t)(0x35) * 4u), 0);
                            BWR32(bp_param_1, 340, (param_1 + (uint32_t)(0x55) * 4u), uVar9);
                            break;
                        default:
                            { DPOLL(); goto switchD_00016ea8_caseD_3; }
                        case 4:
                            BWR32(bp_param_1, 220, (param_1 + (uint32_t)(0x37) * 4u), 3);
                            (uVar9 = (uint32_t)(RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x14)))));
                            BWR32(bp_param_1, 216, (param_1 + (uint32_t)(0x36) * 4u), 0);
                            BWR32(bp_param_1, 212, (param_1 + (uint32_t)(0x35) * 4u), 0);
                            BWR32(bp_param_1, 344, (param_1 + (uint32_t)(0x56) * 4u), uVar9);
                            break;
                        case 5:
                            BWR32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u), 1);
                            DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(BRD32(bp_param_1, 0, param_1))); uint32_t da1_ = (uint32_t)((uint32_t)(RD32(0xF34B4u))); int32_t da2_ = (int32_t)((uint32_t)(0xffff)); int32_t da3_ = (int32_t)((uint32_t)(0xF34B8u)); uint32_t da4_ = (uint32_t)((uint32_t)(param_1)); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->r[7] = (uint32_t)(da4_);, d_000DC1BC(da0_, da1_, da2_, da3_, da4_));
                            (uVar9 = (uint32_t)(BRD32(bp_param_1, 0, param_1)));
                            (uVar7 = (uint32_t)(0x10000));
                            (pcVar8 = (uint32_t)(0xF34D8u));
                            (puVar6 = (uint32_t)(RD32(0xF34D4u)));
                            goto LAB_00017168;
                        case 6:
                            BWR32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u), 1);
                            DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(BRD32(bp_param_1, 0, param_1))); uint32_t da1_ = (uint32_t)((uint32_t)(RD32(0xF34D4u))); int32_t da2_ = (int32_t)((uint32_t)(0x10000)); int32_t da3_ = (int32_t)((uint32_t)(0xF34D8u)); uint32_t da4_ = (uint32_t)((uint32_t)(param_1)); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->r[7] = (uint32_t)(da4_);, d_000DC1BC(da0_, da1_, da2_, da3_, da4_));
                            BWR32(bp_param_1, 232, (param_1 + (uint32_t)(0x3a) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))));
                            break;
                        case 7:
                            BWR32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u), 0);
                            break;
                        case 8:
                            BWR32(bp_param_1, 236, (param_1 + (uint32_t)(0x3b) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 4))));
                            BWR32(bp_param_1, 240, (param_1 + (uint32_t)(0x3c) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))));
                            BWR32(bp_param_1, 244, (param_1 + (uint32_t)(0x3d) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0xc))));
                            break;
                        case 9:
                            (iVar5 = (int32_t)(RD32S((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x14)))));
                            if ((iVar5 == 0))
                                {
                                    (iVar5 = (int32_t)(DCALLR(int32_t da0_ = (int32_t)((uint32_t)(BRD32(bp_param_1, 20, (param_1 + (uint32_t)(5) * 4u)))); g_cpu->r[3] = (uint32_t)(da0_);, d_00018E28(da0_))));
                                }
                            (fVar2 = (float)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))));
                            BWRF32(bp_param_1, 356, (param_1 + (uint32_t)(0x59) * 4u), fVar2);
                            if ((((double_t_)(fVar2)) == dVar12))
                                {
                                    DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(iVar5)); uint32_t da1_ = (uint32_t)((uint32_t)((param_1 + (uint32_t)(0x57) * 4u))); uint32_t da2_ = (uint32_t)((uint32_t)((param_1 + (uint32_t)(0x58) * 4u))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_);, d_0007A21C(da0_, da1_, da2_));
                                    (uVar9 = (uint32_t)(BRD32(bp_param_1, 0, param_1)));
                                    (uVar7 = (uint32_t)(0x10));
                                    (pcVar8 = (uint32_t)(0xF34F4u));
                                    (puVar6 = (uint32_t)(RD32(0xF34F0u)));
                                }
                            else
                                {
                                    DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(iVar5)); uint32_t da1_ = (uint32_t)((uint32_t)((param_1 + (uint32_t)(0x57) * 4u))); uint32_t da2_ = (uint32_t)((uint32_t)((param_1 + (uint32_t)(0x58) * 4u))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_);, d_0007A21C(da0_, da1_, da2_));
                                    (uVar9 = (uint32_t)(BRD32(bp_param_1, 0, param_1)));
                                    (uVar7 = (uint32_t)(0x10));
                                    (pcVar8 = (uint32_t)(0xF3510u));
                                    (puVar6 = (uint32_t)(RD32(0xF350Cu)));
                                }
                            LAB_00017168:
                            DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(uVar9)); uint32_t da1_ = (uint32_t)((uint32_t)(puVar6)); int32_t da2_ = (int32_t)((uint32_t)(uVar7)); int32_t da3_ = (int32_t)((uint32_t)(pcVar8)); uint32_t da4_ = (uint32_t)((uint32_t)(param_1)); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->r[7] = (uint32_t)(da4_);, d_000DC1BC(da0_, da1_, da2_, da3_, da4_));
                            break;
                        case 10:
                            BWR32(bp_param_1, 356, (param_1 + (uint32_t)(0x59) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))));
                            break;
                        case 0xb:
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                            BWR32(bp_param_1, 360, (param_1 + (uint32_t)(0x5a) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))));
                            break;
                        case 0xc:
                            BWR32(bp_param_1, 364, (param_1 + (uint32_t)(0x5b) * 4u), ((uint32_t)((((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))) != dVar12))));
                            break;
                        case 0xd:
                            BWR32(bp_param_1, 224, (param_1 + (uint32_t)(0x38) * 4u), ((uint32_t)((((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))) != dVar12))));
                            break;
                        case 0xe:
                            BWR32(bp_param_1, 368, (param_1 + (uint32_t)(0x5c) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))));
                            break;
                        case 0xf:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (uVar9 = (uint32_t)(RD32((uint32_t)((iVar5 + 8)))));
                            (uVar7 = (uint32_t)(RD32((uint32_t)((iVar5 + 0xc)))));
                            BWR32(bp_param_1, 116, (param_1 + (uint32_t)(0x1d) * 4u), RD32((uint32_t)((iVar5 + 4))));
                            BWR32(bp_param_1, 120, (param_1 + (uint32_t)(0x1e) * 4u), uVar9);
                            BWR32(bp_param_1, 124, (param_1 + (uint32_t)(0x1f) * 4u), uVar7);
                            RCALL(g_cpu->r[3] = (uint32_t)((param_1 + (uint32_t)(0x1d) * 4u)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                            break;
                        case 0x10:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar1 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            BWR32(bp_param_1, 256, (param_1 + (uint32_t)(0x40) * 4u), RD32((uint32_t)((iVar5 + 4))));
                            LAB_000173e8:
                            BWRF32(bp_param_1, 260, (param_1 + (uint32_t)(0x41) * 4u), fVar3);
                            BWRF32(bp_param_1, 264, (param_1 + (uint32_t)(0x42) * 4u), fVar1);
                            break;
                        case 0x11:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            WRF32((sp0_ + (uint32_t)-232), RDF32((uint32_t)((iVar5 + 4))));
                            WRF32((sp0_ + (uint32_t)-228), RDF32((uint32_t)((iVar5 + 8))));
                            WRF32((sp0_ + (uint32_t)-224), RDF32((uint32_t)((iVar5 + 0xc))));
                            RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-232)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                            WRF32((sp0_ + (uint32_t)-248), (RDF32((sp0_ + (uint32_t)-232)) - BITS2F(BRD32(bp_param_1, 116, (param_1 + (uint32_t)(0x1d) * 4u)))));
                            WRF32((sp0_ + (uint32_t)-244), (RDF32((sp0_ + (uint32_t)-228)) - BITS2F(BRD32(bp_param_1, 120, (param_1 + (uint32_t)(0x1e) * 4u)))));
                            WRF32((sp0_ + (uint32_t)-240), (RDF32((sp0_ + (uint32_t)-224)) - BITS2F(BRD32(bp_param_1, 124, (param_1 + (uint32_t)(0x1f) * 4u)))));
                            RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-248)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                            goto LAB_00017390;
                        case 0x12:
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-200))); uint32_t da1_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-196))); uint32_t da2_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-192))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 256, (param_1 + (uint32_t)(0x40) * 4u))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 260, (param_1 + (uint32_t)(0x41) * 4u))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 264, (param_1 + (uint32_t)(0x42) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->f[1] = (fpr_t)(da3_); g_cpu->f[2] = (fpr_t)(da4_); g_cpu->f[3] = (fpr_t)(da5_);, vec_normalize(da0_, da1_, da2_, da3_, da4_, da5_));
                            WRF32((sp0_ + (uint32_t)-216), RDF32((sp0_ + (uint32_t)-200)));
                            WRF32((sp0_ + (uint32_t)-212), RDF32((sp0_ + (uint32_t)-196)));
                            WRF32(((sp0_ + (uint32_t)-208) + (uint32_t)(0) * 4u), RDF32(((sp0_ + (uint32_t)-192) + (uint32_t)(0) * 4u)));
                            WRF32((sp0_ + (uint32_t)-240), RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))));
                            WRF32((sp0_ + (uint32_t)-248), (RDF32((sp0_ + (uint32_t)-200)) * RDF32((sp0_ + (uint32_t)-240))));
                            WRF32((sp0_ + (uint32_t)-244), (RDF32((sp0_ + (uint32_t)-196)) * RDF32((sp0_ + (uint32_t)-240))));
                            WRF32((sp0_ + (uint32_t)-240), (RDF32(((sp0_ + (uint32_t)-192) + (uint32_t)(0) * 4u)) * RDF32((sp0_ + (uint32_t)-240))));
                            BWRF32(bp_param_1, 256, (param_1 + (uint32_t)(0x40) * 4u), RDF32((sp0_ + (uint32_t)-248)));
                            BWRF32(bp_param_1, 260, (param_1 + (uint32_t)(0x41) * 4u), RDF32((sp0_ + (uint32_t)-244)));
                            BWRF32(bp_param_1, 264, (param_1 + (uint32_t)(0x42) * 4u), RDF32((sp0_ + (uint32_t)-240)));
                        case 0x13:
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-216))); uint32_t da1_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-212))); uint32_t da2_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-208))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 256, (param_1 + (uint32_t)(0x40) * 4u))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 260, (param_1 + (uint32_t)(0x41) * 4u))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 264, (param_1 + (uint32_t)(0x42) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->f[1] = (fpr_t)(da3_); g_cpu->f[2] = (fpr_t)(da4_); g_cpu->f[3] = (fpr_t)(da5_);, vec_normalize(da0_, da1_, da2_, da3_, da4_, da5_));
                            WRF32((sp0_ + (uint32_t)-232), RDF32((sp0_ + (uint32_t)-216)));
                            WRF32((sp0_ + (uint32_t)-228), RDF32((sp0_ + (uint32_t)-212)));
                            WRF32((sp0_ + (uint32_t)-224), RDF32(((sp0_ + (uint32_t)-208) + (uint32_t)(0) * 4u)));
                            WRF32((sp0_ + (uint32_t)-244), RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))));
                            WRF32((sp0_ + (uint32_t)-240), (RDF32(((sp0_ + (uint32_t)-208) + (uint32_t)(0) * 4u)) * RDF32((sp0_ + (uint32_t)-244))));
                            WRF32((sp0_ + (uint32_t)-248), (RDF32((sp0_ + (uint32_t)-216)) * RDF32((sp0_ + (uint32_t)-244))));
                            WRF32((sp0_ + (uint32_t)-244), (RDF32((sp0_ + (uint32_t)-212)) * RDF32((sp0_ + (uint32_t)-244))));
                            (dVar11 = (double_t_)(DCALLR(double_t_ da0_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-248)))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-244)))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-240)))))); g_cpu->f[1] = (fpr_t)(da0_); g_cpu->f[2] = (fpr_t)(da1_); g_cpu->f[3] = (fpr_t)(da2_);, vec_length(da0_, da1_, da2_))));
                            if ((dVar11 == dVar12))
                                {
                                    BWR32(bp_param_1, 252, (param_1 + (uint32_t)(0x3f) * 4u), 0);
                                }
                            else
                                {
                                    (dVar10 = (double_t_)(DCALLR(double_t_ da0_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 256, (param_1 + (uint32_t)(0x40) * 4u))))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 260, (param_1 + (uint32_t)(0x41) * 4u))))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 264, (param_1 + (uint32_t)(0x42) * 4u))))))); g_cpu->f[1] = (fpr_t)(da0_); g_cpu->f[2] = (fpr_t)(da1_); g_cpu->f[3] = (fpr_t)(da2_);, vec_length(da0_, da1_, da2_))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I((dVar10 / dVar11))))));
                                    BWR32(bp_param_1, 252, (param_1 + (uint32_t)(0x3f) * 4u), ((int32_t)F2I((dVar10 / dVar11))));
                                }
                            LAB_00017390:
                            BWRF32(bp_param_1, 256, (param_1 + (uint32_t)(0x40) * 4u), RDF32((sp0_ + (uint32_t)-248)));
                            BWRF32(bp_param_1, 260, (param_1 + (uint32_t)(0x41) * 4u), RDF32((sp0_ + (uint32_t)-244)));
                            BWRF32(bp_param_1, 264, (param_1 + (uint32_t)(0x42) * 4u), RDF32((sp0_ + (uint32_t)-240)));
                            break;
                        case 0x14:
                            if ((((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))) != dVar12))
                                {
                                    (fVar2 = (float)(((float)((((double_t_)(RDF32(0xF352Cu))) / ((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))))));
                                    (fVar3 = (float)((BITS2F(BRD32(bp_param_1, 260, (param_1 + (uint32_t)(0x41) * 4u))) * fVar2)));
                                    (fVar1 = (float)((BITS2F(BRD32(bp_param_1, 264, (param_1 + (uint32_t)(0x42) * 4u))) * fVar2)));
                                    BWRF32(bp_param_1, 256, (param_1 + (uint32_t)(0x40) * 4u), (BITS2F(BRD32(bp_param_1, 256, (param_1 + (uint32_t)(0x40) * 4u))) * fVar2));
                                    { DPOLL(); goto LAB_000173e8; }
                                }
                            break;
                        case 0x15:
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                            BWR32(bp_param_1, 252, (param_1 + (uint32_t)(0x3f) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))));
                            break;
                        case 0x16:
                            BWR32(bp_param_1, 268, (param_1 + (uint32_t)(0x43) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))));
                            break;
                        case 0x17:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (uVar9 = (uint32_t)(RD32((uint32_t)((iVar5 + 8)))));
                            (uVar7 = (uint32_t)(RD32((uint32_t)((iVar5 + 0xc)))));
                            BWR32(bp_param_1, 272, (param_1 + (uint32_t)(0x44) * 4u), RD32((uint32_t)((iVar5 + 4))));
                            BWR32(bp_param_1, 276, (param_1 + (uint32_t)(0x45) * 4u), uVar9);
                            BWR32(bp_param_1, 280, (param_1 + (uint32_t)(0x46) * 4u), uVar7);
                            break;
                        case 0x18:
                            (iVar5 = (int32_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(iVar5)));
                            if (((iVar5 == 1) || (iVar5 == 2)))
                                {
                                    BWR32(bp_param_1, 136, (param_1 + (uint32_t)(0x22) * 4u), 0);
                                    BWR32(bp_param_1, 132, (param_1 + (uint32_t)(0x21) * 4u), 0);
                                    BWR32(bp_param_1, 128, (param_1 + (uint32_t)(0x20) * 4u), 0);
                                    BWR32(bp_param_1, 248, (param_1 + (uint32_t)(0x3e) * 4u), iVar5);
                                }
                            else
                                if ((iVar5 == 3))
                                    {
                                        BWR32(bp_param_1, 248, (param_1 + (uint32_t)(0x3e) * 4u), 3);
                                        BWR32(bp_param_1, 328, (param_1 + (uint32_t)(0x52) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 4))))));
                                        WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))))))));
                                        BWR32(bp_param_1, 332, (param_1 + (uint32_t)(0x53) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))))));
                                    }
                                else
                                    {
                                        BWR32(bp_param_1, 248, (param_1 + (uint32_t)(0x3e) * 4u), 0);
                                    }
                            break;
                        case 0x19:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(fVar3)))));
                            BWR32(bp_param_1, 128, (param_1 + (uint32_t)(0x20) * 4u), ((int32_t)F2I(RDF32((uint32_t)((iVar5 + 4))))));
                            BWR32(bp_param_1, 132, (param_1 + (uint32_t)(0x21) * 4u), ((int32_t)F2I(fVar2)));
                            BWR32(bp_param_1, 136, (param_1 + (uint32_t)(0x22) * 4u), ((int32_t)F2I(fVar3)));
                            break;
                        case 0x1a:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(fVar3)))));
                            BWR32(bp_param_1, 300, (param_1 + (uint32_t)(0x4b) * 4u), ((int32_t)F2I(RDF32((uint32_t)((iVar5 + 4))))));
                            BWR32(bp_param_1, 304, (param_1 + (uint32_t)(0x4c) * 4u), ((int32_t)F2I(fVar2)));
                            BWR32(bp_param_1, 308, (param_1 + (uint32_t)(0x4d) * 4u), ((int32_t)F2I(fVar3)));
                            break;
                        case 0x1b:
                            BWR32(bp_param_1, 300, (param_1 + (uint32_t)(0x4b) * 4u), ((int32_t)(((int16_t)((((int16_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 4))))))) - ((int16_t)(BRD32(bp_param_1, 300, (param_1 + (uint32_t)(0x4b) * 4u))))))))));
                            BWR32(bp_param_1, 304, (param_1 + (uint32_t)(0x4c) * 4u), ((int32_t)(((int16_t)((((int16_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))))))) - ((int16_t)(BRD32(bp_param_1, 304, (param_1 + (uint32_t)(0x4c) * 4u))))))))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0xc))))))));
                            BWR32(bp_param_1, 308, (param_1 + (uint32_t)(0x4d) * 4u), ((int32_t)(((int16_t)((((int16_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0xc))))))) - ((int16_t)(BRD32(bp_param_1, 308, (param_1 + (uint32_t)(0x4d) * 4u))))))))));
                            break;
                        case 0x1c:
                            WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (BRD32(bp_param_1, 300, (param_1 + (uint32_t)(0x4b) * 4u)) ^ 0x80000000u)));
                            (dVar11 = (double_t_)((RDF64((sp0_ + (uint32_t)-184)) - dVar4)));
                            WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (BRD32(bp_param_1, 304, (param_1 + (uint32_t)(0x4c) * 4u)) ^ 0x80000000u)));
                            (dVar10 = (double_t_)((RDF64((sp0_ + (uint32_t)-184)) - dVar4)));
                            BWR32(bp_param_1, 300, (param_1 + (uint32_t)(0x4b) * 4u), ((int32_t)F2I((((float)(dVar11)) * RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))));
                            WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (BRD32(bp_param_1, 308, (param_1 + (uint32_t)(0x4d) * 4u)) ^ 0x80000000u)));
                            BWR32(bp_param_1, 304, (param_1 + (uint32_t)(0x4c) * 4u), ((int32_t)F2I((((float)(dVar10)) * RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))));
                            (iVar5 = (int32_t)(((int32_t)F2I((((float)((RDF64((sp0_ + (uint32_t)-184)) - dVar4))) * RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(iVar5)));
                            BWR32(bp_param_1, 308, (param_1 + (uint32_t)(0x4d) * 4u), iVar5);
                            break;
                        case 0x1d:
                            if ((((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))) == dVar12))
                                break;
                            (fVar2 = (float)(((float)((((double_t_)(RDF32(0xF352Cu))) / ((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))))));
                            goto LAB_00017740;
                        case 0x1e:
                            if ((((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))) != dVar12))
                                {
                                    WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (BRD32(bp_param_1, 300, (param_1 + (uint32_t)(0x4b) * 4u)) ^ 0x80000000u)));
                                    (dVar11 = (double_t_)((RDF64((sp0_ + (uint32_t)-184)) - dVar4)));
                                    WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (BRD32(bp_param_1, 304, (param_1 + (uint32_t)(0x4c) * 4u)) ^ 0x80000000u)));
                                    (dVar10 = (double_t_)((RDF64((sp0_ + (uint32_t)-184)) - dVar4)));
                                    BWR32(bp_param_1, 300, (param_1 + (uint32_t)(0x4b) * 4u), ((int32_t)F2I((((double_t_)(((float)(dVar11)))) / ((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))))));
                                    WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (BRD32(bp_param_1, 308, (param_1 + (uint32_t)(0x4d) * 4u)) ^ 0x80000000u)));
                                    BWR32(bp_param_1, 304, (param_1 + (uint32_t)(0x4c) * 4u), ((int32_t)F2I((((float)(dVar10)) / RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))));
                                    BWR32(bp_param_1, 308, (param_1 + (uint32_t)(0x4d) * 4u), ((int32_t)F2I((((float)((RDF64((sp0_ + (uint32_t)-184)) - dVar4))) / RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))));
                                }
                        case 0x1f:
                            (fVar2 = (float)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))));
                            LAB_00017740:
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(fVar2)))));
                            BWR32(bp_param_1, 296, (param_1 + (uint32_t)(0x4a) * 4u), ((int32_t)F2I(fVar2)));
                            break;
                        case 0x20:
                            BWR32(bp_param_1, 312, (param_1 + (uint32_t)(0x4e) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))));
                            break;
                        case 0x21:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(fVar3)))));
                            BWR32(bp_param_1, 316, (param_1 + (uint32_t)(0x4f) * 4u), ((int32_t)F2I(RDF32((uint32_t)((iVar5 + 4))))));
                            BWR32(bp_param_1, 320, (param_1 + (uint32_t)(0x50) * 4u), ((int32_t)F2I(fVar2)));
                            BWR32(bp_param_1, 324, (param_1 + (uint32_t)(0x51) * 4u), ((int32_t)F2I(fVar3)));
                            break;
                        case 0x22:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            RCALL(g_cpu->f[1] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4)))))); g_cpu->f[2] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8)))))); g_cpu->f[3] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc)))))); g_cpu->f[4] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10)))))); g_cpu->r[3] = (uint32_t)(param_1); g_cpu->lr = DRET_; call_indirect(g_cpu, RD32((uint32_t)((iVar5 + 0x18))));, g_cpu->r[3]);
                            break;
                        case 0x24:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 4)))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar1 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            (uVar9 = (uint32_t)(DCALLR(int32_t da0_ = (int32_t)((uint32_t)(param_1)); g_cpu->r[3] = (uint32_t)(da0_);, d_00018938(da0_))));
                            DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-232))); uint32_t da1_ = (uint32_t)((uint32_t)(uVar9)); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(fVar2)))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(fVar3)))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(fVar1)))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_); g_cpu->f[2] = (fpr_t)(da3_); g_cpu->f[3] = (fpr_t)(da4_);, d_00018A34(da0_, da1_, da2_, da3_, da4_));
                            WRF32((sp0_ + (uint32_t)-248), RDF32((sp0_ + (uint32_t)-232)));
                            WRF32((sp0_ + (uint32_t)-244), RDF32((sp0_ + (uint32_t)-228)));
                            WRF32((sp0_ + (uint32_t)-240), RDF32((sp0_ + (uint32_t)-224)));
                            DCALLVR(double_t_ da0_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-232)))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-228)))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-224)))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); g_cpu->f[1] = (fpr_t)(da0_); g_cpu->f[2] = (fpr_t)(da1_); g_cpu->f[3] = (fpr_t)(da2_); g_cpu->f[4] = (fpr_t)(da3_);, d_0005A568(da0_, da1_, da2_, da3_));
                            break;
                        case 0x25:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 4)))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar1 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            (uVar9 = (uint32_t)(DCALLR(int32_t da0_ = (int32_t)((uint32_t)(param_1)); g_cpu->r[3] = (uint32_t)(da0_);, d_00018938(da0_))));
                            DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-232))); uint32_t da1_ = (uint32_t)((uint32_t)(uVar9)); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(fVar2)))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(fVar3)))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(fVar1)))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_); g_cpu->f[2] = (fpr_t)(da3_); g_cpu->f[3] = (fpr_t)(da4_);, d_00018A34(da0_, da1_, da2_, da3_, da4_));
                            WRF32((sp0_ + (uint32_t)-248), RDF32((sp0_ + (uint32_t)-232)));
                            WRF32((sp0_ + (uint32_t)-244), RDF32((sp0_ + (uint32_t)-228)));
                            WRF32((sp0_ + (uint32_t)-240), RDF32((sp0_ + (uint32_t)-224)));
                            if ((BRD32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u)) == 0))
                                {
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-232)))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-228)))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-224)))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_);, d_000B2190(da0_, da1_, da2_, da3_));
                                }
                            else
                                {
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-232)))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-228)))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-224)))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 232, (param_1 + (uint32_t)(0x3a) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_);, d_000B2278(da0_, da1_, da2_, da3_, da4_));
                                }
                            break;
                        case 0x26:
                            if ((BRD32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u)) == 0))
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    WRF32((sp0_ + (uint32_t)-248), RDF32((uint32_t)((iVar5 + 4))));
                                    WRF32((sp0_ + (uint32_t)-244), RDF32((uint32_t)((iVar5 + 8))));
                                    WRF32((sp0_ + (uint32_t)-240), RDF32((uint32_t)((iVar5 + 0xc))));
                                    RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-248)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                                    WRF32((sp0_ + (uint32_t)-232), BITS2F(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u)))))));
                                    WRF32((sp0_ + (uint32_t)-228), BITS2F(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u)))))));
                                    WRF32((sp0_ + (uint32_t)-224), BITS2F(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u)))))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-248))); uint32_t da1_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-232))); uint32_t da2_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); uint32_t da3_ = (uint32_t)((uint32_t)(param_1)); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->f[1] = (fpr_t)(da4_);, d_000B1A8C(da0_, da1_, da2_, da3_, da4_));
                                }
                            else
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    WRF32((sp0_ + (uint32_t)-248), RDF32((uint32_t)((iVar5 + 4))));
                                    WRF32((sp0_ + (uint32_t)-244), RDF32((uint32_t)((iVar5 + 8))));
                                    WRF32((sp0_ + (uint32_t)-240), RDF32((uint32_t)((iVar5 + 0xc))));
                                    RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-248)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                                    WRF32((sp0_ + (uint32_t)-232), BITS2F(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u)))))));
                                    WRF32((sp0_ + (uint32_t)-228), BITS2F(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u)))))));
                                    WRF32((sp0_ + (uint32_t)-224), BITS2F(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u)))))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-248))); uint32_t da1_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-232))); uint32_t da2_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); uint32_t da3_ = (uint32_t)((uint32_t)(param_1)); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 232, (param_1 + (uint32_t)(0x3a) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->f[1] = (fpr_t)(da4_); g_cpu->f[2] = (fpr_t)(da5_);, d_000B1B88(da0_, da1_, da2_, da3_, da4_, da5_));
                                }
                            break;
                        case 0x27:
                            if ((BRD32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u)) == 0))
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_); g_cpu->f[5] = (fpr_t)(da5_);, d_00051740(da0_, da1_, da2_, da3_, da4_, da5_));
                                }
                            else
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); double_t_ da6_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 232, (param_1 + (uint32_t)(0x3a) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_); g_cpu->f[5] = (fpr_t)(da5_); g_cpu->f[6] = (fpr_t)(da6_);, d_00051808(da0_, da1_, da2_, da3_, da4_, da5_, da6_));
                                }
                            break;
                        case 0x28:
                            if ((BRD32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u)) == 0))
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u))))))); uint32_t da1_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u))))))); uint32_t da2_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))); uint32_t da3_ = (uint32_t)((uint32_t)(param_1)); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da6_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da7_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da8_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->f[1] = (fpr_t)(da4_); g_cpu->f[2] = (fpr_t)(da5_); g_cpu->f[3] = (fpr_t)(da6_); g_cpu->f[4] = (fpr_t)(da7_); g_cpu->f[5] = (fpr_t)(da8_);, d_000518E0(da0_, da1_, da2_, da3_, da4_, da5_, da6_, da7_, da8_));
                                }
                            else
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u))))))); uint32_t da1_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u))))))); uint32_t da2_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))); uint32_t da3_ = (uint32_t)((uint32_t)(param_1)); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da6_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da7_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da8_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); double_t_ da9_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 232, (param_1 + (uint32_t)(0x3a) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->f[1] = (fpr_t)(da4_); g_cpu->f[2] = (fpr_t)(da5_); g_cpu->f[3] = (fpr_t)(da6_); g_cpu->f[4] = (fpr_t)(da7_); g_cpu->f[5] = (fpr_t)(da8_); g_cpu->f[6] = (fpr_t)(da9_);, d_000519CC(da0_, da1_, da2_, da3_, da4_, da5_, da6_, da7_, da8_, da9_));
                                }
                            break;
                        case 0x29:
                            if ((BRD32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u)) == 0))
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_); g_cpu->f[5] = (fpr_t)(da5_);, d_00051AC8(da0_, da1_, da2_, da3_, da4_, da5_));
                                }
                            else
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); double_t_ da6_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 232, (param_1 + (uint32_t)(0x3a) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_); g_cpu->f[5] = (fpr_t)(da5_); g_cpu->f[6] = (fpr_t)(da6_);, d_00051B90(da0_, da1_, da2_, da3_, da4_, da5_, da6_));
                                }
                            break;
                        case 0x2a:
                            if ((BRD32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u)) == 0))
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u))))))); uint32_t da1_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u))))))); uint32_t da2_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))); uint32_t da3_ = (uint32_t)((uint32_t)(param_1)); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da6_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da7_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da8_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->f[1] = (fpr_t)(da4_); g_cpu->f[2] = (fpr_t)(da5_); g_cpu->f[3] = (fpr_t)(da6_); g_cpu->f[4] = (fpr_t)(da7_); g_cpu->f[5] = (fpr_t)(da8_);, d_00051C68(da0_, da1_, da2_, da3_, da4_, da5_, da6_, da7_, da8_));
                                }
                            else
                                {
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u))))))); uint32_t da1_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u))))))); uint32_t da2_ = (uint32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))); uint32_t da3_ = (uint32_t)((uint32_t)(param_1)); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da6_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da7_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da8_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); double_t_ da9_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 232, (param_1 + (uint32_t)(0x3a) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->r[6] = (uint32_t)(da3_); g_cpu->f[1] = (fpr_t)(da4_); g_cpu->f[2] = (fpr_t)(da5_); g_cpu->f[3] = (fpr_t)(da6_); g_cpu->f[4] = (fpr_t)(da7_); g_cpu->f[5] = (fpr_t)(da8_); g_cpu->f[6] = (fpr_t)(da9_);, d_00051D54(da0_, da1_, da2_, da3_, da4_, da5_, da6_, da7_, da8_, da9_));
                                }
                            break;
                        case 0x2b:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 4)))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar1 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            (uVar9 = (uint32_t)(DCALLR(int32_t da0_ = (int32_t)((uint32_t)(param_1)); g_cpu->r[3] = (uint32_t)(da0_);, d_00018938(da0_))));
                            DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-232))); uint32_t da1_ = (uint32_t)((uint32_t)(uVar9)); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(fVar2)))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(fVar3)))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(fVar1)))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_); g_cpu->f[2] = (fpr_t)(da3_); g_cpu->f[3] = (fpr_t)(da4_);, d_00018A34(da0_, da1_, da2_, da3_, da4_));
                            WRF32((sp0_ + (uint32_t)-248), RDF32((sp0_ + (uint32_t)-232)));
                            WRF32((sp0_ + (uint32_t)-244), RDF32((sp0_ + (uint32_t)-228)));
                            WRF32((sp0_ + (uint32_t)-240), RDF32((sp0_ + (uint32_t)-224)));
                            if ((BRD32(bp_param_1, 228, (param_1 + (uint32_t)(0x39) * 4u)) == 0))
                                {
                                    DCALLVR(double_t_ da0_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-232)))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-228)))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-224)))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); g_cpu->f[1] = (fpr_t)(da0_); g_cpu->f[2] = (fpr_t)(da1_); g_cpu->f[3] = (fpr_t)(da2_); g_cpu->f[4] = (fpr_t)(da3_);, d_00050B0C(da0_, da1_, da2_, da3_));
                                }
                            else
                                {
                                    DCALLVR(double_t_ da0_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-232)))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-228)))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-224)))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 232, (param_1 + (uint32_t)(0x3a) * 4u))))))); g_cpu->f[1] = (fpr_t)(da0_); g_cpu->f[2] = (fpr_t)(da1_); g_cpu->f[3] = (fpr_t)(da2_); g_cpu->f[4] = (fpr_t)(da3_); g_cpu->f[5] = (fpr_t)(da4_);, d_00050BB0(da0_, da1_, da2_, da3_, da4_));
                                }
                            break;
                        case 0x2c:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_);, d_0009C254(da0_, da1_, da2_, da3_, da4_));
                            break;
                        case 0x2d:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_);, d_0009C88C(da0_, da1_, da2_, da3_, da4_));
                            break;
                        case 0x2e:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((iVar5 + 0x10))))))));
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((iVar5 + 0x10))))))); uint32_t da1_ = (uint32_t)((uint32_t)(param_1)); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_); g_cpu->f[2] = (fpr_t)(da3_); g_cpu->f[3] = (fpr_t)(da4_);, d_00048D50(da0_, da1_, da2_, da3_, da4_));
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32(0xF3528u))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32(0xF3528u))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32(0xF3528u))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32(0xF3530u))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_);, d_0001B748(da0_, da1_, da2_, da3_, da4_));
                            break;
                        case 0x2f:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_);, d_00049724(da0_, da1_, da2_, da3_, da4_));
                            break;
                        case 0x30:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((iVar5 + 0x10))))))));
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((iVar5 + 0x10))))))); uint32_t da1_ = (uint32_t)((uint32_t)(param_1)); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_); g_cpu->f[2] = (fpr_t)(da3_); g_cpu->f[3] = (fpr_t)(da4_);, d_00049304(da0_, da1_, da2_, da3_, da4_));
                            break;
                        case 0x31:
                            DCALLV(d_000C3B80());
                            break;
                        case 0x32:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 4)))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar1 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            (uVar9 = (uint32_t)(DCALLR(int32_t da0_ = (int32_t)((uint32_t)(param_1)); g_cpu->r[3] = (uint32_t)(da0_);, d_00018938(da0_))));
                            DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-232))); uint32_t da1_ = (uint32_t)((uint32_t)(uVar9)); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(fVar2)))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(fVar3)))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(fVar1)))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_); g_cpu->f[2] = (fpr_t)(da3_); g_cpu->f[3] = (fpr_t)(da4_);, d_00018A34(da0_, da1_, da2_, da3_, da4_));
                            WRF32((sp0_ + (uint32_t)-240), RDF32((sp0_ + (uint32_t)-224)));
                            WRF32((sp0_ + (uint32_t)-248), RDF32((sp0_ + (uint32_t)-232)));
                            WRF32((sp0_ + (uint32_t)-244), RDF32((sp0_ + (uint32_t)-228)));
                            DCALLVR(double_t_ da0_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-232)))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-228)))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-224)))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u))))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u))))))); double_t_ da6_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); g_cpu->f[1] = (fpr_t)(da0_); g_cpu->f[2] = (fpr_t)(da1_); g_cpu->f[3] = (fpr_t)(da2_); g_cpu->f[4] = (fpr_t)(da3_); g_cpu->f[5] = (fpr_t)(da4_); g_cpu->f[6] = (fpr_t)(da5_); g_cpu->f[7] = (fpr_t)(da6_);, d_000505C4(da0_, da1_, da2_, da3_, da4_, da5_, da6_));
                            break;
                        case 0x33:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 4)))));
                            (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 8)))));
                            (fVar1 = (float)(RDF32((uint32_t)((iVar5 + 0xc)))));
                            (uVar9 = (uint32_t)(DCALLR(int32_t da0_ = (int32_t)((uint32_t)(param_1)); g_cpu->r[3] = (uint32_t)(da0_);, d_00018938(da0_))));
                            DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-232))); uint32_t da1_ = (uint32_t)((uint32_t)(uVar9)); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(fVar2)))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(fVar3)))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(fVar1)))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_); g_cpu->f[2] = (fpr_t)(da3_); g_cpu->f[3] = (fpr_t)(da4_);, d_00018A34(da0_, da1_, da2_, da3_, da4_));
                            WRF32((sp0_ + (uint32_t)-248), RDF32((sp0_ + (uint32_t)-232)));
                            WRF32((sp0_ + (uint32_t)-244), RDF32((sp0_ + (uint32_t)-228)));
                            WRF32((sp0_ + (uint32_t)-240), RDF32((sp0_ + (uint32_t)-224)));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))));
                            DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(((int32_t)F2I(BITS2F(BRD32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u))))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-232)))))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-228)))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-224)))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); double_t_ da5_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u))))))); double_t_ da6_ = (double_t_)((fpr_t)(((double_t_)(BITS2F(BRD32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->f[1] = (fpr_t)(da1_); g_cpu->f[2] = (fpr_t)(da2_); g_cpu->f[3] = (fpr_t)(da3_); g_cpu->f[4] = (fpr_t)(da4_); g_cpu->f[5] = (fpr_t)(da5_); g_cpu->f[6] = (fpr_t)(da6_);, d_0005069C(da0_, da1_, da2_, da3_, da4_, da5_, da6_));
                            break;
                        case 0x34:
                            if ((RD32S(GAME_MODE) == 6))
                                {
                                    WRF32((sp0_ + (uint32_t)-248), BITS2F(BRD32(bp_param_1, 116, (param_1 + (uint32_t)(0x1d) * 4u))));
                                    WRF32((sp0_ + (uint32_t)-244), BITS2F(BRD32(bp_param_1, 120, (param_1 + (uint32_t)(0x1e) * 4u))));
                                    WRF32((sp0_ + (uint32_t)-240), BITS2F(BRD32(bp_param_1, 124, (param_1 + (uint32_t)(0x1f) * 4u))));
                                    RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-248)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                                    (iVar5 = (int32_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(iVar5)));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-248))); uint32_t da1_ = (uint32_t)((uint32_t)(iVar5)); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 4))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_);, d_00018B98(da0_, da1_, da2_));
                                }
                            break;
                        case 0x35:
                            if ((RD32S(GAME_MODE) == 6))
                                {
                                    WRF32((sp0_ + (uint32_t)-248), BITS2F(BRD32(bp_param_1, 116, (param_1 + (uint32_t)(0x1d) * 4u))));
                                    WRF32((sp0_ + (uint32_t)-244), BITS2F(BRD32(bp_param_1, 120, (param_1 + (uint32_t)(0x1e) * 4u))));
                                    WRF32((sp0_ + (uint32_t)-240), BITS2F(BRD32(bp_param_1, 124, (param_1 + (uint32_t)(0x1f) * 4u))));
                                    RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-248)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((iVar5 + 8))))))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-248))); uint32_t da1_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((iVar5 + 0x10))))))); uint32_t da2_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4))))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->f[1] = (fpr_t)(da3_);, d_00018D58(da0_, da1_, da2_, da3_));
                                }
                            break;
                        case 0x36:
                            if ((RD32S(GAME_MODE) == 6))
                                {
                                    WRF32((sp0_ + (uint32_t)-248), BITS2F(BRD32(bp_param_1, 116, (param_1 + (uint32_t)(0x1d) * 4u))));
                                    WRF32((sp0_ + (uint32_t)-244), BITS2F(BRD32(bp_param_1, 120, (param_1 + (uint32_t)(0x1e) * 4u))));
                                    WRF32((sp0_ + (uint32_t)-240), BITS2F(BRD32(bp_param_1, 124, (param_1 + (uint32_t)(0x1f) * 4u))));
                                    RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-248)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                                    (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                                    (fVar2 = (float)(RDF32((uint32_t)((iVar5 + 0x10)))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(fVar2)))));
                                    (fVar3 = (float)(RDF32((uint32_t)((iVar5 + 4)))));
                                    (dVar11 = (double_t_)(DCALLR(double_t_ da0_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8))))))); double_t_ da1_ = (double_t_)((fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc))))))); g_cpu->f[1] = (fpr_t)(da0_); g_cpu->f[2] = (fpr_t)(da1_);, d_0008FED8(da0_, da1_))));
                                    WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(dVar11)))));
                                    DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-248))); uint32_t da1_ = (uint32_t)((uint32_t)(((int32_t)F2I(fVar2)))); uint32_t da2_ = (uint32_t)((uint32_t)(((int32_t)F2I(dVar11)))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(fVar3)))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_); g_cpu->f[1] = (fpr_t)(da3_);, d_00018D58(da0_, da1_, da2_, da3_));
                                }
                            break;
                        case 0x37:
                            (iVar5 = (int32_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(iVar5)));
                            DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)(param_1)); uint32_t da1_ = (uint32_t)((uint32_t)(RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x14))))); uint32_t da2_ = (uint32_t)((uint32_t)(iVar5)); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_);, d_0001D410(da0_, da1_, da2_));
                            break;
                        case 0x38:
                            BWR32(bp_param_1, 152, (param_1 + (uint32_t)(0x26) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 4))));
                            BWR32(bp_param_1, 156, (param_1 + (uint32_t)(0x27) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))));
                            BWR32(bp_param_1, 160, (param_1 + (uint32_t)(0x28) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0xc))));
                            BWR32(bp_param_1, 164, (param_1 + (uint32_t)(0x29) * 4u), RD32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))));
                            break;
                        case 0x39:
                            (iVar5 = (int32_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10)))))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(iVar5)));
                            BWR32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u), ((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + (iVar5 * 0x1c)) + (-0x1c)));
                            break;
                        case 0x3a:
                            switchD_00016ea8_caseD_3a:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            goto LAB_000180c4;
                        case 0x3b:
                            WR32((param_1 + (uint32_t)((BRD32(bp_param_1, 196, (param_1 + (uint32_t)(0x31) * 4u)) + 0x2c)) * 4u), BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)));
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            BWR32(bp_param_1, 196, (param_1 + (uint32_t)(0x31) * 4u), (BRD32(bp_param_1, 196, (param_1 + (uint32_t)(0x31) * 4u)) + 1));
                            LAB_000180c4:
                            BWR32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u), (RD32S((uint32_t)((iVar5 + 0x14))) + (-0x1c)));
                            break;
                        case 0x3c:
                            (uVar9 = (uint32_t)(RD32((param_1 + (uint32_t)((BRD32(bp_param_1, 196, (param_1 + (uint32_t)(0x31) * 4u)) + 0x2b)) * 4u))));
                            BWR32(bp_param_1, 196, (param_1 + (uint32_t)(0x31) * 4u), (BRD32(bp_param_1, 196, (param_1 + (uint32_t)(0x31) * 4u)) + (-1)));
                            BWR32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u), uVar9);
                            break;
                        case 0x3d:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (iVar5 = (int32_t)(RCALL(g_cpu->f[1] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4)))))); g_cpu->f[2] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8)))))); g_cpu->f[3] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc)))))); g_cpu->f[4] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10)))))); g_cpu->r[3] = (uint32_t)(param_1); g_cpu->lr = DRET_; call_indirect(g_cpu, RD32((uint32_t)((iVar5 + 0x18))));, g_cpu->r[3])));
                            if ((iVar5 != 0))
                                { DPOLL(); goto switchD_00016ea8_caseD_3a; }
                            break;
                        case 0x3e:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (iVar5 = (int32_t)(RCALL(g_cpu->f[1] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4)))))); g_cpu->f[2] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8)))))); g_cpu->f[3] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc)))))); g_cpu->f[4] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10)))))); g_cpu->r[3] = (uint32_t)(param_1); g_cpu->lr = DRET_; call_indirect(g_cpu, RD32((uint32_t)((iVar5 + 0x18))));, g_cpu->r[3])));
                            if ((iVar5 == 0))
                                { DPOLL(); goto switchD_00016ea8_caseD_3a; }
                            break;
                        case 0x3f:
                            BWR32(bp_param_1, 172, (param_1 + (uint32_t)(0x2b) * 4u), BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                            BWR32(bp_param_1, 168, (param_1 + (uint32_t)(0x2a) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))));
                            break;
                        case 0x40:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 168, (param_1 + (uint32_t)(0x2a) * 4u))));
                            BWR32(bp_param_1, 168, (param_1 + (uint32_t)(0x2a) * 4u), (iVar5 + (-1)));
                            if (((iVar5 + (-1)) < 1))
                                {
                                    BWR32(bp_param_1, 168, (param_1 + (uint32_t)(0x2a) * 4u), 0xffffffffu);
                                }
                            else
                                {
                                    BWR32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u), BRD32(bp_param_1, 172, (param_1 + (uint32_t)(0x2b) * 4u)));
                                }
                            break;
                        case 0x41:
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                            BWR32(bp_param_1, 148, (param_1 + (uint32_t)(0x25) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))));
                            break;
                        case 0x42:
                            if (((0 < ((int32_t)(BRD32(bp_param_1, 252, (param_1 + (uint32_t)(0x3f) * 4u))))) || (0 < ((int32_t)(BRD32(bp_param_1, 296, (param_1 + (uint32_t)(0x4a) * 4u)))))))
                                {
                                    LAB_0001818c:
                                    BWR32(bp_param_1, 144, (param_1 + (uint32_t)(0x24) * 4u), 1);
                                }
                            break;
                        case 0x43:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (iVar5 = (int32_t)(RCALL(g_cpu->f[1] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4)))))); g_cpu->f[2] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8)))))); g_cpu->f[3] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc)))))); g_cpu->f[4] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10)))))); g_cpu->r[3] = (uint32_t)(param_1); g_cpu->lr = DRET_; call_indirect(g_cpu, RD32((uint32_t)((iVar5 + 0x18))));, g_cpu->r[3])));
                            if ((iVar5 != 0))
                                { DPOLL(); goto LAB_0001818c; }
                            break;
                        case 0x44:
                            (iVar5 = (int32_t)(BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u))));
                            (iVar5 = (int32_t)(RCALL(g_cpu->f[1] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 4)))))); g_cpu->f[2] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 8)))))); g_cpu->f[3] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0xc)))))); g_cpu->f[4] = (fpr_t)(((double_t_)(RDF32((uint32_t)((iVar5 + 0x10)))))); g_cpu->r[3] = (uint32_t)(param_1); g_cpu->lr = DRET_; call_indirect(g_cpu, RD32((uint32_t)((iVar5 + 0x18))));, g_cpu->r[3])));
                            if ((iVar5 == 0))
                                { DPOLL(); goto LAB_0001818c; }
                            break;
                        case 0x45:
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                            BWR32(bp_param_1, 372, (param_1 + (uint32_t)(0x5d) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))));
                            break;
                        case 0x47:
                            BWR32(bp_param_1, 144, (param_1 + (uint32_t)(0x24) * 4u), 2);
                            break;
                        case 0x48:
                            BWR32(bp_param_1, 144, (param_1 + (uint32_t)(0x24) * 4u), 1);
                            BWR32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u), (BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x1c));
                            break;
                        case 0x49:
                            BWR32(bp_param_1, 376, (param_1 + (uint32_t)(0x5e) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 4))))));
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))))))));
                            BWR32(bp_param_1, 380, (param_1 + (uint32_t)(0x5f) * 4u), ((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))))));
                            break;
                        case 0x4a:
                            WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 4))))) ^ 0x80000000u)));
                            BWRF32(bp_param_1, 384, (param_1 + (uint32_t)(0x60) * 4u), ((float)((RDF64((sp0_ + (uint32_t)-184)) - dVar4))));
                            WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 8))))) ^ 0x80000000u)));
                            BWRF32(bp_param_1, 388, (param_1 + (uint32_t)(0x61) * 4u), ((float)((RDF64((sp0_ + (uint32_t)-184)) - dVar4))));
                            WR64((sp0_ + (uint32_t)-184), CONCAT44(0x43300000, (((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0xc))))) ^ 0x80000000u)));
                            BWRF32(bp_param_1, 392, (param_1 + (uint32_t)(0x62) * 4u), ((float)((RDF64((sp0_ + (uint32_t)-184)) - dVar4))));
                            break;
                        case 0x4b:
                            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))));
                            DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x10))))))); g_cpu->r[3] = (uint32_t)(da0_);, d_000A2AB0(da0_));
                    }
                LAB_000182ec:
                if ((BRD32(bp_param_1, 144, (param_1 + (uint32_t)(0x24) * 4u)) == 1))
                    {
                        BWR32(bp_param_1, 144, (param_1 + (uint32_t)(0x24) * 4u), 0);
                        return;
                    }
                if ((BRD32(bp_param_1, 144, (param_1 + (uint32_t)(0x24) * 4u)) == 2))
                    {
                        return;
                    }
                BWR32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u), (BRD32(bp_param_1, 336, (param_1 + (uint32_t)(0x54) * 4u)) + 0x1c));
            }
        } while (1);
    }

void DECOMP_BRIDGE(f_00016DEC)(cpu_t *c)
{
    TRACE_ENTER(c, 0x16DECu);
    d_00016DEC((uint32_t)c->r[3]);
}
