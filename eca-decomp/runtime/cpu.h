/* eca-decomp runtime: CPU state and helpers used by the recompiled PowerPC code (tools/ppc2c.py).
 *
 * Memory model: main RAM (8 MB) and the CROM images are stored as native 32-bit words, so an
 * aligned 32-bit access is a plain load; bytes live at addr ^ 3 and halfwords at addr ^ 2 (on a
 * little-endian host: SH-4 and x86/ARM Macs). Everything else is MMIO, handled in rt.c.
 */
#pragma once
#include <math.h>
#include <stdint.h>

/* Float registers: double on the host (reference); float on the Dreamcast (ECA_FLOAT_FPR), where
   single precision is the SH-4's fast mode. Integer conversions stay exact in float mode: see
   mem_rf64 (int -> float trick) and fctiwz (integer bits kept in the float's bit pattern). */
/* fmadd / fmsub (and the negated forms): one rounding. Clang contracts a * c + b written in one
   expression (the host reference); GCC (the Dreamcast) is told which ones with an explicit fma,
   since everything is built with -ffp-contract=off there: GCC's default would also fuse products
   the machine code rounds separately, and could pick a different product to fuse. */
#if defined(__clang__)
#define FMA3(a, c, b) ((a) * (c) + (b))
#elif defined(ECA_FLOAT_FPR)
#define FMA3(a, c, b) __builtin_fmaf((a), (c), (b))
#else
#define FMA3(a, c, b) __builtin_fma((a), (c), (b))
#endif
#ifdef ECA_FLOAT_FPR
typedef float fpr_t;
#define RS(e) ((float)(e))          /* single-precision rounding */
#define FABS(x) __builtin_fabsf(x)
#ifdef __sh__   /* the FPU's fsqrt (exact): -Os code called newlib's bit-by-bit sqrtf with errno */
static inline float FSQRT(float x) { __asm__("fsqrt %0" : "+f"(x)); return x; }
#else
#define FSQRT(x) __builtin_sqrtf(x)
#endif
#define FONE 1.0f
#else
typedef double fpr_t;
#define RS(e) ((double)(float)(e))
#define FABS(x) fabs(x)
#define FSQRT(x) sqrt(x)
#define FONE 1.0
#endif

typedef struct cpu {
    uint32_t r[32];
    fpr_t f[32];
    uint32_t cr, lr, ctr;
    uint32_t ca, so;
    uint32_t msr, srr0, srr1, dec;
    uint32_t sprg[4];
    uint32_t crf[8];   /* v2: CR fields (4 bits each: LT GT EQ SO), cr0 first */
} cpu_t;

typedef void (*ppc_func_t)(cpu_t *c);
typedef struct {
    uint32_t addr;
    ppc_func_t fn;
} ppc_func_entry_t;
extern const ppc_func_entry_t ppc_func_table[];
extern const unsigned ppc_func_count;

/* RAM words are accessed only through this union (all widths through the same type, so mixed
   accesses stay ordered). Under strict aliasing the compiler can then tell RAM stores apart from
   the CPU register file and keep guest registers in host registers across them. */
typedef union { uint32_t w; uint16_t h[2]; uint8_t b[4]; } ramw_t;
#define RW(p) ((ramw_t *)(p))

/* ---- memory
 * Host: g_ram is a flat 8 MB block. Dreamcast (ECA_PAGED): RAM is 128 pages of 64 KB allocated on
 * first write (the attract loop touches 46); unallocated pages read from a shared zero page.
 * RAM_PTR(a) gives the word-native byte address for RAM offset a (a < 8 MB). */
extern uint8_t *g_ram;            /* host: 8 MB, word-native */
#ifdef ECA_PAGED
extern uint8_t *g_ram_pages[128];
uint8_t *ram_page_alloc(uint32_t page);
#ifdef ECA_COUNT_MEM   /* translated accesses (status line "memacc") */
extern uint32_t g_memacc_r, g_memacc_w;
#define RAM_RPTR(a) (g_memacc_r++, g_ram_pages[(a) >> 16] + ((a) & 0xFFFF))
#else
#define RAM_RPTR(a) (g_ram_pages[(a) >> 16] + ((a) & 0xFFFF))
#endif
extern uint8_t g_zero_page[];
/* writing zero into a page that was never written changes nothing: keep it unallocated (the game
   clears large areas at boot) */
