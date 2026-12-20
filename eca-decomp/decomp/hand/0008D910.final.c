/* hand-written: 0x8D910 updates a list of transformed points: a count, then 88-byte entries from +4,
   each { float a[3]; float a_out[3]; float b[3]; float b_out[3]; uint32 matrix; ... }. For each
   entry with a matrix (+48, kept in what Ghidra typed a float slot) it loads that matrix (0xCB64C,
   which takes it in r3: the draft called it with nothing) and transforms a through 0xCA688 and b
   through 0xCA7E8 into the output slots. */
#include "decomp_rt.h"
#if defined(ECA_FAST_MESH) && defined(__sh__)
#include <sh4zam/shz_xmtrx.h>   /* fast tier: the bone matrix in XMTRX, the points through FTRV */
#endif

void points_update(uint32_t list)
{
    enum { DFUNC_ = 0x8D910, DRET_ = 0x8D912 };
    cpu_t *c = g_cpu;
    GFRAME(32);   /* the original frame: back chain, r27-r31 saved, LR in the caller's slot */
    WR32(sp0_ - 32u, sp0_);
    for (int k = 27; k <= 31; k++)
        WR32(sp0_ - 32u + 12u + (uint32_t)(k - 27) * 4u, c->r[k]);
    WR32(sp0_ + 4u, c->lr);
    uint32_t lr = c->lr;
#ifndef ECA_8D910_SLOW
    /* every point through the natives directly (0xCA688 / 0xCA7E8 are wrappers that push frames,
       store their arguments on the stack and call 0xCBC40 / 0xCBC74), then the last point once more
       through the wrappers: the same outputs again, and the registers and stack words they leave */
    int32_t last = -1;
    /* the points (88 bytes each, after the count) through one host pointer when the array lies in
       one allocated page or block; a bone matrix shared by consecutive points is loaded once (the
       loop writes only the points' outputs, never a matrix: the array and the matrix must not
       overlap, checked) */
    const int32_t n_ = (int32_t)RD32(list);
    uint8_t *const arr_ = n_ > 0 ? gbase_ptr(list, 0, 4 + 88 * n_) : 0;
    const uint32_t arr_end_ = list + 4u + 88u * (uint32_t)(n_ > 0 ? n_ : 0);
    uint32_t mlast_ = 0;
#define D8D910_F(a) (arr_ ? BITS2F(RW(arr_ + ((a) - list))->w) : RDF32(a))
#define D8D910_WF(a, v) do { if (arr_) { union { float f_; uint32_t u_; } x_ = { (v) }; RW(arr_ + ((a) - list))->w = x_.u_; } \
                             else WRF32((a), (v)); } while (0)
    for (int32_t i = 0; i < n_; i++) {
        uint32_t e = list + 4u + 88u * (uint32_t)i;
        uint32_t m = arr_ ? RW(arr_ + (e + 48u - list))->w : RD32(e + 48u);
        if (m == 0)
            continue;
#if defined(ECA_FAST_MESH) && defined(__sh__)
        if (arr_) {   /* fast tier: FTRV (the last point is done again exactly, below) */
            if (m != mlast_ || (m + 48u > list && m < arr_end_)) {
                const uint8_t *mp_ = gbase_ptr(m, 0, 48);
                float mb_[12];
                if (!mp_) { for (int k = 0; k < 12; k++) mb_[k] = RDF32(m + 4u * (uint32_t)k); mp_ = (const uint8_t *)mb_; }
                const shz_vec3_t *cv_ = (const shz_vec3_t *)mp_;
                shz_xmtrx_load_cols_3x4(&cv_[0], &cv_[1], &cv_[2], &cv_[3]);
                mlast_ = m;
            }
            float *const ep_ = (float *)(arr_ + (e - list));
            const shz_vec3_t p_ = shz_xmtrx_transform_point3((shz_vec3_t){ .x = ep_[0], .y = ep_[1], .z = ep_[2] });
            ep_[3] = p_.x; ep_[4] = p_.y; ep_[5] = p_.z;
            const shz_vec3_t n_ = shz_xmtrx_transform_vec3((shz_vec3_t){ .x = ep_[6], .y = ep_[7], .z = ep_[8] });
            ep_[9] = n_.x; ep_[10] = n_.y; ep_[11] = n_.z;
            last = i;
            continue;
        }
#endif
        if (m != mlast_ || (m + 48u > list && m < arr_end_)) {
            c->r[3] = m;
            hle_mload(c);
            mlast_ = m;
        }
        c->f[1] = D8D910_F(e); c->f[2] = D8D910_F(e + 4u); c->f[3] = D8D910_F(e + 8u);
        hle_mpoint(c);
        D8D910_WF(e + 12u, (float)c->f[1]); D8D910_WF(e + 16u, (float)c->f[2]); D8D910_WF(e + 20u, (float)c->f[3]);
        c->f[1] = D8D910_F(e + 24u); c->f[2] = D8D910_F(e + 28u); c->f[3] = D8D910_F(e + 32u);
        hle_mvector(c);
        D8D910_WF(e + 36u, (float)c->f[1]); D8D910_WF(e + 40u, (float)c->f[2]); D8D910_WF(e + 44u, (float)c->f[3]);
        last = i;
    }
#undef D8D910_F
#undef D8D910_WF
    for (int32_t i = last; i >= 0 && i == last; i++) {
#else
    for (int32_t i = 0; i < (int32_t)RD32(list); i++) {
#endif
        uint32_t e = list + 4u + 88u * (uint32_t)i;
        uint32_t m = RD32(e + 48u);
        if (m == 0)
            continue;
        c->r[3] = m;
        c->lr = DRET_;
        mtx_load_ppc(c);   /* load the matrix */
        c->f[1] = RDF32(e); c->f[2] = RDF32(e + 4u); c->f[3] = RDF32(e + 8u);
        c->r[3] = e + 12u; c->r[4] = e + 16u; c->r[5] = e + 20u;
        mtx_transform_to_ppc(c);
        if (g_unwind) break;
        c->f[1] = RDF32(e + 24u); c->f[2] = RDF32(e + 28u); c->f[3] = RDF32(e + 32u);
        c->r[3] = e + 36u; c->r[4] = e + 40u; c->r[5] = e + 44u;
        mtx_rotate_vec_to_ppc(c);
        if (g_unwind) break;
    }
    c->lr = lr;
}

void DECOMP_BRIDGE(f_0008D910)(cpu_t *c)
{
    TRACE_ENTER(c, 0x8D910u);
    points_update((uint32_t)c->r[3]);
}
