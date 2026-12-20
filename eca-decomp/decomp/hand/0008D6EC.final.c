/* hand-written from the generated C of 0x8D6EC: for each triangle of a deformed mesh, the face
   normal of its three vertices, packed into the low 24 bits of three words. The callees are done
   here with the same arithmetic (each rounding and fused multiply-add as their generated C):
   0x8C98C (the two edges), 0xCA250 (their cross product), 0xCA290 (normalised; 1/sqrt through
   0xCC438 as before) and 0x8C94C (x * the scale at 0x138D08, truncated, bytes rearranged). The
   stack locals (vertices at sp-120, cross product at sp-72, normal at sp-60) are written for the
   last triangle (the earlier ones' are overwritten in the original), and the interrupt polls are
   where the loops had them. */
#include "decomp_rt.h"
#if defined(__sh__) && defined(MATHLIB_FAST)
#include <sh4zam/shz_scalar.h>
#endif

static inline __attribute__((always_inline)) uint32_t d8d6ec_pack(double_t_ param_1, double_t_ scale)   /* 0x8C94C (scale: the float at 0x138D08) */
{
    uint32_t uVar1 = (uint32_t)F2I((param_1 * scale));
    return ((((int32_t)uVar1) >> 0x18) & 0xffffffu) | ((uVar1 >> 8) & 0xff00) | ((uVar1 & 0xff00) << 8);
}

/* 0xCC438's result for a positive normal x, as its fast path computes it (cc438_fast in
   000CC438.final.c: the same operations in the same order), without its side effects: the
   registers and guest-stack words it leaves are overwritten by the next triangle's call, so only
   the last triangle makes the real call. 0 for other inputs (they take the call). */
static inline __attribute__((always_inline)) int d8d6ec_isqrt(double_t_ x, double_t_ *out)
{
    const float xs = (float)x;
    uint32_t b;
    __builtin_memcpy(&b, &xs, 4);
    if (b - 0x00800000u >= 0x7F000000u)
        return 0;
    fpr_t f1 = RS(x);
    const fpr_t f2 = mem_rf32(0x1508u);
    fpr_t f3 = RS(f2 + f2);
    f3 = RS(f3 + f2);
    const fpr_t f4 = (f2 * f1);
#if defined(__sh__) && defined(MATHLIB_FAST)
    f1 = shz_inv_sqrtf_fsrra(f1);
#else
    f1 = (FONE / FSQRT(f1));
#endif
    for (int k = 0; k < 3; k++) {
        fpr_t f5 = (f1 * f1);
        f5 = (-FMA3(f5, f4, -f3));
        f1 = (f1 * f5);
    }
    *out = (double_t_)RS(f1);
    return 1;
}

void mesh_tri_normals(uint32_t param_1)
{
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x8D6EC, DRET_ = 0x8D6EE };
    GFRAME(128);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(128u, 1, 0x19070064u, 0x00000000u);
    int32_t iVar9 = 4;
    /* the count, and the packing scale (0x8C94C reads it each call; game data, never written) once;
       the triangle records, vertex records and packed words through host pointers when they lie
       in one allocated page (gbase_ptr), else the accessors */
    const int32_t cnt_ = RD32S(param_1);
    const double_t_ kpack_ = (double_t_)RDF32(0x138D08u);
    for (int32_t iVar8 = 0; iVar8 < cnt_; iVar8++) {
        DPOLL();
        const uint32_t piVar10 = (uint32_t)(((int32_t)param_1) + iVar9);
        const uint8_t *const tp_ = gbase_ptr(piVar10, 0, 20);
#define D8D6EC_TRI(o) (tp_ ? RW(tp_ + (o))->w : RD32(piVar10 + (uint32_t)(o)))
        /* the stack locals: only the last triangle's survive (each triangle overwrites the last
           one's), so only it writes them */
        const int last_ = !(iVar8 + 1 < cnt_);
        uint32_t w[9];
#define D8D6EC_VTX(k) do { \
            DPOLL(); \
            const uint32_t va_ = D8D6EC_TRI(8 + 4 * (k)); \
            const uint8_t *const vp_ = gbase_ptr(va_, 0xc, 0x18); \
            if (vp_) { w[3 * (k)] = RW(vp_ + 0xc)->w; w[3 * (k) + 1] = RW(vp_ + 0x10)->w; w[3 * (k) + 2] = RW(vp_ + 0x14)->w; } \
            else { w[3 * (k)] = RD32(va_ + 0xcu); w[3 * (k) + 1] = RD32(va_ + 0x10u); w[3 * (k) + 2] = RD32(va_ + 0x14u); } \
            if (last_) { WR32(sp0_ + (uint32_t)(-120 + 12 * (k)), w[3 * (k)]); WR32(sp0_ + (uint32_t)(-116 + 12 * (k)), w[3 * (k) + 1]); \
                         WR32(sp0_ + (uint32_t)(-112 + 12 * (k)), w[3 * (k) + 2]); } \
        } while (0)
        D8D6EC_VTX(0);
        D8D6EC_VTX(1);
        D8D6EC_VTX(2);