#define RAM_ZERO_SKIP(a, v) do { if ((v) == 0 && g_ram_pages[(a) >> 16] == g_zero_page) return; } while (0)
#define RAM_ZERO_SKIP_V(a, v) RAM_ZERO_SKIP(a, v)
static inline uint8_t *RAM_WPTR(uint32_t a)
{
    uint8_t *p = g_ram_pages[a >> 16];
    if (__builtin_expect(p == g_zero_page, 0))
        p = ram_page_alloc(a >> 16);
    return p + (a & 0xFFFF);
}
#else
#define RAM_RPTR(a) (g_ram + (a))
#define RAM_WPTR(a) (g_ram + (a))
#define RAM_ZERO_SKIP(a, v) ((void)0)
#define RAM_ZERO_SKIP_V(a, v) ((void)0)
#endif
extern volatile int g_irq_line;   /* set when an enabled IRQ is pending */

uint32_t mmio_r32(uint32_t a);
uint16_t mmio_r16(uint32_t a);
uint8_t mmio_r8(uint32_t a);
void mmio_w32(uint32_t a, uint32_t v);
void mmio_w16(uint32_t a, uint16_t v);
void mmio_w8(uint32_t a, uint8_t v);
uint32_t rom_r32(uint32_t a);

#define RAM_MASK 0x7FFFFFu

/* slow paths (rt.c): unaligned, ROM, MMIO, page allocation */
uint32_t mem_r32_slow(uint32_t a);
uint16_t mem_r16_slow(uint32_t a);
uint8_t mem_r8_slow(uint32_t a);
void mem_w32_slow(uint32_t a, uint32_t v);
void mem_w16_slow(uint32_t a, uint16_t v);
void mem_w8_slow(uint32_t a, uint8_t v);

#ifdef ECA_HOT   /* ppc_hot.c: the profiled hot functions, built for speed */
#define ECA_INLINE static inline __attribute__((always_inline))
#else            /* everything else: forcing these inline grows the SH-4 code by 2.5 MB at -Os */
#define ECA_INLINE static inline
#endif
#ifdef ECA_PAGED
/* page pointer for a write, or 0 when the page is not allocated yet (slow path allocates) */
#ifdef ECA_COUNT_MEM
#define RAM_WPAGE(a) (g_memacc_w++, g_ram_pages[(a) >> 16] == g_zero_page ? (uint8_t *)0 : g_ram_pages[(a) >> 16])
#else
#define RAM_WPAGE(a) (g_ram_pages[(a) >> 16] == g_zero_page ? (uint8_t *)0 : g_ram_pages[(a) >> 16])
#endif
#else
#define RAM_WPAGE(a) (g_ram + ((a) & ~0xFFFFu))
#endif

#ifdef ECA_STACK_POISON
void stack_poison_hit(uint32_t a, void *ret, void *ret2);
#define POISON_CHECK_(a) do { if ((a) < 0x800000u && RW(RAM_RPTR((a) & ~3u))->w == 0xDEADBEEFu) \
        stack_poison_hit(a, ({ __label__ here_; here_: &&here_; }), __builtin_return_address(0)); } while (0)
