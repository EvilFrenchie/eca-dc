/* Runtime for decompiled functions in the hybrid build (docs/DECOMP.md, phase A): guest memory
   accessors by width, calls into recompiled code (RCALL), guest stack frames for locals whose
   address is taken (GFRAME), and the Ghidra intrinsics. */
#pragma once
#ifdef __clang__
/* The machine code rounds after every fmuls / fadds. Clang would contract a*b + c written in one
   expression into a hardware fused multiply-add (arm64, -ffp-contract=on), which rounds once:
   0xA8328 drew a different frame by attract 2400 until this. The recompiled code writes one
   instruction per statement, so it never needed this. Fused sites the machine code has are
   written with FMADD_ below. */
#pragma STDC FP_CONTRACT OFF
#endif
#include <stdint.h>
#include "cpu.h"
#include "ppc_funcs.h"
#include "names.h"   /* readable function names (decomp/names.txt, tools/names.py): macros over d_ / f_ */

extern cpu_t *g_cpu;
/* a fused multiply-add as fmadd(s) computes it, before the final rounding: the same operation clang
   makes of the recompiled code's RS(a * c + b) (one expression, contracted on the host) */
#if defined(__clang__) && !defined(__SH4__)
#define FMADD_(a, b, c) __builtin_fma((fpr_t)(a), (fpr_t)(b), (fpr_t)(c))
#elif defined(ECA_FLOAT_FPR)
/* the Dreamcast: decompiled C is built with -ffp-contract=off (GCC ignores the pragma above and
   would fuse any a*b + c into fmac, rounding once where the machine code rounds twice), so the
   fused sites say so: __builtin_fmaf is one fmac */
#define FMADD_(a, b, c) __builtin_fmaf((fpr_t)(a), (fpr_t)(b), (fpr_t)(c))
#else
#define FMADD_(a, b, c) ((fpr_t)(a) * (fpr_t)(b) + (fpr_t)(c))
#endif
#ifdef DECOMP_SWITCH   /* test builds: both versions linked, chosen at run time (ppc_switch.c) */
#define DECOMP_BRIDGE(n) b_##n
#else
#define DECOMP_BRIDGE(n) n
#endif
typedef fpr_t double_t_;   /* the game's doubles: float on the Dreamcast, as in the recompiled build */

/* Two kinds of access skip the accessor's call and checks (the address expression is evaluated
   once either way: __builtin_constant_p does not evaluate its operand).
   - A constant RAM address (~14,000 sites: the game's globals) goes straight to its page
     (unallocated pages read the zero page, as mem_r32 does; writes check the page as mem_w* do).
   - A guest stack local, sp0_ + a constant inside the function's frame (~11,000 sites: Ghidra's
     arrays and address-taken locals, 650 in 0xA4DAC alone), goes through gfp_, the frame's host
     address, which GFRAME takes once when the frame lies in one allocated page (else 0: the
     accessors, as before). */
#define KRAM_(a, al) (__builtin_constant_p(a) && (uint32_t)(a) < 0x800000u && !((uint32_t)(a) & (al)))
#define KRD32_(a) (RW(RAM_RPTR((uint32_t)(a)))->w)
#define KRD16_(a) (RW(RAM_RPTR((uint32_t)(a) & ~3u))->h[(((uint32_t)(a) ^ 2) >> 1) & 1])
#define KRD8_(a) (RW(RAM_RPTR((uint32_t)(a) & ~3u))->b[((uint32_t)(a) ^ 3) & 3])
/* functions without a guest frame see these (GFRAME's locals hide them) */
static const uint32_t sp0_ = 0;
static uint8_t *const gfp_ = 0;
enum { gfsz_ = 0 };
#define GF_ABOVE 64   /* bytes above the frame (the caller's back chain, LR word, stack arguments) */
#define KOFF_(a) ((int32_t)((uint32_t)(a) - sp0_))
/* the frame path costs ~20 bytes of code per site (15,500 sites: +220 KB, more than the RAM
   headroom), so the Dreamcast uses it only in decomp_hot.c (the profiled hot functions, built with
   -DECA_FRAME_PTR); the host build uses it everywhere, so the frame tests cover it */
