/* 0xBEE88 (world point -> screen x, y and depth for viewport param_1): its generated C with a cache
   of the per-viewport setup. The setup (four tangents of the view angles from the ROM table, three
   divisions, a projection matrix S built on the stack, then S loaded and multiplied by the
   viewport's matrix M0) depends only on the viewport's fields read here, three constants and M0;
   a call with the same words restores S's stack words, the stack word the conversions left and
   the current matrix the multiply made (f20-f31), instead of recomputing them. The point's two
   transforms run as before. -DECA_BEE88_NOMEMO: always recompute.
   Fast tier (ECA_FAST_PROJ, the Dreamcast's default): a cache hit computes only the outputs (screen
   x, y and depth) from the cached matrices with FIPR dot products and an FSRRA reciprocal
   (sh4zam), and leaves the guest's registers, stack words and matrix stack image as they were:
   not bit-exact (the last bits of x and y), checked by long runs, not by the frame tests. */
#include "decomp_rt.h"
#if defined(ECA_FAST_PROJ) && defined(__sh__)
#include <sh4zam/shz_scalar.h>
#endif
#ifndef ECA_BEE88_NOMEMO
#define BEE88_MEMO_N 8
typedef struct { uint32_t key[24], s[12]; uint64_t w64; fpr_t m1[12]; int valid; float fsx, fkinv; } bee88_memo_t;
static bee88_memo_t bee88_memo[BEE88_MEMO_N];
uint32_t bee88_hits, bee88_misses, bee88_checked, bee88_diff;
#endif

void d_000BEE88(int32_t param_1, uint32_t param_2, uint32_t param_3, uint32_t param_4, double_t_ param_5, double_t_ param_6, double_t_ param_7)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0xBEE88, DRET_ = 0xBEE8A };
    GFRAME(272);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(272u, 1, 0x19070064u, 0x0E060080u);
        int32_t iVar1;
        double_t_ dVar2;
        double_t_ dVar3;
        double_t_ dVar4;
        double_t_ dVar5;
        double_t_ dVar6;
        (iVar1 = (int32_t)((param_1 * 0x824)));

#ifndef ECA_BEE88_NOMEMO
        uint32_t key_[24];
        key_[0] = (uint32_t)param_1;
        {   /* the viewport's words: one host pointer when [0x39B044, 0x39B21C) + iVar1 is in allocated RAM */
            const uint8_t *vp_ = gbase_ptr(0x39B044u + (uint32_t)iVar1, 0, 0x1D8);
#define B88W_(o) (vp_ ? RW(vp_ + ((o) - 0x39B044u))->w : RD32((o) + (uint32_t)iVar1))
            key_[1] = B88W_(0x39B1FCu); key_[2] = B88W_(0x39B218u); key_[3] = B88W_(0x39B1C4u); key_[4] = B88W_(0x39B1E0u);
            key_[5] = B88W_(0x39B18Cu); key_[6] = B88W_(0x39B0E4u); key_[7] = B88W_(0x39B0ACu);
            for (uint32_t k_ = 0; k_ < 12; k_++) key_[12 + k_] = B88W_(0x39B044u + 4u * k_);
#undef B88W_
        }
        key_[8] = RD32(0x143FF0u); key_[9] = RD32(0x143FF4u); key_[10] = RD32(0x143FF8u); key_[11] = RD32(0x143FFCu);
        bee88_memo_t *mo_ = &bee88_memo[(uint32_t)param_1 & (BEE88_MEMO_N - 1)];
        int same_ = mo_->valid;
        for (int k_ = 0; k_ < 24 && same_; k_++) same_ = mo_->key[k_] == key_[k_];
#ifdef ECA_FAST_PROJ_CHECK   /* the fast tier's outputs next to the exact ones (host): largest differences */
        float fx_ = 0, fy_ = 0, fz_ = 0;
        const int fchk_ = same_;