#else
#define POISON_CHECK_(a) ((void)0)
#endif
ECA_INLINE uint32_t mem_r32(uint32_t a)
{
    POISON_CHECK_(a);
    if (__builtin_expect(a < 0x800000u && !(a & 3), 1))
        return RW(RAM_RPTR(a))->w;
    return mem_r32_slow(a);
}
ECA_INLINE uint16_t mem_r16(uint32_t a)
{
    POISON_CHECK_(a);
    if (__builtin_expect(a < 0x800000u && !(a & 1), 1))
        return RW(RAM_RPTR(a & ~3u))->h[((a ^ 2) >> 1) & 1];
    return mem_r16_slow(a);
}
ECA_INLINE uint8_t mem_r8(uint32_t a)
{
    POISON_CHECK_(a);
    if (__builtin_expect(a < 0x800000u, 1))
        return RW(RAM_RPTR(a & ~3u))->b[(a ^ 3) & 3];
    return mem_r8_slow(a);
}
ECA_INLINE void mem_w32(uint32_t a, uint32_t v)
{
    uint8_t *p;
    if (__builtin_expect(a < 0x800000u && !(a & 3) && (p = RAM_WPAGE(a)) != 0, 1)) {
        RW(p + (a & 0xFFFF))->w = v;
        return;
    }
    mem_w32_slow(a, v);
}
ECA_INLINE void mem_w16(uint32_t a, uint16_t v)
{
    uint8_t *p;
    if (__builtin_expect(a < 0x800000u && !(a & 1) && (p = RAM_WPAGE(a)) != 0, 1)) {
        RW(p + (a & 0xFFFC))->h[((a ^ 2) >> 1) & 1] = v;
        return;
    }
    mem_w16_slow(a, v);
}
ECA_INLINE void mem_w8(uint32_t a, uint8_t v)
{
    uint8_t *p;
    if (__builtin_expect(a < 0x800000u && (p = RAM_WPAGE(a)) != 0, 1)) {
        RW(p + (a & 0xFFFC))->b[(a ^ 3) & 3] = v;
        return;
    }
    mem_w8_slow(a, v);
}
/* read cursor (decomp_rt.h RCUR32; filled by rt.c) */
typedef struct { uint32_t base, gen, bank; const uint32_t *p; } rcur_t;
int rcur_fill(rcur_t *c, uint32_t a);
/* RAM page cursor (decomp2c's cursor pass, decomp_rt.h PCUR*): the host address of the last 64 KB
   guest RAM page a pointer variable read from. Allocated pages never move or go away, so a filled
   cursor stays valid; ROM, MMIO and unallocated pages are read through the accessors every time. */
typedef struct { uint32_t page; const uint8_t *p; } pcur_t;   /* page: a >> 16 (0xFFFFFFFF: empty) */
uint32_t pcur_fill32(pcur_t *c, uint32_t a);
static inline float mem_rf32(uint32_t a)
{
    union { uint32_t u; float f; } x = { mem_r32(a) };
    return x.f;
}
/* 64-bit accesses (lfd / stfd: mostly the stack frames' saved FPRs): one page check for both
   words when they are aligned and in one RAM page */
#define RAM_PAIR_OK(a) ((a) < 0x800000u && !((a) & 3) && ((a) & 0xFFFFu) <= 0xFFF8u)
#ifdef ECA_FLOAT_FPR
static inline float mem_rf64(uint32_t a)
{
    uint32_t hi, lo;
    if (__builtin_expect(RAM_PAIR_OK(a), 1)) {
        const uint8_t *p = RAM_RPTR(a);
        hi = RW(p)->w;
        lo = RW(p + 4)->w;
    } else {
        hi = mem_r32(a);
        lo = mem_r32(a + 4);
    }
    /* GCC's int -> float conversion loads 0x43300000:(x ^ 0x80000000) and subtracts the magic
       0x43300000:80000000 (2^52 + 2^31). Doubles with that high word load as the signed integer
       they encode, the magic as 0: the subtraction then gives x exactly, in single precision. */
    if (hi == 0x43300000u)
        return (float)(int32_t)(lo ^ 0x80000000u);
    union { uint64_t u; double d; } x = { ((uint64_t)hi << 32) | lo };
    return (float)x.d;
}
#else
static inline double mem_rf64(uint32_t a)
{
    union { uint64_t u; double d; } x = { ((uint64_t)mem_r32(a) << 32) | mem_r32(a + 4) };
    return x.d;
}
#endif
static inline void mem_wf32(uint32_t a, float f)
{
    union { float f; uint32_t u; } x = { f };
    mem_w32(a, x.u);
}
static inline void mem_wf64(uint32_t a, double d)
{
    union { double d; uint64_t u; } x = { d };
    uint8_t *p;
    if (__builtin_expect(RAM_PAIR_OK(a) && (p = RAM_WPAGE(a)) != 0, 1)) {
        RW(p + (a & 0xFFFF))->w = (uint32_t)(x.u >> 32);
        RW(p + (a & 0xFFFF) + 4)->w = (uint32_t)x.u;
        return;
    }
    mem_w32(a, (uint32_t)(x.u >> 32));
    mem_w32(a + 4, (uint32_t)x.u);
}

