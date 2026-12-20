/* Native versions of the game's matrix and trigonometry library (hand-written PowerPC assembly at
 * 0xCB5E0-0xCC1B4, called everywhere). They replace the translated routines (tools/ppc2c.py HLE).
 *
 * The library keeps a "current matrix" in f20-f31: a 3x3 rotation/scale in f20-f28 (rows of three)
 * and a translation in f29-f31; r15 is a matrix stack pointer (48 bytes a matrix, growing down).
 * Angles are 16 bits (0x10000 = 360 degrees). Sines come from tables in the boot ROM.
 *
 * Two arithmetic paths:
 *  - exact (the default; the host's reference): the same operations in the same order with the same
 *    single-precision rounding and the same ROM tables, so the frame tests stay byte-identical and
 *    check every routine here;
 *  - MATHLIB_FAST (the Dreamcast): plain float arithmetic (fused multiply-adds) and sh4zam for sine/cosine (FSCA) and
 *    atan2 (results differ from the arcade's in the last bits; accepted 2026-12-10).
 * Scratch registers the originals leave behind (f0-f11, r4-r7) are not reproduced except where a
 * caller may read them (sine/cosine in f1/f2 after the rotations). */
#include "cpu.h"
#include "rt.h"
#include "hw.h"

#ifdef MATHLIB_FAST   /* the Dreamcast port sets it; on the host: sh4zam's portable versions */
#include <sh4zam/shz_sh4zam.h>
#define FAST 1
#else
#define FAST 0
#endif

#define F(n) c->f[n]
#define MUL(a, b) RS((a) * (b))
#define MADD(a, b, d) RS((a) * (b) + (d))
#define MSUB(a, b, d) RS((a) * (b) - (d))

/* ---- trigonometry (16-bit angles) */
static inline float rom_sin16(uint32_t a)   /* as 0xCBCF4: table at 0xFF808000, mirrored for 90-180 */
{
    uint32_t idx = (a & 0x3FFF) * 4, base = 0xFF808000u;
    if (a & 0x4000) { base = 0xFF818000u; idx = (uint32_t)-(int32_t)idx; }
    float v = mem_rf32(base + idx);
    return (a & 0x8000) ? -__builtin_fabsf(v) : v;   /* sign bit set (the tables are positive) */
}
static inline void sincos16(uint32_t a, fpr_t *s, fpr_t *co)
{
#if FAST
    shz_sincos_t sc = shz_sincosu16((uint16_t)a);
    *s = sc.sin;
    *co = sc.cos;
#else
    *s = rom_sin16(a);
    *co = rom_sin16(a + 0x4000);
#endif
}

void hle_sincos(cpu_t *c)   /* 0xCBD28: f1 = sin(r3), f2 = cos(r3) */
{
    sincos16(c->r[3], &F(1), &F(2));
}
void hle_sin(cpu_t *c)      /* 0xCBCF4 */
{
    fpr_t s, co;
    sincos16(c->r[3], &s, &co);
    F(1) = s;
}
void hle_cos(cpu_t *c)      /* 0xCBCEC */
{
    fpr_t s, co;
    sincos16(c->r[3], &s, &co);
    F(1) = co;
}
#if FAST
/* lrintf (round to nearest, ties to even) without newlib's library call: |x| < 2^23 here */
static inline int32_t round_even(float x)
{
    int32_t i = (int32_t)x;   /* toward zero */
    float r = x - (float)i;   /* exact */
    if (r > 0.5f || (r == 0.5f && (i & 1))) i++;
    else if (r < -0.5f || (r == -0.5f && (i & 1))) i--;
    return i;
}
#endif
int hle_atan2(cpu_t *c)     /* 0xCC078: r3 = 16-bit angle of atan2(f2, f1); 0 for (0, 0) */
{
#if FAST
    float y = F(2), x = F(1);
    if (x != x || y != y) return 0;   /* NaN: the original's conventions */
    if (x == 0.0f && y == 0.0f) { c->r[3] = 0; return 1; }
    int32_t v = round_even(shz_atan2f(y, x) * (32768.0f / 3.14159265f));
    c->r[3] = (uint32_t)(int32_t)(int16_t)v;
    return 1;
#else
    (void)c;
    return 0;   /* the exact path is the original (its tables) */
#endif
}