#if (defined(ECA_FRAME_PTR) || !defined(__sh__)) && !defined(ECA_STACK_POISON)
#define ECA_FRAME_PTR_ON 1
#define KSTK_(a, al) (__builtin_constant_p(KOFF_(a)) && KOFF_(a) >= -(int32_t)gfsz_ && KOFF_(a) < GF_ABOVE && \
                      !(KOFF_(a) & (al)))
#else
#define KSTK_(a, al) 0
#endif
#define SRD32_(a) (RW(gfp_ + KOFF_(a))->w)
#define SRD16_(a) (RW(gfp_ + (KOFF_(a) & ~3))->h[((KOFF_(a) ^ 2) >> 1) & 1])
#define SRD8_(a) (RW(gfp_ + (KOFF_(a) & ~3))->b[(KOFF_(a) ^ 3) & 3])
#define RD8(a) ((uint8_t)(KRAM_(a, 0) ? KRD8_(a) : KSTK_(a, 0) ? (gfp_ ? SRD8_(a) : mem_r8(a)) : mem_r8(a)))
#define RD8S(a) ((int8_t)RD8(a))
#define RD16(a) ((uint16_t)(KRAM_(a, 1) ? KRD16_(a) : KSTK_(a, 1) ? (gfp_ ? SRD16_(a) : mem_r16(a)) : mem_r16(a)))
#define RD16S(a) ((int16_t)RD16(a))
#define RD32(a) (KRAM_(a, 3) ? KRD32_(a) : KSTK_(a, 3) ? (gfp_ ? SRD32_(a) : mem_r32(a)) : mem_r32(a))
#define RD32S(a) ((int32_t)RD32(a))   /* a signed 32-bit read: comparisons with 0 keep their meaning */
#define RD64(a) (((uint64_t)mem_r32(a) << 32) | mem_r32((a) + 4))
#define RDF32(a) (KRAM_(a, 3) ? BITS2F(KRD32_(a)) : KSTK_(a, 3) ? (gfp_ ? BITS2F(SRD32_(a)) : mem_rf32(a)) : mem_rf32(a))
#define RDF64(a) ((double_t_)mem_rf64(a))
/* writes to a constant RAM address: the page check inline, as mem_w* makes it. ~3.5% more code
   than the call, so the Dreamcast inlines them in decomp_hot.c only (as the frame path) */
#ifdef ECA_FRAME_PTR_ON
#define KRAMW_(a, al) KRAM_(a, al)
#else
#define KRAMW_(a, al) 0
#endif
static inline __attribute__((always_inline)) void kwr32_(uint32_t a, uint32_t v)
{
    uint8_t *p = RAM_WPAGE(a);
    if (__builtin_expect(p != 0, 1)) RW(p + (a & 0xFFFFu))->w = v;
    else mem_w32_slow(a, v);
}
static inline __attribute__((always_inline)) void kwr16_(uint32_t a, uint16_t v)
{
    uint8_t *p = RAM_WPAGE(a);
    if (__builtin_expect(p != 0, 1)) RW(p + (a & 0xFFFCu))->h[((a ^ 2) >> 1) & 1] = v;
    else mem_w16_slow(a, v);
}
static inline __attribute__((always_inline)) void kwr8_(uint32_t a, uint8_t v)
{
    uint8_t *p = RAM_WPAGE(a);
    if (__builtin_expect(p != 0, 1)) RW(p + (a & 0xFFFCu))->b[(a ^ 3) & 3] = v;
    else mem_w8_slow(a, v);
}
/* writes to the frame (p = gfp_, o = the offset from sp0_, a = the guest address) */
static inline __attribute__((always_inline)) void swr32_(uint8_t *p, int32_t o, uint32_t a, uint32_t v)
{
    if (__builtin_expect(p != 0, 1)) RW(p + o)->w = v;
    else mem_w32(a, v);
}
static inline __attribute__((always_inline)) void swr16_(uint8_t *p, int32_t o, uint32_t a, uint16_t v)
{
    if (__builtin_expect(p != 0, 1)) RW(p + (o & ~3))->h[((o ^ 2) >> 1) & 1] = v;
    else mem_w16(a, v);
}
static inline __attribute__((always_inline)) void swr8_(uint8_t *p, int32_t o, uint32_t a, uint8_t v)
{
    if (__builtin_expect(p != 0, 1)) RW(p + (o & ~3))->b[(o ^ 3) & 3] = v;
    else mem_w8(a, v);
}
#define WR8(a, v) (KRAMW_(a, 0) ? kwr8_((uint32_t)(a), (uint8_t)(v)) : KSTK_(a, 0) ? swr8_(gfp_, KOFF_(a), (uint32_t)(a), (uint8_t)(v)) : \
                   mem_w8(a, (uint8_t)(v)))