/* an FPR as the double its stfd stores (hi, lo words), and back (lfd): on the Dreamcast (float
   FPRs) from the bits, with no FPU precision switches. Saving: exact for normal numbers, zeros and
   infinities; denormals become zero and NaNs keep their payload (only stale stack reads see
   these). Loading: a double that is exactly a float converts by its bits; others as mem_rf64. */
static inline __attribute__((always_inline)) void rt_fpr_bits(fpr_t v, uint32_t *d)
{
#ifdef ECA_FLOAT_FPR
    union { float f; uint32_t u; } x = { v };
    uint32_t e = (x.u >> 23) & 0xFFu, sign = x.u & 0x80000000u, m = x.u & 0x7FFFFFu;
    if (e == 0) { d[0] = sign; d[1] = 0; }
    else { d[0] = sign | ((e == 0xFFu ? 0x7FFu : e + 896u) << 20) | (m >> 3); d[1] = m << 29; }
#else
    union { double d; uint64_t u; } x = { (double)v };   /* as mem_wf64 */
    d[0] = (uint32_t)(x.u >> 32);
    d[1] = (uint32_t)x.u;
#endif
}
static inline __attribute__((always_inline)) fpr_t rt_fpr_from_bits(const uint32_t *d)
{
    uint32_t hi = d[0], lo = d[1];
#ifdef ECA_FLOAT_FPR
    uint32_t e = (hi >> 20) & 0x7FFu;
    if (e - 897u < 254u && !(lo & 0x1FFFFFFFu)) {
        union { uint32_t u; float f; } x = { (hi & 0x80000000u) | ((e - 896u) << 23) | ((hi & 0xFFFFFu) << 3) | (lo >> 29) };
        return x.f;
    }
    if (!(hi & 0x7FFFFFFFu) && !lo) { union { uint32_t u; float f; } x = { hi }; return x.f; }
    if (hi == 0x43300000u)
        return (float)(int32_t)(lo ^ 0x80000000u);
    union { uint64_t u; double d; } x = { ((uint64_t)hi << 32) | lo };
    return (float)x.d;
#else
    union { uint64_t u; double d; } x = { ((uint64_t)hi << 32) | lo };
    return x.d;
#endif
}

/* ---- integer helpers */
#define ROTL32(x, n) ((((uint32_t)(x)) << ((n) & 31)) | (((uint32_t)(x)) >> ((32 - ((n) & 31)) & 31)))
#define BSWAP32(x) __builtin_bswap32((uint32_t)(x))
#define BSWAP16(x) __builtin_bswap16((uint16_t)(x))