#endif
#if defined(ECA_FAST_PROJ) && !defined(ECA_BEE88_CHECK)
        if (same_) {   /* fast tier: the outputs only */
            const float px_ = (float)param_5, py_ = (float)param_6, pz_ = (float)param_7;
#define M1_(k) ((float)mo_->m1[k])
#if defined(__sh__)
            const float p1z_ = shz_dot8f(px_, py_, pz_, 1.0f, BITS2F(key_[12 + 2]), BITS2F(key_[12 + 5]), BITS2F(key_[12 + 8]), BITS2F(key_[12 + 11]));
            const float p2x_ = shz_dot8f(px_, py_, pz_, 1.0f, M1_(0), M1_(3), M1_(6), M1_(9));
            const float p2y_ = shz_dot8f(px_, py_, pz_, 1.0f, M1_(1), M1_(4), M1_(7), M1_(10));
            const float inv_ = shz_invf(-p1z_);
#else
            const float p1z_ = px_ * BITS2F(key_[12 + 2]) + py_ * BITS2F(key_[12 + 5]) + pz_ * BITS2F(key_[12 + 8]) + BITS2F(key_[12 + 11]);
            const float p2x_ = px_ * M1_(0) + py_ * M1_(3) + pz_ * M1_(6) + M1_(9);
            const float p2y_ = px_ * M1_(1) + py_ * M1_(4) + pz_ * M1_(7) + M1_(10);
            const float inv_ = 1.0f / -p1z_;
#endif
            const float b_ = BITS2F(key_[7]);   /* 0x39B0AC */
            const float d_ = RDF32(0x39B100u + (uint32_t)iVar1), dy_ = (float)(RDF32(0x39B0C8u + (uint32_t)iVar1) - d_);
#ifdef ECA_FAST_PROJ_CHECK
            fx_ = b_ + (p2x_ * inv_ + 1.0f) * mo_->fsx; fy_ = d_ + (p2y_ * inv_ + 1.0f) * dy_ * mo_->fkinv; fz_ = p1z_;
        }
        if (same_) {
#else
            WRF32(param_2, b_ + (p2x_ * inv_ + 1.0f) * mo_->fsx);
            WRF32(param_3, d_ + (p2y_ * inv_ + 1.0f) * dy_ * mo_->fkinv);
            WRF32(param_4, p1z_);
            bee88_hits++;
            return;
#endif
#undef M1_
        }
