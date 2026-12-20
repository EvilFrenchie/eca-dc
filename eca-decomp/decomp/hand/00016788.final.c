#include "decomp_rt.h"
/* 0x16788 model_draw_animated: an animated model: object handler that writes Real3D nodes itself.
   The generated C, plus (ECA_MEMO_16788) a memo of the mode-0 matrix: most of these objects (245 of
   251 in play at frame 6000) are mode 0, whose matrix (translation, rotations about Y, X, Z, scale)
   depends only on fields of the object; when those are unchanged since its last step the matrix
   is the one computed then, so the five matrix-library calls are skipped. Off by default
   (-DECA_MEMO_16788): exact (frame tests, and a Dreamcast shadow check, ECA_MEMO_CHECK: 289,156 hits
   compared, none different), ~1.5% of the game step, but its builds reach the care-timer crash at
   Real3D 14,314, as some other builds' timing does. */
#ifdef ECA_MEMO_16788
#define MEMO16788_N 512
struct memo16788_ { uint32_t obj; uint32_t key[9]; fpr_t m[12]; };
static struct memo16788_ memo16788[MEMO16788_N];
uint32_t memo16788_hits, memo16788_misses;
#endif
void model_draw_animated(int32_t param_1)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x16788, DRET_ = 0x1678A };
    GBASE(param_1, 20, 376);
    GFRAME(64);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(64u, 1, 0x1F01003Cu, 0x00000000u);
        int16_t sVar1;
        uint16_t uVar2;
        int32_t iVar3;
        uint32_t uVar4;
        (iVar3 = (int32_t)(BRD32S(bp_param_1, 220, (uint32_t)((param_1 + 0xdc)))));
        if ((iVar3 == 2))
            {
                (sVar1 = (int16_t)(RD16S((uint32_t)(((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 2) + RD32S((uint32_t)((BRD32S(bp_param_1, 340, (uint32_t)((param_1 + 0x154))) + 4))))))));
                (iVar3 = (int32_t)((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) + 1)));
                BWR32(bp_param_1, 212, (uint32_t)((param_1 + 0xd4)), iVar3);
                BWR32(bp_param_1, 20, (uint32_t)((param_1 + 0x14)), ((int32_t)(sVar1)));
                if ((RD32S(BRD32(bp_param_1, 340, (uint32_t)((param_1 + 0x154)))) <= iVar3))
                    {
                        LAB_000168a4:
                        BWR32(bp_param_1, 212, (uint32_t)((param_1 + 0xd4)), 0);
                    }
            }
        else
            if ((iVar3 < 3))
                {
                    if ((iVar3 == 1))
                        {
                            (sVar1 = (int16_t)(RD16S((uint32_t)(((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 2) + RD32S((uint32_t)((BRD32S(bp_param_1, 340, (uint32_t)((param_1 + 0x154))) + 4))))))));
                            (iVar3 = (int32_t)((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) + 1)));
                            BWR32(bp_param_1, 212, (uint32_t)((param_1 + 0xd4)), iVar3);
                            BWR32(bp_param_1, 20, (uint32_t)((param_1 + 0x14)), ((int32_t)(sVar1)));
                            if ((RD32S(BRD32(bp_param_1, 340, (uint32_t)((param_1 + 0x154)))) <= iVar3))
                                {
                                    BWR32(bp_param_1, 220, (uint32_t)((param_1 + 0xdc)), 0);
                                }
                        }
                }
            else
                if ((iVar3 == 3))
                    {
                        (uVar4 = (uint32_t)(RD32((uint32_t)(((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 8) + BRD32S(bp_param_1, 344, (uint32_t)((param_1 + 0x158))))))));
                        (iVar3 = (int32_t)((BRD32S(bp_param_1, 216, (uint32_t)((param_1 + 0xd8))) + 1)));
                        BWR32(bp_param_1, 216, (uint32_t)((param_1 + 0xd8)), iVar3);
                        BWR32(bp_param_1, 20, (uint32_t)((param_1 + 0x14)), uVar4);
                        if ((RD32S((uint32_t)((((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 8) + BRD32S(bp_param_1, 344, (uint32_t)((param_1 + 0x158)))) + 4))) < iVar3))
                            {
                                BWR32(bp_param_1, 212, (uint32_t)((param_1 + 0xd4)), (BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) + 1));
                                BWR32(bp_param_1, 216, (uint32_t)((param_1 + 0xd8)), 0);
                                if ((RD32S((uint32_t)(((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 8) + BRD32S(bp_param_1, 344, (uint32_t)((param_1 + 0x158)))))) == 0))
                                    { DPOLL(); goto LAB_000168a4; }
                            }
                    }