#define WR16(a, v) (KRAMW_(a, 1) ? kwr16_((uint32_t)(a), (uint16_t)(v)) : KSTK_(a, 1) ? swr16_(gfp_, KOFF_(a), (uint32_t)(a), (uint16_t)(v)) : \
                    mem_w16(a, (uint16_t)(v)))
#define WR32(a, v) (KRAMW_(a, 3) ? kwr32_((uint32_t)(a), (uint32_t)(v)) : KSTK_(a, 3) ? swr32_(gfp_, KOFF_(a), (uint32_t)(a), (uint32_t)(v)) : \
                    mem_w32(a, (uint32_t)(v)))
#define WR64(a, v) do { uint64_t v_ = (uint64_t)(v); uint32_t a_ = (a); mem_w32(a_, (uint32_t)(v_ >> 32)); mem_w32(a_ + 4, (uint32_t)v_); } while (0)
#define WRF32(a, v) (KRAMW_(a, 3) ? kwr32_((uint32_t)(a), F2BITS((float)(v))) : \
                     KSTK_(a, 3) ? swr32_(gfp_, KOFF_(a), (uint32_t)(a), F2BITS((float)(v))) : mem_wf32(a, (float)(v)))
#define WRF64(a, v) mem_wf64(a, (fpr_t)(v))
/* a read cursor for loops that walk a table (hand-written functions): the 4 KB ROM block or RAM
   window of the last word read, as a host pointer, so the next reads in it skip the accessor and the
   ROM block lookup. Valid while no ROM block was evicted and the CROM bank is the same; otherwise
   (and for MMIO, unaligned words, unallocated RAM) the reads go through mem_r32 as before. */
extern uint32_t g_rom_evictions, g_crom_bank;
#define RCUR_INIT { 0u, 0u, 0xFFFFFFFFu, 0 }
static inline __attribute__((always_inline)) uint32_t RCUR32(rcur_t *c, uint32_t a)
{
    if (__builtin_expect(a - c->base < 0x1000u && !(a & 3u) && c->gen == g_rom_evictions && c->bank == g_crom_bank, 1))
        return c->p[(a - c->base) >> 2];
    if (!(a & 3u) && rcur_fill(c, a))
        return c->p[(a - c->base) >> 2];
    return mem_r32(a);
}

/* reads through a pointer variable's page cursor (decomp2c cursor pass): same page, a plain load */
#define PCUR_INIT { 0xFFFFFFFFu, 0 }
static inline __attribute__((always_inline)) uint32_t PCUR32(pcur_t *c, uint32_t a)
{
    if (__builtin_expect((a >> 16) == c->page && !(a & 3u), 1))
        return RW(c->p + (a & 0xFFFFu))->w;
    return pcur_fill32(c, a);
}
#define PCUR32S(c, a) ((int32_t)PCUR32(c, a))
#define PCURF32(c, a) BITS2F(PCUR32(c, a))

#define RMW8(a, op, v) ({ uint32_t a_ = (a); uint8_t r_ = (uint8_t)(RD8(a_) op (v)); WR8(a_, r_); r_; })
#define RMW16(a, op, v) ({ uint32_t a_ = (a); uint16_t r_ = (uint16_t)(RD16(a_) op (v)); WR16(a_, r_); r_; })
#define RMW32(a, op, v) ({ uint32_t a_ = (a); uint32_t r_ = (uint32_t)(RD32(a_) op (v)); WR32(a_, r_); r_; })
#define RMWF32(a, op, v) ({ uint32_t a_ = (a); float r_ = RDF32(a_) op (v); WRF32(a_, r_); r_; })
#define INCDEC_8(a, d, post) ({ uint32_t a_ = (a); uint8_t o_ = RD8(a_); WR8(a_, o_ + (d)); (post) ? o_ : (uint8_t)(o_ + (d)); })
#define INCDEC_8S(a, d, post) INCDEC_8(a, d, post)
#define INCDEC_16(a, d, post) ({ uint32_t a_ = (a); uint16_t o_ = RD16(a_); WR16(a_, o_ + (d)); (post) ? o_ : (uint16_t)(o_ + (d)); })
#define INCDEC_16S(a, d, post) INCDEC_16(a, d, post)
#define INCDEC_32(a, d, post) ({ uint32_t a_ = (a); uint32_t o_ = RD32(a_); WR32(a_, o_ + (d)); (post) ? o_ : o_ + (d); })

