/* hand-written: 0xB66A0, one step of an eased value:
     struct { float cur, target; int total, frame, mode; }
   mode 0 snaps cur to target; mode 1 sets cur to cur + (target - cur) * frame / total; the other
   modes first advance the frame (frame + 1 reaching total snaps to the target and sets mode 0), then
   mode 2 steps cur by (target - cur) / (total - frame + 1); modes 3 and 4 ease in quadratically and
   cubically. Ghidra typed the struct float *, so its draft compared the mode as denormal floats and
   negated the counts as floats; written here with the struct's real types and every step rounded to
   single as the machine code does (the two fused multiply-adds of mode 4 included). */
#include "decomp_rt.h"

void ease_step(uint32_t p)
{
    enum { DFUNC_ = 0xB66A0 };
    fpr_t cur = RDF32(p), target = RDF32(p + 4u);
    fpr_t n = RS((fpr_t)(int32_t)RD32(p + 8u));    /* exact (the 0x43300000 trick), then single */
    fpr_t f = RS((fpr_t)(int32_t)RD32(p + 12u));
    int32_t mode = (int32_t)RD32(p + 16u);
    if (mode == 0) {
        WRF32(p, (float)target);
        return;
    }
    fpr_t v;
    if (mode == 1) {
        v = RS(target - cur);
        v = RS(v * f);
        v = RS(v / n);
        v = RS(v + cur);
        WRF32(p, (float)v);
        return;
    }
    const fpr_t c1 = RDF32(0x143298u);
    f = RS(f + c1);
    if (f >= n) {   /* the last frame */
        uint32_t last = (uint32_t)F2I(n);
        WR32(p + 16u, 0);
        WRF32(p, (float)target);
        WR32(p + 12u, last);
        return;
    }
    WR32(p + 12u, (uint32_t)F2I(f));
    if (mode == 2) {
        fpr_t s = RS(n - f);
        v = RS(target - cur);
        s = RS(s + c1);
        v = RS(v / s);
        v = RS(v + cur);
    } else if (mode == 3) {
        fpr_t a = RS(n + c1), b = RS(f + c1);
        a = RS(n * a);
        b = RS(f * b);
        fpr_t g = RS(f - c1);
        v = RS(target - cur);
        b = RS(a - b);
        g = RS(f * g);
        v = RS(v * b);
        a = RS(a - g);
        v = RS(v / a);
        v = RS(target - v);
    } else if (mode == 4) {
        fpr_t a = RS(n + c1), nn = RS(n + n);
        v = RS(target - cur);
        a = RS(n * a);
        fpr_t b = RS(nn * f);
        fpr_t g = RS(f - c1);
        fpr_t h = RS(f - RDF32(0x14329Cu));
        b = RS(a - b);
        nn = RS(nn * g);
        b = RS(FMADD_(f, g, b));    /* fmadds */
        a = RS(a - nn);
        v = RS(v * b);
        g = RS(FMADD_(g, h, a));    /* fmadds */
        v = RS(v / g);
        v = RS(target - v);
    } else {
        return;
    }
    WRF32(p, (float)v);
}

void DECOMP_BRIDGE(f_000B66A0)(cpu_t *c)
{
    TRACE_ENTER(c, 0xB66A0u);
    ease_step((uint32_t)c->r[3]);
}