#ifdef ECA_MEMO_16788
        /* mode 0 (no camera term): the matrix is a function of position, angles and scale only;
           unchanged since this object's last step, it is the matrix computed then (restored as
           the FPRs held it), stored and drawn as before */
        struct memo16788_ *mo_ = 0;
        uint32_t mk_[9];
        if (bp_param_1) {
            int32_t md_ = BRD32S(bp_param_1, 248, (uint32_t)((param_1 + 0xf8)));
            if (md_ != 1 && md_ != 2 && md_ != 3) {
                static const uint16_t off_[9] = { 0x74, 0x78, 0x7C, 0x80, 0x84, 0x88, 0xEC, 0xF0, 0xF4 };
                for (int k = 0; k < 9; k++) mk_[k] = RW(bp_param_1 + off_[k])->w;
                mo_ = &memo16788[((uint32_t)param_1 >> 4) & (MEMO16788_N - 1)];
#ifdef ECA_MEMO_CHECK   /* shadow check: compute anyway, compare with the memo (below) */
                if (0) {
#else
                if (mo_->obj == (uint32_t)param_1 && !__builtin_memcmp(mo_->key, mk_, sizeof mk_)) {
#endif
                    for (int k = 0; k < 12; k++) g_cpu->f[20 + k] = mo_->m[k];
                    /* and the registers the skipped calls leave: f1-f3 the scale (the last call's
                       arguments), r7 this function's return point (the rotations copy LR there) */
                    g_cpu->f[1] = (fpr_t)((double_t_)(BRDF32(bp_param_1, 236, (uint32_t)((param_1 + 0xec)))));
                    g_cpu->f[2] = (fpr_t)((double_t_)(BRDF32(bp_param_1, 240, (uint32_t)((param_1 + 0xf0)))));
                    g_cpu->f[3] = (fpr_t)((double_t_)(BRDF32(bp_param_1, 244, (uint32_t)((param_1 + 0xf4)))));
                    g_cpu->r[7] = DRET_;
                    memo16788_hits++;
                    mo_ = 0;
                    goto memo_hit_;
                }
            }
        }
#endif
        RCALL(g_cpu->f[1] = (fpr_t)(((double_t_)(BRDF32(bp_param_1, 116, (uint32_t)((param_1 + 0x74)))))); g_cpu->f[2] = (fpr_t)(((double_t_)(BRDF32(bp_param_1, 120, (uint32_t)((param_1 + 0x78)))))); g_cpu->f[3] = (fpr_t)(((double_t_)(BRDF32(bp_param_1, 124, (uint32_t)((param_1 + 0x7c)))))); g_cpu->lr = DRET_; mtx_set_translation_ppc(g_cpu);, g_cpu->r[3]);
        (iVar3 = (int32_t)(BRD32S(bp_param_1, 248, (uint32_t)((param_1 + 0xf8)))));
        if ((iVar3 == 1))
            {
                RCALL(g_cpu->r[3] = (uint32_t)(0x39B898u); g_cpu->lr = DRET_; mtx_load_rot_ppc(g_cpu);, g_cpu->r[3]);
            }
        else
            if ((iVar3 == 2))
                {
                    RCALL( g_cpu->lr = DRET_; mtx_push_ppc(g_cpu);, g_cpu->r[3]);
                    RCALL(g_cpu->r[3] = (uint32_t)(0x39B898u); g_cpu->lr = DRET_; mtx_load_rot_ppc(g_cpu);, g_cpu->r[3]);
                    DCALLVR(int32_t da0_ = (int32_t)((uint32_t)((sp0_ + (uint32_t)-56))); int32_t da1_ = (int32_t)((uint32_t)((sp0_ + (uint32_t)-52))); uint32_t da2_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-48))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->r[5] = (uint32_t)(da2_);, d_00024B28(da0_, da1_, da2_));
                    RCALL( g_cpu->lr = DRET_; mtx_pop_ppc(g_cpu);, g_cpu->r[3]);
                    RCALL(g_cpu->r[3] = (uint32_t)((((uint32_t)RD32((sp0_ + (uint32_t)-52))) & 0xffff)); g_cpu->lr = DRET_; mtx_rotate_y_ppc(g_cpu);, g_cpu->r[3]);
                }
            else
                if ((iVar3 == 3))
                    {
                        WRF32((sp0_ + (uint32_t)-40), (BRDF32(bp_param_1, 116, (uint32_t)((param_1 + 0x74))) - BRDF32(bp_param_1, 200, (uint32_t)((param_1 + 200)))));
                        WRF32((sp0_ + (uint32_t)-36), (BRDF32(bp_param_1, 120, (uint32_t)((param_1 + 0x78))) - BRDF32(bp_param_1, 204, (uint32_t)((param_1 + 0xcc)))));
                        WRF32((sp0_ + (uint32_t)-32), (BRDF32(bp_param_1, 124, (uint32_t)((param_1 + 0x7c))) - BRDF32(bp_param_1, 208, (uint32_t)((param_1 + 0xd0)))));
                        RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-40)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                        WRF32((sp0_ + (uint32_t)-56), RDF32((sp0_ + (uint32_t)-40)));
                        WRF32(((sp0_ + (uint32_t)-48) + (uint32_t)(0) * 4u), RDF32((sp0_ + (uint32_t)-32)));
                        WRF32((sp0_ + (uint32_t)-52), RDF32((sp0_ + (uint32_t)-36)));
                        DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-24))); uint32_t da1_ = (uint32_t)((uint32_t)((sp0_ + (uint32_t)-20))); double_t_ da2_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-40)))))); double_t_ da3_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-36)))))); double_t_ da4_ = (double_t_)((fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-32)))))); g_cpu->r[3] = (uint32_t)(da0_); g_cpu->r[4] = (uint32_t)(da1_); g_cpu->f[1] = (fpr_t)(da2_); g_cpu->f[2] = (fpr_t)(da3_); g_cpu->f[3] = (fpr_t)(da4_);, vec_to_angles(da0_, da1_, da2_, da3_, da4_));
                        BWR32(bp_param_1, 132, (uint32_t)((param_1 + 0x84)), (BRD32S(bp_param_1, 132, (uint32_t)((param_1 + 0x84))) + IDIV(((int32_t)(((int16_t)(((RD16S((sp0_ + (uint32_t)-18)) + ((int16_t)(BRD32(bp_param_1, 328, (uint32_t)((param_1 + 0x148)))))) - ((int16_t)(BRD32S(bp_param_1, 132, (uint32_t)((param_1 + 0x84)))))))))), BRD32S(bp_param_1, 332, (uint32_t)((param_1 + 0x14c))))));
                        (uVar2 = (uint16_t)(BRD16(bp_param_1, 134, (uint32_t)((param_1 + 0x86)))));
                        BWR32(bp_param_1, 128, (uint32_t)((param_1 + 0x80)), (BRD32S(bp_param_1, 128, (uint32_t)((param_1 + 0x80))) + IDIV(((int32_t)(((int16_t)((RD16S((sp0_ + (uint32_t)-22)) - ((int16_t)(BRD32S(bp_param_1, 128, (uint32_t)((param_1 + 0x80)))))))))), BRD32S(bp_param_1, 332, (uint32_t)((param_1 + 0x14c))))));
                        goto LAB_000169d0;
                    }
        (uVar2 = (uint16_t)(BRD16(bp_param_1, 134, (uint32_t)((param_1 + 0x86)))));
        LAB_000169d0:
        RCALL(g_cpu->r[3] = (uint32_t)(((uint32_t)(uVar2))); g_cpu->lr = DRET_; mtx_rotate_y_ppc(g_cpu);, g_cpu->r[3]);
        RCALL(g_cpu->r[3] = (uint32_t)(((uint32_t)(BRD16(bp_param_1, 130, (uint32_t)((param_1 + 0x82)))))); g_cpu->lr = DRET_; mtx_rotate_x_ppc(g_cpu);, g_cpu->r[3]);
        RCALL(g_cpu->r[3] = (uint32_t)(((uint32_t)(BRD16(bp_param_1, 138, (uint32_t)((param_1 + 0x8a)))))); g_cpu->lr = DRET_; mtx_rotate_z_ppc(g_cpu);, g_cpu->r[3]);
        RCALL(g_cpu->f[1] = (fpr_t)(((double_t_)(BRDF32(bp_param_1, 236, (uint32_t)((param_1 + 0xec)))))); g_cpu->f[2] = (fpr_t)(((double_t_)(BRDF32(bp_param_1, 240, (uint32_t)((param_1 + 0xf0)))))); g_cpu->f[3] = (fpr_t)(((double_t_)(BRDF32(bp_param_1, 244, (uint32_t)((param_1 + 0xf4)))))); g_cpu->lr = DRET_; mtx_scale_ppc(g_cpu);, g_cpu->r[3]);