/* guest stack frame for locals that live in memory: reserved for the function's lifetime */
static inline __attribute__((always_inline)) uint32_t gframe_push(uint32_t size) { uint32_t sp = g_cpu->r[1]; g_cpu->r[1] = sp - size; return sp; }
static inline void gframe_pop(uint32_t *sp) { g_cpu->r[1] = *sp; }
/* the frame's host address when [sp0_ - size, sp0_ + GF_ABOVE) lies in one allocated RAM page */
static inline uint8_t *gframe_ptr(uint32_t sp, uint32_t size)
{
    uint32_t lo = sp - size, hi = sp + (GF_ABOVE - 1);
    if (hi < 0x800000u && lo <= sp && !(sp & 3u) && (lo >> 16) == (hi >> 16)) {
        uint8_t *p = RAM_WPAGE(lo);
        if (p) return p + (sp & 0xFFFFu);
    }
    return 0;
}
#ifdef ECA_FRAME_PTR_ON
#define GFRAME(size) uint32_t gfsave_ __attribute__((cleanup(gframe_pop))) = gframe_push(size); \
    const uint32_t sp0_ = gfsave_; uint8_t *const gfp_ = gframe_ptr(sp0_, (size)); enum { gfsz_ = (size) }
#else
#define GFRAME(size) uint32_t gfsave_ __attribute__((cleanup(gframe_pop))) = gframe_push(size); \
    const uint32_t sp0_ = gfsave_
#endif
/* base pointers (decomp2c's base binding): a parameter the function never assigns, accessed at
   constant offsets [lo, hi) from it, is resolved once at entry to a host pointer when that range
   lies in allocated RAM that is contiguous on the host (one page, or one of the pre-allocated
   blocks) and the parameter is word-aligned; each access is then a plain load or store, else the
   accessor as before. Pages never move once allocated, and a page still unallocated at entry
   (the zero page) keeps the accessor for the whole call. */