#undef D8D6EC_VTX
        /* 0x8C98C: edges v1 - v0, v2 - v1 (float differences), then 0xCA250 */
        const double_t_ param_4 = (double_t_)(BITS2F(w[3]) - BITS2F(w[0]));
        const double_t_ param_5 = (double_t_)(BITS2F(w[4]) - BITS2F(w[1]));
        const double_t_ param_6 = (double_t_)(BITS2F(w[5]) - BITS2F(w[2]));
        const double_t_ param_7 = (double_t_)(BITS2F(w[6]) - BITS2F(w[3]));
        const double_t_ param_8 = (double_t_)(BITS2F(w[7]) - BITS2F(w[4]));
        const double_t_ param_9 = (double_t_)(BITS2F(w[8]) - BITS2F(w[5]));
        const float cx = ((float)RS(FMADD_(param_5, param_9, -(fpr_t)(((double_t_)(((float)((param_8 * param_6)))))))));
        const float cy = ((float)RS(FMADD_(param_6, param_7, -(fpr_t)(((double_t_)(((float)((param_9 * param_4)))))))));
        const float cz = ((float)RS(FMADD_(param_4, param_8, -(fpr_t)(((double_t_)(((float)((param_7 * param_5)))))))));
        if (last_) {
            WRF32(sp0_ + (uint32_t)-72, cx);
            WRF32(sp0_ + (uint32_t)-68, cy);
            WRF32(sp0_ + (uint32_t)-64, cz);
        }
        /* 0xCA290: normalise */
        {
            const double_t_ x = (double_t_)cx, y = (double_t_)cy, z = (double_t_)cz;
            double_t_ dVar1, dVar2, dVar3;
            (dVar1 = (double_t_)(((double_t_)(((float)(((float)RS(FMADD_(z, z, ((double_t_)(((float)(((float)RS(FMADD_(y, y, ((double_t_)(((float)((x * x)))))))))))))))))))));
            if ((dVar1 == 0.0f)) {
                dVar3 = dVar1;
                dVar2 = dVar1;
#if defined(ECA_FAST_MESH) && defined(__sh__) && defined(MATHLIB_FAST)
            } else if (!last_ && dVar1 > 0.0f) {   /* fast tier: FSRRA alone (the normal only lights the mesh) */
                dVar2 = (double_t_)shz_inv_sqrtf_fsrra((float)dVar1);
#else
            } else if (0) {
#endif
                dVar1 = (double_t_)(((double_t_)(((float)((dVar2 * x))))));
                dVar3 = (double_t_)(((double_t_)(((float)((dVar2 * y))))));
                dVar2 = (double_t_)(((double_t_)(((float)((dVar2 * z))))));
            } else if (!last_ && d8d6ec_isqrt(dVar1, &dVar2)) {   /* not the last triangle */
                dVar1 = (double_t_)(((double_t_)(((float)((dVar2 * x))))));
                dVar3 = (double_t_)(((double_t_)(((float)((dVar2 * y))))));
                dVar2 = (double_t_)(((double_t_)(((float)((dVar2 * z))))));
            } else {
                g_cpu->f[1] = (fpr_t)dVar1;
                g_cpu->lr = 0xCA292u;
                inv_sqrt_ppc(g_cpu);
                if (__builtin_expect(g_unwind != 0, 0))
                    return;
                dVar2 = (double_t_)g_cpu->f[1];
                dVar1 = (double_t_)(((double_t_)(((float)((dVar2 * x))))));
                dVar3 = (double_t_)(((double_t_)(((float)((dVar2 * y))))));
                dVar2 = (double_t_)(((double_t_)(((float)((dVar2 * z))))));
            }
            if (last_) {
                WRF32(sp0_ + (uint32_t)-60, ((float)(dVar1)));
                WRF32(sp0_ + (uint32_t)-56, ((float)(dVar3)));
                WRF32(sp0_ + (uint32_t)-52, ((float)(dVar2)));
            }
            const float nx = (float)dVar1, ny = (float)dVar3, nz = (float)dVar2;
            uint32_t uVar3, uVar4, uVar5;
            double_t_ dVar11;
            if ((D8D6EC_TRI(0) == 0)) {
                uVar3 = d8d6ec_pack((double_t_)nx, kpack_);
                uVar4 = d8d6ec_pack((double_t_)ny, kpack_);
                dVar11 = (double_t_)nz;
            } else {
                uVar3 = d8d6ec_pack(-((double_t_)nx), kpack_);
                uVar4 = d8d6ec_pack(-((double_t_)ny), kpack_);
                dVar11 = -((double_t_)nz);
            }
            uVar5 = d8d6ec_pack(dVar11, kpack_);
            g_cpu->r[3] = uVar5;   /* as the last call left them */
            g_cpu->f[1] = (fpr_t)dVar11;
            /* the polygon's three words (the pointer read once: the stores go to the polygon, not
               to this record) */
            const uint32_t pw_ = D8D6EC_TRI(4);
            uint8_t *const pp_ = gbase_ptr(pw_, 4, 0x10);
            if (pp_) {
                RW(pp_ + 4)->w = (RW(pp_ + 4)->w & 0xff000000u) | uVar3;
                RW(pp_ + 8)->w = (RW(pp_ + 8)->w & 0xff000000u) | uVar4;
                RW(pp_ + 0xc)->w = (RW(pp_ + 0xc)->w & 0xff000000u) | uVar5;
            } else {
                WR32(pw_ + 4u, (RD32(pw_ + 4u) & 0xff000000u) | uVar3);
                WR32(pw_ + 8u, (RD32(pw_ + 8u) & 0xff000000u) | uVar4);
                WR32(pw_ + 0xcu, (RD32(pw_ + 0xcu) & 0xff000000u) | uVar5);
            }
            iVar9 = iVar9 + 0x18;
#undef D8D6EC_TRI
        }
    }
    return;
}

void DECOMP_BRIDGE(f_0008D6EC)(cpu_t *c)
{
    TRACE_ENTER(c, 0x8D6ECu);
    mesh_tri_normals((uint32_t)c->r[3]);
}