#endif
#ifdef ECA_BEE88_CHECK   /* recompute every time; where the cache would have hit, compare */
        const int hit_ = same_;
        if (0) {
#else
        if (same_) {
#endif
            for (int k_ = 0; k_ < 12; k_++) WR32(sp0_ - 264u + 4u * (uint32_t)k_, mo_->s[k_]);
            WR64(sp0_ - 184u, mo_->w64);
            bee88_hits++;
            RCALL( g_cpu->lr = DRET_; mtx_push_ppc(g_cpu);, g_cpu->r[3]);
            RCALL(g_cpu->r[3] = (uint32_t)((0x39B044u + (uint32_t)(iVar1) * 1u)); g_cpu->lr = DRET_; mtx_load_ppc(g_cpu);, g_cpu->r[3]);
            /* the first point transform through the native directly (the second call through 0xCA688
               leaves the stack words and registers) */
            g_cpu->f[1] = (fpr_t)(param_5); g_cpu->f[2] = (fpr_t)(param_6); g_cpu->f[3] = (fpr_t)(param_7);
            hle_mpoint(g_cpu);
            WRF32(sp0_ - 216u, (float)g_cpu->f[1]); WRF32(sp0_ - 212u, (float)g_cpu->f[2]); WRF32(sp0_ - 208u, (float)g_cpu->f[3]);
            for (int k_ = 0; k_ < 12; k_++) g_cpu->f[20 + k_] = mo_->m1[k_];   /* = mtx_load(S); mtx_mul(M0) */
        } else
#endif
        {
            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((0x39B1FCu + (uint32_t)(iVar1) * 1u))))))));
            (dVar3 = (double_t_)(DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((0x39B1FCu + (uint32_t)(iVar1) * 1u))))))); g_cpu->r[3] = (uint32_t)(da0_);, d_000CBEE0(da0_))));
            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((0x39B218u + (uint32_t)(iVar1) * 1u))))))));
            (dVar4 = (double_t_)(DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((0x39B218u + (uint32_t)(iVar1) * 1u))))))); g_cpu->r[3] = (uint32_t)(da0_);, d_000CBEE0(da0_))));
            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((0x39B1C4u + (uint32_t)(iVar1) * 1u))))))));
            (dVar5 = (double_t_)(DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((0x39B1C4u + (uint32_t)(iVar1) * 1u))))))); g_cpu->r[3] = (uint32_t)(da0_);, d_000CBEE0(da0_))));
            WR64((sp0_ + (uint32_t)-184), ((int64_t)(((int32_t)F2I(RDF32((uint32_t)((0x39B1E0u + (uint32_t)(iVar1) * 1u))))))));
            (dVar6 = (double_t_)(DCALLR(uint32_t da0_ = (uint32_t)((uint32_t)(((int32_t)F2I(RDF32((uint32_t)((0x39B1E0u + (uint32_t)(iVar1) * 1u))))))); g_cpu->r[3] = (uint32_t)(da0_);, d_000CBEE0(da0_))));
            (dVar2 = (double_t_)(((double_t_)(((float)(((-dVar5) - (-dVar6))))))));
            WRF32((sp0_ + (uint32_t)-240), ((float)((((double_t_)(((float)((dVar4 + dVar3))))) / ((double_t_)(((float)((dVar4 - dVar3)))))))));
            WRF32((sp0_ + (uint32_t)-236), ((float)((((double_t_)(((float)(((-dVar5) + (-dVar6)))))) / dVar2))));
            WR32((sp0_ + (uint32_t)-260), RD32(0x143FF0u));
            WR32((sp0_ + (uint32_t)-256), RD32(0x143FF0u));
            WR32((sp0_ + (uint32_t)-252), RD32(0x143FF0u));
            WR32((sp0_ + (uint32_t)-244), RD32(0x143FF0u));
            WR32((sp0_ + (uint32_t)-232), RD32(0x143FF4u));
            WR32((sp0_ + (uint32_t)-228), RD32(0x143FF0u));
            WR32((sp0_ + (uint32_t)-224), RD32(0x143FF0u));
            WRF32((sp0_ + (uint32_t)-264), ((float)((RDF64(0x143FF8u) / ((double_t_)(((float)((dVar4 - dVar3)))))))));
            WRF32((sp0_ + (uint32_t)-248), ((float)((RDF64(0x143FF8u) / dVar2))));
            WRF32((sp0_ + (uint32_t)-220), ((-RDF32((uint32_t)((0x39B18Cu + (uint32_t)(iVar1) * 1u)))) / (RDF32((uint32_t)((0x39B0E4u + (uint32_t)(iVar1) * 1u))) - RDF32((uint32_t)((0x39B0ACu + (uint32_t)(iVar1) * 1u))))));
            RCALL( g_cpu->lr = DRET_; mtx_push_ppc(g_cpu);, g_cpu->r[3]);
            RCALL(g_cpu->r[3] = (uint32_t)((0x39B044u + (uint32_t)(iVar1) * 1u)); g_cpu->lr = DRET_; mtx_load_ppc(g_cpu);, g_cpu->r[3]);
            RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-216)); g_cpu->r[4] = (uint32_t)((sp0_ + (uint32_t)-212)); g_cpu->r[5] = (uint32_t)((sp0_ + (uint32_t)-208)); g_cpu->f[1] = (fpr_t)(param_5); g_cpu->f[2] = (fpr_t)(param_6); g_cpu->f[3] = (fpr_t)(param_7); g_cpu->lr = DRET_; mtx_transform_to_ppc(g_cpu);, g_cpu->r[3]);
            RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-264)); g_cpu->lr = DRET_; mtx_load_ppc(g_cpu);, g_cpu->r[3]);
            RCALL(g_cpu->r[3] = (uint32_t)((0x39B044u + (uint32_t)(iVar1) * 1u)); g_cpu->lr = DRET_; mtx_mul_ppc(g_cpu);, g_cpu->r[3]);
#ifndef ECA_BEE88_NOMEMO
#ifdef ECA_BEE88_CHECK
            if (hit_) {
                int bad_ = RD64(sp0_ - 184u) != mo_->w64;
                for (int k_ = 0; k_ < 12; k_++) bad_ |= RD32(sp0_ - 264u + 4u * (uint32_t)k_) != mo_->s[k_] ||
                                                       __builtin_memcmp(&mo_->m1[k_], &g_cpu->f[20 + k_], sizeof(fpr_t));
                bee88_checked++;
                if (!(bee88_checked & (bee88_checked - 1))) { extern void rt_diag(const char *, ...); rt_diag("BEE88 checked %u, differ %u\n", bee88_checked, bee88_diff); }
                if (bad_ && bee88_diff++ < 10) { extern void rt_diag(const char *, ...); rt_diag("BEE88 check: cache differs (viewport %d)\n", param_1); }
            }