static __attribute__((noinline)) uint8_t *gbase_ptr_slow(uint32_t a, int32_t lo, int32_t hi)
{
    uint32_t l = a + (uint32_t)lo, h = a + (uint32_t)hi - 1u;
    if (!(a & 3u) && h < 0x800000u && l <= h) {
        uint8_t *pl = RAM_WPAGE(l);
        if (pl && ((l >> 16) == (h >> 16) || RAM_WPAGE(h) == pl + ((h & ~0xFFFFu) - (l & ~0xFFFFu))))
            return pl + (int32_t)(a - (l & ~0xFFFFu));   /* signed: a may lie in the page below l */
    }
    return 0;
}
/* the usual case inline (the whole range in one allocated page: one table load), else the above */
static inline __attribute__((always_inline)) uint8_t *gbase_ptr(uint32_t a, int32_t lo, int32_t hi)
{
#ifdef ECA_GBASE_OLD   /* the earlier out-of-line call only (comparison builds) */
    return gbase_ptr_slow(a, lo, hi);
#endif
    uint32_t l = a + (uint32_t)lo, h = a + (uint32_t)hi - 1u;
    if (__builtin_expect(!(a & 3u) && h < 0x800000u && l <= h && (l >> 16) == (h >> 16), 1)) {
        uint8_t *pl = RAM_WPAGE(l);
        if (__builtin_expect(pl != 0, 1)) return pl + (int32_t)(a - (l & ~0xFFFFu));
    }
    return gbase_ptr_slow(a, lo, hi);
}
#ifdef ECA_FRAME_PTR_ON
/* the fallbacks out of line (one cold copy each, not the inline accessor at every site) */
static __attribute__((noinline, cold)) uint32_t bb_r32(uint32_t a) { return mem_r32(a); }
static __attribute__((noinline, cold)) uint16_t bb_r16(uint32_t a) { return mem_r16(a); }
static __attribute__((noinline, cold)) uint8_t bb_r8(uint32_t a) { return mem_r8(a); }
static __attribute__((noinline, cold)) float bb_rf32(uint32_t a) { return mem_rf32(a); }
static __attribute__((noinline, cold)) void bb_w32(uint32_t a, uint32_t v) { mem_w32(a, v); }
static __attribute__((noinline, cold)) void bb_w16(uint32_t a, uint16_t v) { mem_w16(a, v); }
static __attribute__((noinline, cold)) void bb_w8(uint32_t a, uint8_t v) { mem_w8(a, v); }
static __attribute__((noinline, cold)) void bb_wf32(uint32_t a, float v) { mem_wf32(a, v); }
#define GBASE(v, lo, hi) uint8_t *const bp_##v = gbase_ptr((uint32_t)(v), (lo), (hi))
#define BRD32(bp, o, a) ((bp) ? RW((bp) + (o))->w : bb_r32((uint32_t)(a)))
#define BRD32S(bp, o, a) ((int32_t)BRD32(bp, o, a))
#define BRDF32(bp, o, a) ((bp) ? BITS2F(RW((bp) + (o))->w) : bb_rf32((uint32_t)(a)))
#define BRD16(bp, o, a) ((bp) ? RW((bp) + ((o) & ~3))->h[(((o) ^ 2) >> 1) & 1] : bb_r16((uint32_t)(a)))
#define BRD16S(bp, o, a) ((int16_t)BRD16(bp, o, a))
#define BRD8(bp, o, a) ((bp) ? RW((bp) + ((o) & ~3))->b[((o) ^ 3) & 3] : bb_r8((uint32_t)(a)))
#define BRD8S(bp, o, a) ((int8_t)BRD8(bp, o, a))
#define BWR32(bp, o, a, v) ((bp) ? (void)(RW((bp) + (o))->w = (uint32_t)(v)) : bb_w32((uint32_t)(a), (uint32_t)(v)))
#define BWRF32(bp, o, a, v) ((bp) ? (void)(RW((bp) + (o))->w = F2BITS((float)(v))) : bb_wf32((uint32_t)(a), (float)(v)))
#define BWR16(bp, o, a, v) ((bp) ? (void)(RW((bp) + ((o) & ~3))->h[(((o) ^ 2) >> 1) & 1] = (uint16_t)(v)) : bb_w16((uint32_t)(a), (uint16_t)(v)))
#define BWR8(bp, o, a, v) ((bp) ? (void)(RW((bp) + ((o) & ~3))->b[((o) ^ 3) & 3] = (uint8_t)(v)) : bb_w8((uint32_t)(a), (uint8_t)(v)))
#else   /* -Os files: the accessors (the extra code would not fit) */
#define GBASE(v, lo, hi) enum { bp_##v##_unused_ = 0 }
#define BRD32(bp, o, a) RD32(a)
#define BRD32S(bp, o, a) RD32S(a)
#define BRDF32(bp, o, a) RDF32(a)
#define BRD16(bp, o, a) RD16(a)
#define BRD16S(bp, o, a) RD16S(a)
#define BRD8(bp, o, a) RD8(a)
#define BRD8S(bp, o, a) RD8S(a)
#define BWR32(bp, o, a, v) WR32(a, v)
#define BWRF32(bp, o, a, v) WRF32(a, v)
#define BWR16(bp, o, a, v) WR16(a, v)
#define BWR8(bp, o, a, v) WR8(a, v)
#endif
/* the prologue's saves (back chain, LR, a run of GPRs, a run of FPRs) in one call (rt.c): one page
   check for the whole frame instead of an accessor call per word, and less code.
   g / f: first register << 24 | count << 16 | offset from the new r1; lr: 1 when LR is saved at
   size + 4 (in the caller's frame) */