#ifdef ECA_MEMO_16788
#ifdef ECA_MEMO_CHECK
        if (mo_ && mo_->obj == (uint32_t)param_1 && !__builtin_memcmp(mo_->key, mk_, sizeof mk_)) {
            static unsigned bad_;
            for (int k = 0; k < 12; k++)
                if (mo_->m[k] != g_cpu->f[20 + k] && bad_++ < 20) {
                    extern void rt_diag(const char *fmt, ...);
                    union { float f; uint32_t u; } a_ = { (float)mo_->m[k] }, b_ = { (float)g_cpu->f[20 + k] };
                    rt_diag("memo 16788: object %08X element %d memo %08X computed %08X\n", param_1, k, a_.u, b_.u);
                }
            memo16788_hits++;
        }
#endif
        if (mo_) {
            mo_->obj = (uint32_t)param_1;
            __builtin_memcpy(mo_->key, mk_, sizeof mk_);
            for (int k = 0; k < 12; k++) mo_->m[k] = g_cpu->f[20 + k];
            memo16788_misses++;
        }
        memo_hit_:
#endif
        DCALLVR(uint32_t da0_ = (uint32_t)((uint32_t)((param_1 + 0x1c))); g_cpu->r[3] = (uint32_t)(da0_);, mtx_store(da0_));
        if (((BRD32S(bp_param_1, 20, (uint32_t)((param_1 + 0x14))) != 0x4be) && (((0x3c < ((int32_t)(BRD32(bp_param_1, 372, (uint32_t)((param_1 + 0x174)))))) || ((BRD32(bp_param_1, 372, (uint32_t)((param_1 + 0x174))) & 1) != 0)) && (BRD32S(bp_param_1, 224, (uint32_t)((param_1 + 0xe0))) != 0))))
            {
                DCALLVR(int32_t da0_ = (int32_t)((uint32_t)(BRD32S(bp_param_1, 20, (uint32_t)((param_1 + 0x14))))); g_cpu->r[3] = (uint32_t)(da0_);, r3d_draw_object(da0_));
            }
        return;
    }

void DECOMP_BRIDGE(f_00016788)(cpu_t *c)
{
    TRACE_ENTER(c, 0x16788u);
    model_draw_animated((int32_t)c->r[3]);
}