#endif
            __builtin_memcpy(mo_->key, key_, sizeof key_);
            for (int k_ = 0; k_ < 12; k_++) mo_->s[k_] = RD32(sp0_ - 264u + 4u * (uint32_t)k_);
            mo_->w64 = RD64(sp0_ - 184u);
            for (int k_ = 0; k_ < 12; k_++) mo_->m1[k_] = g_cpu->f[20 + k_];
            mo_->fkinv = (float)(1.0f / (float)RDF64(0x143FF8u));   /* fast tier: x's scale, (0x39B0E4 - 0x39B0AC) / k */
            mo_->fsx = (float)(BITS2F(key_[6]) - BITS2F(key_[7])) * mo_->fkinv;
            mo_->valid = 1;
            bee88_misses++;
#endif
        }
        RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-204)); g_cpu->r[4] = (uint32_t)((sp0_ + (uint32_t)-200)); g_cpu->r[5] = (uint32_t)((sp0_ + (uint32_t)-196)); g_cpu->f[1] = (fpr_t)(param_5); g_cpu->f[2] = (fpr_t)(param_6); g_cpu->f[3] = (fpr_t)(param_7); g_cpu->lr = DRET_; mtx_transform_to_ppc(g_cpu);, g_cpu->r[3]);
        RCALL( g_cpu->lr = DRET_; mtx_pop_ppc(g_cpu);, g_cpu->r[3]);
        (dVar2 = (double_t_)(((double_t_)(((float)((((double_t_)(RDF32((uint32_t)((0x39B0E4u + (uint32_t)(iVar1) * 1u))))) - ((double_t_)(RDF32((uint32_t)((0x39B0ACu + (uint32_t)(iVar1) * 1u))))))))))));
        WRF32(param_2, ((float)((((double_t_)(RDF32((uint32_t)((0x39B0ACu + (uint32_t)(iVar1) * 1u))))) + (((double_t_)(FMADD_(((double_t_)((RDF32((sp0_ + (uint32_t)-204)) / (-RDF32((sp0_ + (uint32_t)-208)))))), dVar2, dVar2))) / RDF64(0x143FF8u))))));
        (dVar2 = (double_t_)(((double_t_)(((float)((((double_t_)(RDF32((uint32_t)((0x39B0C8u + (uint32_t)(iVar1) * 1u))))) - ((double_t_)(RDF32((uint32_t)((0x39B100u + (uint32_t)(iVar1) * 1u))))))))))));
        WRF32(param_3, ((float)((((double_t_)(RDF32((uint32_t)((0x39B100u + (uint32_t)(iVar1) * 1u))))) + (((double_t_)(FMADD_(((double_t_)((RDF32((sp0_ + (uint32_t)-200)) / (-RDF32((sp0_ + (uint32_t)-208)))))), dVar2, dVar2))) / RDF64(0x143FF8u))))));
        WRF32(param_4, RDF32((sp0_ + (uint32_t)-208)));
#ifdef ECA_FAST_PROJ_CHECK
        if (fchk_) {
            static float mx_, my_, mz_; static uint32_t n_;
            const float ex_ = __builtin_fabsf(fx_ - RDF32(param_2)) / (__builtin_fabsf(RDF32(param_2)) + 1.0f), ey_ = __builtin_fabsf(fy_ - RDF32(param_3)) / (__builtin_fabsf(RDF32(param_3)) + 1.0f);
            const float ez_ = __builtin_fabsf(fz_ - RDF32(param_4)) / (__builtin_fabsf(RDF32(param_4)) + 1e-6f);
            int up_ = 0;
            if (ex_ > mx_) { mx_ = ex_; up_ = 1; }
            if (ey_ > my_) { my_ = ey_; up_ = 1; }
            if (ez_ > mz_) { mz_ = ez_; up_ = 1; }
            if (up_ || !(++n_ & 0xFFFF)) { extern void rt_diag(const char *, ...); rt_diag("FASTPROJ max rel dx %g rel dy %g rel dz %g (x %g y %g z %g) n %u\n", mx_, my_, mz_, RDF32(param_2), RDF32(param_3), RDF32(param_4), n_); }
        }
#endif
        return;
    }

void DECOMP_BRIDGE(f_000BEE88)(cpu_t *c)
{
    TRACE_ENTER(c, 0xBEE88u);
    d_000BEE88((int32_t)c->r[3], (uint32_t)c->r[4], (uint32_t)c->r[5], (uint32_t)c->r[6], (double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3]);
}