void gsave_frame(uint32_t sp, uint32_t size_lr, uint32_t g, uint32_t f);
#ifdef ECA_GSAVE
#define GSAVE_FRAME(size, lr, g, f) gsave_frame(sp0_ - (size), (size) | ((lr) ? 0x80000000u : 0u), g, f)
#elif defined(ECA_STACK_POISON)
/* host diagnosis: the save slots get a marker (0xDEADBEEF) instead of the registers, and a read of the
   marker from the stack is logged (cpu.h stack_poison_hit): code that reads a save slot the arcade
   filled and this build leaves stale */
void gsave_poison(uint32_t sp, uint32_t size_lr, uint32_t g, uint32_t f, uint32_t fn);
#define GSAVE_FRAME(size, lr, g, f) gsave_poison(sp0_ - (size), (size) | ((lr) ? 0x80000000u : 0u), g, f, DFUNC_)
#else
/* Not made by default: nothing reads them. The decompiled function restores no register from
   its frame (its registers are C locals), and the recompiled code it calls only reads its own
   frames, below this one. Without the saves the frame tests stay byte-identical (attract 1200,
   2400, 3900, play 6000), and the game code runs ~9% faster on the Dreamcast. -DECA_GSAVE puts
   them back (diagnosis of a stale stack read). */
#define GSAVE_FRAME(size, lr, g, f) ((void)0)
#endif

/* call into recompiled code: arguments already in registers */
void decomp_unwind(void);
/* a non-local return unwinding through: leave this function (DUNW_RET, set per function), unless it
   targets this frame's own call (DRET_, the return address its callees get: a callee that returned
   through lr_jump, e.g. via a shared epilogue that is a function of its own); the
   recompiled frame it targets continues there */
#define RCALL(setup, result) ({ setup if (__builtin_expect(g_unwind != 0, 0)) { \
        if (g_unwind == (uint32_t)DRET_) g_unwind = 0; else DUNW_RET; } result; })
/* a direct C call into another decompiled function (decomp2c: only where no register outside the
   C arguments and result matters). LR as the bridge would set it (a callee's callees may save it);
   a non-local return passing through leaves this function as after RCALL */
#define DUNW_CHECK_() do { if (__builtin_expect(g_unwind != 0, 0)) { \
        if (g_unwind == (uint32_t)DRET_) g_unwind = 0; else DUNW_RET; } } while (0)
/* the result also where the bridge leaves it (r3 / f1): code further up may read it after a function
   whose draft returns nothing (its last callee's result passed on in the register) */
#define DSET_(v_) _Generic((v_), float: (void)(g_cpu->f[1] = (fpr_t)(v_)), double: (void)(g_cpu->f[1] = (fpr_t)(v_)), \
        int64_t: (void)0, uint64_t: (void)0, default: (void)(g_cpu->r[3] = (uint32_t)(v_)))
/* LR before a direct call: only the prologue saves read it (-DECA_GSAVE); no direct-call target reads
   it on entry (decomp2c leaves those on the bridge) and every other call sets its own */
#ifdef ECA_GSAVE
#define DCALL_LR_ g_cpu->lr = DRET_;
#else
#define DCALL_LR_
#endif
#define DCALL(x) ({ DCALL_LR_ __auto_type dcr_ = (x); DSET_(dcr_); DUNW_CHECK_(); dcr_; })
#define DCALLV(x) ({ DCALL_LR_ (x); DUNW_CHECK_(); })
/* the same with the arguments also in the callee's registers (setup: temporaries, then the stores) */
#define DCALLR(setup, x) ({ setup DCALL_LR_ __auto_type dcr_ = (x); DSET_(dcr_); DUNW_CHECK_(); dcr_; })
#define DCALLVR(setup, x) ({ setup DCALL_LR_ (x); DUNW_CHECK_(); })