/* CR field k occupies bits (31 - 4k) .. (28 - 4k): LT, GT, EQ, SO */
#define CR_GETFIELD(c, k) (((c)->cr >> (28 - 4 * (k))) & 15u)
#define CR_SETFIELD(c, k, v) ((c)->cr = ((c)->cr & ~(15u << (28 - 4 * (k)))) | (((uint32_t)(v) & 15u) << (28 - 4 * (k))))
#define CRBIT(c, b) (((c)->cr >> (31 - (b))) & 1u)
#define CRBIT_SET(c, b, v) ((c)->cr = ((c)->cr & ~(1u << (31 - (b)))) | ((uint32_t)((v) ? 1 : 0) << (31 - (b))))
#define CMP_S(c, k, a, b) CR_SETFIELD(c, k, ((a) < (b) ? 8 : (a) > (b) ? 4 : 2) | ((c)->so & 1))
#define CMP_U(c, k, a, b) CR_SETFIELD(c, k, ((uint32_t)(a) < (uint32_t)(b) ? 8 : (uint32_t)(a) > (uint32_t)(b) ? 4 : 2) | ((c)->so & 1))
#define CR0_SET(c, v) CMP_S(c, 0, (int32_t)(v), 0)
#define CR1_FROM_FPSCR(c) CR_SETFIELD(c, 1, 0)
#define FCMP(c, k, a, b) CR_SETFIELD(c, k, ((a) < (b) ? 8 : (a) > (b) ? 4 : (a) == (b) ? 2 : 1))
/* v2 (CR fields in locals cr0..cr7, 4-bit LT GT EQ SO; the XER SO bit in local so) */
#define CMP_SV(f, a, b) ((f) = (((a) < (b) ? 8u : (a) > (b) ? 4u : 2u) | (so & 1)))
#define CMP_UV(f, a, b) ((f) = (((uint32_t)(a) < (uint32_t)(b) ? 8u : (uint32_t)(a) > (uint32_t)(b) ? 4u : 2u) | (so & 1)))
#define CR0_SETV(v) CMP_SV(cr0, (int32_t)(v), 0)
#define FCMPV(f, a, b) ((f) = ((a) < (b) ? 8u : (a) > (b) ? 4u : (a) == (b) ? 2u : 1u))
#define CR_SETV(f, v) ((f) = (uint32_t)(v) & 15u)
#define CRBIT_SETV(f, sh, v) ((f) = ((f) & ~(1u << (sh))) | ((v) ? 1u << (sh) : 0u))
void stmw_c(cpu_t *c, uint32_t ea, int first);   /* rt.c: stmw/lmw on c->r */
void lmw_c(cpu_t *c, uint32_t ea, int first);
#define STMW_C(c, ea, first) stmw_c(c, ea, first)
#define LMW_C(c, ea, first) lmw_c(c, ea, first)
#define CR_COMPOSE() ((cr0 << 28) | (cr1 << 24) | (cr2 << 20) | (cr3 << 16) | (cr4 << 12) | (cr5 << 8) | (cr6 << 4) | cr7)

/* FPSCR result fields for mcrfs: FPCC (field 4: <, >, =, unordered; infinities also set FU) and
   the class bit C (field 3, lowest bit: zero, denormal or NaN) */
static inline uint32_t FPCC_OF(fpr_t x)
{
    if (isnan(x)) return 1;
    return (x < 0 ? 8u : x > 0 ? 4u : 2u) | (isinf(x) ? 1u : 0u);
}
static inline uint32_t FPCLASS_C(fpr_t x)
{
    return (x == 0 || isnan(x) || (x != 0 && FABS(x) < 1.17549435e-38f)) ? 1u : 0u;
}
#ifdef ECA_FLOAT_FPR
static inline float fctiwz(float x)
{
    int32_t i = x >= 2147483647.0f ? 0x7FFFFFFF : x <= -2147483648.0f ? (int32_t)0x80000000 : (int32_t)x;
    union { uint32_t u; float f; } r = { (uint32_t)i };
    return r.f;   /* integer bits in the float's bit pattern; stores from it write them (FPR_INT_BITS) */
}
static inline float fctiw(float x) { return fctiwz(__builtin_rintf(x)); }
static inline uint32_t FPR_INT_BITS(float f) { union { float f; uint32_t u; } r = { f }; return r.u; }
#else
static inline double fctiwz(double x)
{
    int32_t i = x >= 2147483647.0 ? 0x7FFFFFFF : x <= -2147483648.0 ? (int32_t)0x80000000 : (int32_t)x;
    union { uint64_t u; double d; } r = { (uint64_t)(uint32_t)i };
    return r.d;   /* the integer sits in the low word, as on the 603 (read back by stfiwx/stfd) */
}
static inline double fctiw(double x) { return fctiwz(nearbyint(x)); }
static inline uint32_t FPR_INT_BITS(double d) { union { double d; uint64_t u; } r = { d }; return (uint32_t)r.u; }
#endif

/* ---- native replacements for hot library routines (rt.c) */
void hle_memcpy_bytes(cpu_t *c);
int hle_sqrt(cpu_t *c);
/* the matrix/trigonometry library (mathlib.c) */
void hle_sincos(cpu_t *c); void hle_sin(cpu_t *c); void hle_cos(cpu_t *c); int hle_atan2(cpu_t *c);
void hle_mpush(cpu_t *c); void hle_mpop(cpu_t *c); void hle_mload(cpu_t *c); void hle_mload3(cpu_t *c);
void hle_midentity(cpu_t *c); void hle_midentity3(cpu_t *c); void hle_mmul3(cpu_t *c);
void hle_mmul3_mem(cpu_t *c); void hle_mmul_mem(cpu_t *c); void hle_minverse(cpu_t *c);
void hle_mrotx(cpu_t *c); void hle_mroty(cpu_t *c); void hle_mrotz(cpu_t *c); void hle_mscale(cpu_t *c);
void hle_mtranslate(cpu_t *c); void hle_mset_translation(cpu_t *c); void hle_mpoint(cpu_t *c);
void hle_mvector(cpu_t *c); void hle_r3d_matrix(cpu_t *c); int hle_frame_tick(cpu_t *c); int hle_board_check(cpu_t *c); void hle_mstack_init(cpu_t *c);
void hle_mrot_axis(cpu_t *c); void hle_atan16(cpu_t *c);

