/* hand-written: 0xB2B18, is the point (px, py, pz) inside a quad, tested in one projection plane.
   The quad: an int plane selector at +16 (0: the y-z plane, 1: z-x, 2: x-y), a sign per plane at
   +0 / +4 / +8, and four vertices of three floats at +20 + 12k. For each edge A -> B the original
   takes the 2-D cross product (A.u - P.u)(B.v - A.v) - (A.v - P.v)(B.u - A.u) with one fused
   multiply-subtract, scales it by the sign, and fails when it is below the threshold at 0x1423BC.
   Written with the same single-rounding steps as the machine code (Ghidra's C rounded the products
   apart, which flipped results at the boundary). Returns 1 inside, 0 outside or for another plane. */
#include "decomp_rt.h"

static int edge_ok(fpr_t au, fpr_t av, fpr_t bu, fpr_t bv, fpr_t pu, fpr_t pv, fpr_t sign, fpr_t thr)
{
    fpr_t t = RS(av - pv);
    fpr_t du = RS(bu - au);
    fpr_t e = RS(au - pu);
    fpr_t dv = RS(bv - av);
    t = RS(t * du);
    e = RS(FMADD_(e, dv, -t));        /* fmsubs: one rounding */
    e = RS(sign * e);
    return e >= thr;           /* false for NaN, as the original's ge test */
}

uint32_t point_in_quad(uint32_t q, double_t_ px, double_t_ py, double_t_ pz)
{
    enum { DFUNC_ = 0xB2B18 };
    int32_t plane = (int32_t)RD32(q + 16u);
    int ui, vi;   /* the components (0 x, 1 y, 2 z) used as u and v */
    fpr_t pu, pv;
    if (plane == 0)      { ui = 1; vi = 2; pu = py; pv = pz; }
    else if (plane == 1) { ui = 2; vi = 0; pu = pz; pv = px; }
    else if (plane == 2) { ui = 0; vi = 1; pu = px; pv = py; }
    else return 0;
    fpr_t sign = RDF32(q + (uint32_t)plane * 4u);
    fpr_t thr = RDF32(0x1423BCu);
    for (int k = 0; k < 4; k++) {
        uint32_t a = q + 20u + 12u * (uint32_t)k, b = q + 20u + 12u * (uint32_t)((k + 1) & 3);
        if (!edge_ok(RDF32(a + 4u * ui), RDF32(a + 4u * vi), RDF32(b + 4u * ui), RDF32(b + 4u * vi),
                     pu, pv, sign, thr))
            return 0;
    }
    return 1;
}

void DECOMP_BRIDGE(f_000B2B18)(cpu_t *c)
{
    TRACE_ENTER(c, 0xB2B18u);
    c->r[3] = point_in_quad((uint32_t)c->r[3], (double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3]);
}