/* ---- matrix stack and loads (r15 stack, 48 bytes a matrix) */
/* a run of words in one RAM page: its address for reading (unallocated pages read as the zero
   page) or writing (0 when not allocated yet: the accessors' slow path allocates) */
static inline const uint8_t *run_r(uint32_t a, uint32_t len)
{
    return (a < 0x800000u && !(a & 3u) && (a >> 16) == ((a + len - 1u) >> 16)) ? RAM_RPTR(a) : 0;
}
static inline uint8_t *run_w(uint32_t a, uint32_t len)
{
    uint8_t *p;
    return (a < 0x800000u && !(a & 3u) && (a >> 16) == ((a + len - 1u) >> 16) && (p = RAM_WPAGE(a)) != 0) ? p + (a & 0xFFFFu) : 0;
}
static inline float word_f(const uint8_t *p) { union { uint32_t u; float f; } x = { RW(p)->w }; return x.f; }
void hle_mpush(cpu_t *c)    /* 0xCB5E0 */
{
    uint32_t p = c->r[15] - 48;
    uint8_t *q = run_w(p, 48);
    if (q)
        for (int k = 0; k < 12; k++) { union { float f; uint32_t u; } x = { (float)F(20 + k) }; RW(q + 4 * k)->w = x.u; }
    else
        for (int k = 0; k < 12; k++) mem_wf32(p + 4 * k, (float)F(20 + k));
    c->r[15] = p;
}
void hle_mpop(cpu_t *c)     /* 0xCB614 */
{
    uint32_t p = c->r[15];
    const uint8_t *q = run_r(p, 48);
    if (q)
        for (int k = 0; k < 12; k++) F(20 + k) = word_f(q + 4 * k);
    else
        for (int k = 0; k < 12; k++) F(20 + k) = mem_rf32(p + 4 * k);
    c->r[15] = p + 48;
}
void hle_mload(cpu_t *c)    /* 0xCB64C: the whole matrix from r3 */
{
    const uint8_t *q = run_r(c->r[3], 48);
    if (q)
        for (int k = 0; k < 12; k++) F(20 + k) = word_f(q + 4 * k);
    else
        for (int k = 0; k < 12; k++) F(20 + k) = mem_rf32(c->r[3] + 4 * k);
}
void hle_mload3(cpu_t *c)   /* 0xCB680: the 3x3 part from r3 */
{
    for (int k = 0; k < 9; k++) F(20 + k) = mem_rf32(c->r[3] + 4 * k);
}
static inline void identity3(cpu_t *c)
{
    fpr_t one = mem_rf32(5380), zero = RS(one - one);   /* 1.0 from the small-data constants */
    F(20) = one; F(21) = zero; F(22) = zero;
    F(23) = zero; F(24) = one; F(25) = zero;
    F(26) = zero; F(27) = zero; F(28) = one;
}
void hle_midentity(cpu_t *c)   /* 0xCB710 */
{
    identity3(c);
    F(29) = F(30) = F(31) = F(21);
}
void hle_midentity3(cpu_t *c)  /* 0xCB734 */
{
    identity3(c);
}