/* Ghidra intrinsics */
#define CONCAT44(h, l) (((uint64_t)(uint32_t)(h) << 32) | (uint32_t)(l))
#define CONCAT22(h, l) ((((uint32_t)(h) & 0xFFFFu) << 16) | ((uint32_t)(l) & 0xFFFFu))
#define CONCAT11(h, l) ((((uint32_t)(h) & 0xFFu) << 8) | ((uint32_t)(l) & 0xFFu))
#define CONCAT31(h, l) ((((uint32_t)(h)) << 8) | ((uint32_t)(l) & 0xFFu))
#define CONCAT13(h, l) ((((uint32_t)(h) & 0xFFu) << 24) | ((uint32_t)(l) & 0xFFFFFFu))
#define CONCAT12(h, l) ((((uint32_t)(h) & 0xFFu) << 16) | ((uint32_t)(l) & 0xFFFFu))
#define CONCAT21(h, l) ((((uint32_t)(h) & 0xFFFFu) << 8) | ((uint32_t)(l) & 0xFFu))
#define CARRY4(a, b) ((uint32_t)(a) + (uint32_t)(b) < (uint32_t)(a))
#define SCARRY4(a, b) ((((int32_t)(a) + (int32_t)(b)) < (int32_t)(a)) != ((int32_t)(b) < 0))
#define SBORROW4(a, b) ((((int32_t)(a) - (int32_t)(b)) < (int32_t)(a)) != ((int32_t)(b) > 0))
#define ZEXT48(x) ((uint64_t)(uint32_t)(x))
#define SEXT48(x) ((int64_t)(int32_t)(x))
#define SUB84(x, k) ((uint32_t)((uint64_t)(x) >> (8 * (k))))
#define SUB42(x, k) ((uint16_t)((uint32_t)(x) >> (8 * (k))))
#define SUB41(x, k) ((uint8_t)((uint32_t)(x) >> (8 * (k))))
#define SUB21(x, k) ((uint8_t)((uint32_t)(x) >> (8 * (k))))

/* 64 bits as a double, as mem_rf64 reads them (the int -> float trick keeps its exact result in
   single precision: 0x43300000:x reads as the signed integer x ^ 0x80000000, the bias as 0) */
static inline float BITS2F(uint32_t v)   /* 32 bits as a float (Ghidra's cast of an undefined4) */
{
    union { uint32_t u; float f; } x = { v };
    return x.f;
}
static inline uint32_t F2BITS(float v)   /* a float's bits (a float argument in an integer register) */
{
    union { float f; uint32_t u; } x = { v };
    return x.u;
}
static inline uint64_t D2BITS(double v)   /* a double's bits */
{
    union { double d; uint64_t u; } x = { v };
    return x.u;
}
static inline __attribute__((always_inline)) double_t_ BITS2D(uint64_t v)
{
#ifdef ECA_FLOAT_FPR
    if ((uint32_t)(v >> 32) == 0x43300000u)
        return (float)(int32_t)((uint32_t)v ^ 0x80000000u);
#endif
    union { uint64_t u; double d; } x = { v };
    return (double_t_)x.d;
}

/* integer division as the PowerPC does it (decomp2c emits these for / and %): a zero divisor gives
   a quotient of 0 and a remainder of the dividend, where C is undefined (the SH-4 faults) */
#define IDIV(a, b) ({ __typeof__((a) / (b)) n_ = (a), d_ = (b); d_ ? n_ / d_ : (__typeof__(n_))0; })
#define IMOD(a, b) ({ __typeof__((a) % (b)) n_ = (a), d_ = (b); d_ ? n_ % d_ : n_; })

/* interrupts arrive at loop iterations, as in the recompiled code (g_where: the function) */
#ifdef ECA_POLL_TIMER   /* the platform raises g_irq_line now and then (rt.c irq_deliver recomputes it) */
#define POLL_DUE_() __builtin_expect(g_irq_line, 0)
#else
#define POLL_DUE_() (__builtin_expect(g_irq_line, 0) || ((++g_poll & 0xFFF) == 0))
#endif
#define DPOLL() do { if (POLL_DUE_()) { \
        g_where = DFUNC_; irq_deliver(g_cpu); if (__builtin_expect(g_unwind != 0, 0)) DUNW_RET; } } while (0)

/* float -> integer as fctiwz: truncate toward zero, saturate to the int32 range */
static inline __attribute__((always_inline)) int32_t F2I(double_t_ x)
{
#ifdef ECA_FLOAT_FPR   /* float constants: a double compare switches the SH-4's precision mode twice
                          (no float lies between 2147483520 and 2147483648, so the result is the same) */
    return x >= 2147483648.0f ? 0x7FFFFFFF : x <= -2147483648.0f ? (int32_t)0x80000000 : (int32_t)x;
#else
    return x >= 2147483647.0 ? 0x7FFFFFFF : x <= -2147483648.0 ? (int32_t)0x80000000 : (int32_t)x;
#endif
}