/* ---- runtime services (rt.c) */
void call_indirect(cpu_t *c, uint32_t target);
void lr_jump(cpu_t *c);   /* blr with a changed LR: computed jump, or a return to an outer frame */
/* non-local returns (code that pops several frames and blr's to an outer caller): lr_jump sets
   g_unwind to the target; every call site returns until it reaches the call whose return
   address matches, which clears it and continues */
extern uint32_t g_unwind;
#define UNWIND_CHECK(ret) do { if (__builtin_expect(g_unwind != 0, 0)) { if (g_unwind != (ret)) return; g_unwind = 0; } } while (0)
/* same, but an unwind may land on another return point of this function (longjmp to setjmp) */
#define UNWIND_CHECK_LOCAL(ret) do { if (__builtin_expect(g_unwind != 0, 0)) { if (g_unwind != (ret)) goto unwind_dispatch; g_unwind = 0; } } while (0)
void unsupported(cpu_t *c, uint32_t addr, uint32_t word);
uint32_t timebase(cpu_t *c, int upper);
uint32_t spr_read(cpu_t *c, int spr);
void spr_write(cpu_t *c, int spr, uint32_t v);
void msr_changed(cpu_t *c);
void syscall(cpu_t *c);
void irq_deliver(cpu_t *c);

#ifdef ECA_TRACE
void trace_enter(cpu_t *c, uint32_t fn);
#define TRACE_ENTER(c, fn) trace_enter(c, fn)
#elif defined(ECA_PROFILE)
extern volatile uint32_t g_func;   /* last function entered (sampled by the profiler) */
#define TRACE_ENTER(c, fn) (g_func = (fn))
#elif defined(ECA_COUNT_CALLS)
extern uint32_t g_calls;   /* calls through bridges and recompiled entries (status line "calls") */
#define TRACE_ENTER(c, fn) (g_calls++)
#else
#define TRACE_ENTER(c, fn) ((void)0)
#endif
#ifdef ECA_CALLLOG
void call_log(cpu_t *c, uint32_t target);
#define CALL_LOG(c, t) call_log(c, t)
#else
#define CALL_LOG(c, t) ((void)0)
#endif
extern uint32_t g_poll;
extern volatile uint32_t g_where;
#ifdef ECA_POLL_TIMER
#define IRQ_DUE_() __builtin_expect(g_irq_line, 0)
#else
#define IRQ_DUE_() (__builtin_expect(g_irq_line, 0) || ((++g_poll & 0xFFF) == 0))
#endif
#define IRQ_POLL_SP(c, at, sp) do { if (IRQ_DUE_()) { g_where = (at); (c)->r[1] = (sp); irq_deliver(c); } } while (0)
#define IRQ_POLL(c, at) do { if (IRQ_DUE_()) { g_where = (at); irq_deliver(c); } } while (0)
/* a busy-wait for an interrupt (the frame syncs 0xB5508, 0xB5538, 0x9A948): on the Dreamcast,
   delivery is offered every time round with ECA_PACED_WAITS (the Dreamcast: its frame pacing
   decides; when nothing is due it yields the CPU) instead of every 4,096th poll, which spun up to
   4,096 empty rounds after the vblank was already due. The host keeps IRQ_POLL (the frame tests'
   reference). */
#ifdef ECA_PACED_WAITS   /* platform.h */
#define IRQ_WAIT(c, at) do { g_where = (at); irq_deliver(c); } while (0)
#else
#define IRQ_WAIT(c, at) IRQ_POLL(c, at)
#endif