/* M = A * M for the 3x3 part, A in f0-f8 (0xCB780) */
static inline __attribute__((always_inline)) void mul3(cpu_t *c, const fpr_t a[9])
{
    for (int col = 0; col < 3; col++) {
        fpr_t m0 = F(20 + col), m1 = F(23 + col), m2 = F(26 + col);
        fpr_t r0 = MUL(m0, a[0]), r1 = MUL(m0, a[3]), r2 = MUL(m0, a[6]);
        r0 = MADD(m1, a[1], r0); r1 = MADD(m1, a[4], r1); r2 = MADD(m1, a[7], r2);
        r0 = MADD(m2, a[2], r0); r1 = MADD(m2, a[5], r1); r2 = MADD(m2, a[8], r2);
        F(20 + col) = r0; F(23 + col) = r1; F(26 + col) = r2;
    }
}
void hle_mmul3(cpu_t *c)    /* 0xCB780: A in f0-f8 (read in place: f0-f8 and f20-f28 never overlap) */
{
    mul3(c, &F(0));
}
void hle_mmul3_mem(cpu_t *c)   /* 0xCB75C: A from r3 */
{
    fpr_t a[9];
    for (int k = 0; k < 9; k++) F(k) = a[k] = mem_rf32(c->r[3] + 4 * k);
    mul3(c, a);
}
void hle_mmul_mem(cpu_t *c)    /* 0xCB794: A (3x3 + translation) from r3: T += M * t, then the 3x3 */
{
    fpr_t a[9], t0 = mem_rf32(c->r[3] + 36), t1 = mem_rf32(c->r[3] + 40), t2 = mem_rf32(c->r[3] + 44);
    for (int k = 0; k < 9; k++) a[k] = mem_rf32(c->r[3] + 4 * k);
    F(29) = MADD(F(20), t0, F(29)); F(30) = MADD(F(21), t0, F(30)); F(31) = MADD(F(22), t0, F(31));
    F(29) = MADD(F(23), t1, F(29)); F(30) = MADD(F(24), t1, F(30)); F(31) = MADD(F(25), t1, F(31));
    F(29) = MADD(F(26), t2, F(29)); F(30) = MADD(F(27), t2, F(30)); F(31) = MADD(F(28), t2, F(31));
    mul3(c, a);
}

void hle_minverse(cpu_t *c)   /* 0xCB8D4: inverse of the matrix (cofactors / determinant) */
{
    fpr_t a0 = MUL(F(25), F(27)), a3 = MUL(F(23), F(28)), a6 = MUL(F(24), F(26));
    fpr_t a1 = MUL(F(28), F(21)), a4 = MUL(F(26), F(22)), a7 = MUL(F(27), F(20));
    fpr_t a2 = MUL(F(22), F(24)), a5 = MUL(F(20), F(25)), a8 = MUL(F(21), F(23));
    a0 = MSUB(F(24), F(28), a0); a3 = MSUB(F(25), F(26), a3); a6 = MSUB(F(23), F(27), a6);
    a1 = MSUB(F(27), F(22), a1); a4 = MSUB(F(28), F(20), a4); a7 = MSUB(F(26), F(21), a7);
    a2 = MSUB(F(21), F(25), a2); a5 = MSUB(F(22), F(23), a5); a8 = MSUB(F(20), F(24), a8);
    fpr_t det = MUL(F(20), a0);
    fpr_t t0 = MUL(F(29), a0), t1 = MUL(F(29), a1), t2 = MUL(F(29), a2);
    det = MADD(F(21), a3, det);
    t0 = MADD(F(30), a3, t0); t1 = MADD(F(30), a4, t1); t2 = MADD(F(30), a5, t2);
    det = MADD(F(22), a6, det);
    fpr_t inv = RS(FONE / det);
    t0 = RS(-(F(31) * a6 + t0)); t1 = RS(-(F(31) * a7 + t1)); t2 = RS(-(F(31) * a8 + t2));
    F(20) = MUL(a0, inv); F(21) = MUL(a1, inv); F(22) = MUL(a2, inv);
    F(23) = MUL(a3, inv); F(24) = MUL(a4, inv); F(25) = MUL(a5, inv);
    F(26) = MUL(a6, inv); F(27) = MUL(a7, inv); F(28) = MUL(a8, inv);
    F(29) = MUL(t0, inv); F(30) = MUL(t1, inv); F(31) = MUL(t2, inv);
}

/* rotations by the angle in r3 about one axis: two rows of the 3x3 mix (sin/cos left in f1/f2) */
static inline void rot_rows(cpu_t *c, int p, int q)   /* row p = p*c + q*s, row q = q*c - p*s */
{
    sincos16(c->r[3], &F(1), &F(2));
    fpr_t s = F(1), co = F(2);
    fpr_t q0 = MUL(F(q), s), q1 = MUL(F(q + 1), s), q2 = MUL(F(q + 2), s);
    fpr_t p0 = MUL(F(p), s), p1 = MUL(F(p + 1), s), p2 = MUL(F(p + 2), s);
    F(p) = MADD(F(p), co, q0); F(p + 1) = MADD(F(p + 1), co, q1); F(p + 2) = MADD(F(p + 2), co, q2);
    F(q) = MSUB(F(q), co, p0); F(q + 1) = MSUB(F(q + 1), co, p1); F(q + 2) = MSUB(F(q + 2), co, p2);
}
void hle_mrotx(cpu_t *c) { c->r[7] = c->lr; rot_rows(c, 23, 26); }   /* 0xCB9C4 */
void hle_mroty(cpu_t *c) { c->r[7] = c->lr; rot_rows(c, 26, 20); }   /* 0xCBA44 */
void hle_mrotz(cpu_t *c) { c->r[7] = c->lr; rot_rows(c, 20, 23); }   /* 0xCBAC4 */

