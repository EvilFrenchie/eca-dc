/* hand-written: 0x2D318, the nearest hit of the segment A -> B on a collision mesh.

   The mesh: a group count, then groups: { int npoly; float max[3]; float min[3]; poly[npoly] }, a
   poly being 72 bytes: { float n[3], d; int plane; float v[4][3]; int flags; } (plane: which
   coordinate to drop for the inside test, 0 x, 1 y, 2 z; any other value accepts the poly without
   one). Groups whose box misses the segment's box are skipped, polys whose flags share a bit with
   `mask` too, and so are polys the segment does not cross (from the front, crossings only count
   when the word at 0x173B5C is not positive). The crossing point is kept if it is inside the
   poly's outline (each edge's 2-D cross product, scaled by the dropped normal component, not below
   the threshold at 0xF7F1C) and nearer B than the hit so far. The hit is left at 0x3B34EC..0x3B3510
   (flags, squared distance, point, poly, plane) and its flags returned (0: none).

   Every step rounds to single as the machine code does, the fused multiply-adds included (Ghidra's
   C rounded the products apart, and its draft kept the hit flags in a float). */
#include "decomp_rt.h"

static int edge_out(fpr_t au, fpr_t av, fpr_t bu, fpr_t bv, fpr_t pu, fpr_t pv, fpr_t sign, fpr_t thr)
{
    fpr_t t = RS(av - pv);
    fpr_t du = RS(bu - au);
    fpr_t e = RS(au - pu);
    fpr_t dv = RS(bv - av);
    t = RS(t * du);
    e = RS(FMADD_(e, dv, -t));   /* fmsubs */
    e = RS(sign * e);
    return e < thr;       /* outside (NaN counts as inside, as the original's lt test) */
}

uint32_t collision_mesh_hit(uint32_t mesh, uint32_t mask, double_t_ ax, double_t_ ay, double_t_ az, double_t_ bx, double_t_ by, double_t_ bz)
{
    enum { DFUNC_ = 0x2D318 };
    const fpr_t thr = RDF32(0xF7F1Cu);
    const int32_t front_ok = (int32_t)RD32(0x173B5Cu);
    WR32(0x3B34FCu, 0);
    /* A goes through the stack as single (stfs / lfs); B stays in registers */
    const fpr_t Ax = RS(ax), Ay = RS(ay), Az = RS(az);
    const fpr_t Bx = bx, By = by, Bz = bz;
    /* the segment's box, as stored (single) */
    fpr_t minx, maxx, miny, maxy, minz, maxz;
    if (Ax >= Bx) { minx = RS(Bx); maxx = Ax; } else { minx = Ax; maxx = RS(Bx); }
    if (Ay >= By) { miny = RS(By); maxy = Ay; } else { miny = Ay; maxy = RS(By); }
    if (Az >= Bz) { minz = RS(Bz); maxz = Az; } else { minz = Az; maxz = RS(Bz); }

    uint32_t hit = 0;
    fpr_t best = thr;
    int32_t ngroups = (int32_t)RD32(mesh);
    uint32_t g = mesh + 4u;
    while (--ngroups >= 0) {
        int32_t npoly = (int32_t)RD32(g);
        if (!(RDF32(g + 4u) < minx || RDF32(g + 8u) < miny || RDF32(g + 12u) < minz ||
              RDF32(g + 16u) > maxx || RDF32(g + 20u) > maxy || RDF32(g + 24u) > maxz)) {
            uint32_t p = g + 28u;
            for (int32_t k = npoly; --k >= 0; p += 72u) {
                if (RD32(p + 68u) & mask)
                    continue;
                fpr_t nx = RDF32(p), ny = RDF32(p + 4u), nz = RDF32(p + 8u), d = RDF32(p + 12u);
                fpr_t t = RS(ny * Ay);
                t = RS(FMADD_(nx, Ax, t));
                t = RS(FMADD_(nz, Az, t));
                fpr_t da = RS(t + d);
                fpr_t db;
                if (da > thr) {
                    if (front_ok > 0)
                        continue;
                    t = RS(ny * By);
                    t = RS(FMADD_(nx, Bx, t));
                    t = RS(FMADD_(nz, Bz, t));
                    db = RS(t + d);
                    if (db >= thr)
                        continue;
                    db = -db;
                } else {
                    t = RS(ny * By);
                    t = RS(FMADD_(nx, Bx, t));
                    t = RS(FMADD_(nz, Bz, t));
                    db = RS(t + d);
                    if (db <= thr)
                        continue;
                    da = -da;
                }
                /* the crossing point: (db * A + da * B) / (da + db) */
                fpr_t s = RS(da + db);
                t = RS(db * Ax);
                t = RS(FMADD_(da, Bx, t));
                fpr_t ix = RS(t / s);
                t = RS(db * Ay);
                t = RS(FMADD_(da, By, t));
                fpr_t iy = RS(t / s);
                t = RS(db * Az);
                t = RS(FMADD_(da, Bz, t));
                fpr_t iz = RS(t / s);
                /* inside the outline, in the plane with the dropped coordinate */
                int32_t plane = (int32_t)RD32(p + 16u);
                if (plane == 0 || plane == 1 || plane == 2) {
                    static const int U[3] = { 1, 2, 0 }, V[3] = { 2, 0, 1 };   /* (y,z) (z,x) (x,y) */
                    const fpr_t P[3] = { ix, iy, iz };
                    int u = U[plane], v = V[plane];
                    fpr_t sign = RDF32(p + 4u * (uint32_t)plane);
                    int out = 0;
                    for (int e = 0; e < 4 && !out; e++) {
                        uint32_t va = p + 20u + 12u * (uint32_t)e, vb = p + 20u + 12u * (uint32_t)((e + 1) & 3);
                        out = edge_out(RDF32(va + 4u * u), RDF32(va + 4u * v), RDF32(vb + 4u * u),
                                       RDF32(vb + 4u * v), P[u], P[v], sign, thr);
                    }
                    if (out)
                        continue;
                }
                /* nearer B than the hit so far */
                fpr_t qy = RS(By - iy), qx = RS(Bx - ix), qz;
                qy = RS(qy * qy);
                qx = RS(FMADD_(qx, qx, qy));
                qz = RS(Bz - iz);
                fpr_t d2 = RS(FMADD_(qz, qz, qx));
                if (hit != 0 && !(d2 < best))
                    continue;
                best = d2;
                hit = RD32(p + 68u);
                WRF32(0x3B34F0u, (float)best);
                WRF32(0x3B34F4u, (float)ix);
                WRF32(0x3B3504u, (float)iy);
                WRF32(0x3B350Cu, (float)iz);
                WR32(0x3B34FCu, p);
                WRF32(0x3B34F8u, RDF32(p));
                WRF32(0x3B3508u, RDF32(p + 4u));
                WRF32(0x3B3510u, RDF32(p + 8u));
                WRF32(0x3B3500u, RDF32(p + 12u));
            }
        }
        g += (uint32_t)npoly * 72u + 28u;
    }
    WR32(0x3B34ECu, hit);
    return hit;
}

void DECOMP_BRIDGE(f_0002D318)(cpu_t *c)
{
    TRACE_ENTER(c, 0x2D318u);
    c->r[3] = collision_mesh_hit((uint32_t)c->r[3], (uint32_t)c->r[4], (double_t_)c->f[1], (double_t_)c->f[2], (double_t_)c->f[3], (double_t_)c->f[4], (double_t_)c->f[5], (double_t_)c->f[6]);
}