void hle_mscale(cpu_t *c)   /* 0xCBBBC: rows scaled by f1, f2, f3 */
{
    F(20) = MUL(F(1), F(20)); F(21) = MUL(F(1), F(21)); F(22) = MUL(F(1), F(22));
    F(23) = MUL(F(2), F(23)); F(24) = MUL(F(2), F(24)); F(25) = MUL(F(2), F(25));
    F(26) = MUL(F(3), F(26)); F(27) = MUL(F(3), F(27)); F(28) = MUL(F(3), F(28));
}
void hle_mtranslate(cpu_t *c)   /* 0xCBBE4: T += M * (f1, f2, f3) */
{
    F(29) = MADD(F(20), F(1), F(29)); F(30) = MADD(F(21), F(1), F(30)); F(31) = MADD(F(22), F(1), F(31));
    F(29) = MADD(F(23), F(2), F(29)); F(30) = MADD(F(24), F(2), F(30)); F(31) = MADD(F(25), F(2), F(31));
    F(29) = MADD(F(26), F(3), F(29)); F(30) = MADD(F(27), F(3), F(30)); F(31) = MADD(F(28), F(3), F(31));
}
void hle_mset_translation(cpu_t *c)   /* 0xCBC0C: identity with translation (f1, f2, f3) */
{
    fpr_t one = mem_rf32(5380), zero = RS(F(3) - F(3));
    F(29) = F(1); F(30) = F(2); F(31) = F(3);
    F(20) = one; F(21) = zero; F(22) = zero;
    F(23) = zero; F(24) = one; F(25) = zero;
    F(26) = zero; F(27) = zero; F(28) = one;
}
/* 0xCBFB0: atan(f1) as a 16-bit angle in r3 (0x10000 a turn). |x| plus the bias at 0x1504 puts a
   table index in the float's mantissa; the ROM table at 0xFF827FF8.. gives slope and base for the
   interpolation; |x| > 1 is reflected (the quarter turn at 0x170980 minus atan(1/|x|)); the sign comes
   back last and fctiw rounds as the FPU's mode says. NaN and zero give 0, +-infinity +-0x4000. The
   caller's CR fields 6 and 7 are saved on the stack and restored. Kept as the machine code's steps
   (its condition-register tests are the point of it). */
void hle_atan16(cpu_t *c)
{
    c->r[4] = 0x170960u;
    c->f[3] = mem_rf32(0x1504u);          /* the bias */
    c->f[2] = FABS(c->f[1]);
    c->f[1] = RS(c->f[1]);
    c->r[1] = c->r[1] - 16u;
    c->r[3] = c->cr;
    mem_w32(c->r[1] + 4u, c->r[3]);
    CR_SETFIELD(c, 6, FPCLASS_C(c->f[1]));
    CR_SETFIELD(c, 7, FPCC_OF(c->f[1]));
    if ((c->cr >> 4) & 1) goto zero;       /* NaN */
    if ((c->cr >> 0) & 1) goto infinite;
    if ((c->cr >> 1) & 1) goto zero;       /* +-0 */
    FCMP(c, 0, c->f[2], c->f[3]);
    if ((c->cr >> 29) & 1) goto at_bias;
    if ((c->cr >> 30) & 1)                 /* |x| > 1 (above the bias): use 1 / |x| */
        c->f[2] = RS(FONE / c->f[2]);
    c->f[3] = RS(c->f[2] + c->f[3]);
    mem_wf32(c->r[1], (float)c->f[3]);
    c->r[3] = mem_r32(c->r[1]);
    c->r[3] = ROTL32(c->r[3], 24) & 0x7FF8u;   /* the table index from the mantissa */
    c->r[3] = c->r[3] + 0xFF830000u;
    c->r[3] = c->r[3] + 4294934536u;
    c->f[4] = mem_rf32(c->r[3]);
    c->f[3] = mem_rf32(c->r[3] + 4u);
    c->f[2] = RS(c->f[2] * c->f[4] + c->f[3]);   /* fmadds */
    if ((c->cr >> 30) & 1) {
        c->f[3] = mem_rf32(c->r[4] + 32u);
        c->f[2] = RS(c->f[3] - c->f[2]);
    }
    if (!((c->cr >> 2) & 1))
        c->f[2] = -c->f[2];
    c->f[2] = fctiw(c->f[2]);
    mem_w32(c->r[1], FPR_INT_BITS(c->f[2]));    /* stfiwx */
    c->r[3] = mem_r32(c->r[1]);
    goto done;
zero:
    c->r[3] = 0u;
    goto done;
infinite:
    c->r[3] = c->cr;
    c->r[3] = ROTL32(c->r[3], 12) & 0x8000u;
    c->r[3] = c->r[3] | 0x4000u;
    c->r[3] = (uint32_t)(int32_t)(int16_t)c->r[3];
    goto done;
at_bias: {
        c->r[3] = c->cr;
        c->r[3] = ROTL32(c->r[3], 28) & 0x80000000u;
        int32_t s = (int32_t)c->r[3];
        c->r[3] = (uint32_t)(s >> 17);
        c->ca = s < 0 && (s & 131071);
        c->r[3] = c->r[3] | 0x2000u;
    }
done:
    c->r[4] = mem_r32(c->r[1] + 4u);
    c->cr = (c->r[4] & 0xFFu) | (c->cr & 0xFFFFFF00u);
    c->r[1] = c->r[1] + 16u;
}

void hle_mrot_axis(cpu_t *c)   /* 0xCBB28: rotate by the angle r3 about the axis (f1, f2, f3) (unit) */
{
    /* the rotation matrix (Rodrigues: c + a^2 (1 - c), a b (1 - c) -+ c' s ...) multiplied in by
       0xCB780; the steps and their rounding as the original (fused negative multiply-subtracts) */
    uint32_t sp = c->r[1] - 16u;
    c->r[1] = sp;
    mem_wf32(sp, (float)F(29)); mem_wf32(sp + 4u, (float)F(30)); mem_wf32(sp + 8u, (float)F(31));
    c->r[7] = c->lr;
    F(9) = F(1); F(10) = F(2); F(11) = F(3);
    F(29) = RS(F(1) * F(1));
    F(30) = RS(F(2) * F(2));
    F(31) = RS(F(3) * F(3));
    hle_sincos(c);   /* f1 = sin, f2 = cos */
    F(0) = RS(-(F(2) * F(29) - F(2)));
    F(4) = RS(-(F(2) * F(30) - F(2)));
    F(8) = RS(-(F(2) * F(31) - F(2)));
    F(0) = RS(F(0) + F(29));
    F(4) = RS(F(4) + F(30));
    F(8) = RS(F(8) + F(31));
    F(29) = RS(F(9) * F(10));
    F(30) = RS(F(10) * F(11));
    F(31) = RS(F(11) * F(9));
    F(29) = RS(-(F(2) * F(29) - F(29)));
    F(30) = RS(-(F(2) * F(30) - F(30)));
    F(31) = RS(-(F(2) * F(31) - F(31)));
    F(3) = RS(-(F(11) * F(1) - F(29)));
    F(6) = RS(F(10) * F(1) + F(31));
    F(2) = RS(-(F(10) * F(1) - F(31)));
    F(5) = RS(F(9) * F(1) + F(30));
    F(7) = RS(-(F(9) * F(1) - F(30)));
    F(1) = RS(F(11) * F(1) + F(29));
    hle_mmul3(c);
    c->lr = c->r[7];
    F(31) = mem_rf32(sp + 8u); F(30) = mem_rf32(sp + 4u); F(29) = mem_rf32(sp);
    c->r[1] = sp + 16u;
}

void hle_mpoint(cpu_t *c)   /* 0xCBC40: (f1, f2, f3) = M * v + T */
{
    fpr_t x = F(1), y = F(2), z = F(3);
    fpr_t r0 = MADD(F(20), x, F(29)), r1 = MADD(F(21), x, F(30)), r2 = MADD(F(22), x, F(31));
    r0 = MADD(F(23), y, r0); r1 = MADD(F(24), y, r1); r2 = MADD(F(25), y, r2);
    F(1) = MADD(F(26), z, r0); F(2) = MADD(F(27), z, r1); F(3) = MADD(F(28), z, r2);
    F(4) = x; F(5) = y; F(6) = z;
}
void hle_mvector(cpu_t *c)  /* 0xCBC74: (f1, f2, f3) = M * v */
{
    fpr_t x = F(1), y = F(2), z = F(3);
    fpr_t r0 = MUL(F(20), x), r1 = MUL(F(21), x), r2 = MUL(F(22), x);
    r0 = MADD(F(23), y, r0); r1 = MADD(F(24), y, r1); r2 = MADD(F(25), y, r2);
    F(1) = MADD(F(26), z, r0); F(2) = MADD(F(27), z, r1); F(3) = MADD(F(28), z, r2);
    F(4) = x; F(5) = y; F(6) = z;
}

/* 0xD0384: the current matrix to the Real3D matrix table, entry r3 (12 words, byte-swapped, in the
   order translation, then the 3x3 by columns), through the Real3D fast path */
void hle_r3d_matrix(cpu_t *c)
{
    static const uint8_t order[12] = { 29, 30, 31, 20, 23, 26, 21, 24, 27, 22, 25, 28 };
    uint32_t w = (uint32_t)((int32_t)c->r[3] * 12) + 0x803250u;
    uint32_t dst = (((w << 2) & 0xFDFFFFFFu) | (w >> 30)) + mem_r32(c->r[13] - 32236u);
    uint8_t *r = run_w(dst, 48);   /* usually a staging buffer in RAM (DMA'd to the Real3D later) */
    if (r) {
        for (int k = 0; k < 12; k++) { union { float f; uint32_t u; } v = { (float)F(order[k]) }; RW(r + 4 * k)->w = __builtin_bswap32(v.u); }
        return;
    }
    uint32_t *q = r3d_fast_run(dst, 12);   /* the stored words are the floats' bits (bus swap undone) */
    if (q) {
        for (int k = 0; k < 12; k++) { union { float f; uint32_t u; } v = { (float)F(order[k]) }; q[k] = v.u; }
        return;
    }
    for (int k = 0; k < 12; k++) {
        union { float f; uint32_t u; } v = { (float)F(order[k]) };
        mem_w32(dst + 4 * k, __builtin_bswap32(v.u));
    }
}

/* 0xCDABC: the game's frame-tick calibration at boot. It times the Real3D frame flag against
   vblank and stores (period - flag-to-vblank time) at 0x1E0034, which every vblank loads into the
   decrementer (the game's frame tick). Here the flag flips at vblank, so the measurement races and
   the game picked a random mode (frame rate 24 or 14 for the same build). A fixed value instead. */
/* ECA_FRAME_TICK=<n> (platform.h): decrementer ticks after vblank. The Dreamcast port uses 1, the
   tick right after vblank (measured best: 25.6 game / 11.2 drawn frames a second; 0x271D0 and
   0x40000 give ~12-15 game frames a second). */
int hle_frame_tick(cpu_t *c)
{
#ifdef ECA_FRAME_TICK
    (void)c;
    mem_w32(0x1E0034, (uint32_t)(ECA_FRAME_TICK));
    return 1;
#else
    (void)c;
    return 0;   /* the game's own calibration (the host: the frame tests' reference) */
#endif
}

/* 0xB5BD8: sets the matrix-stack pointer the game keeps in r15 (r15 = 0x3A4E8C). Ghidra treats r15
   as an ordinary saved register and decompiled this as an empty function (excluded until now). */
void hle_mstack_init(cpu_t *c)
{
    c->r[15] = 0x3A4E8Cu;
}
