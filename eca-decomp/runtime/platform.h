/* The platform interface: what a port (the Mac host runner in host/, the Dreamcast port in eca-dc)
 * supplies to the shared runtime, and the build options it chooses. The runtime (runtime/*.c), the
 * generated code (build/gen) and the hand-written functions (decomp/hand) use nothing else from the
 * platform. See docs/PLATFORM.md.
 *
 * Build options (-D on the platform's compiler line; none is required):
 *   ECA_PAGED              guest RAM in 64 KB pages allocated on first write (16 MB machines)
 *   ECA_FLOAT_FPR          float registers as float, not double (single-precision FPUs)
 *   ECA_PACED_WAITS        the game's frame-sync waits offer an interrupt every time round (the
 *                          platform paces frames there) instead of every 4,096th poll
 *   ECA_POLL_TIMER         loops call irq_deliver only when g_irq_line is set, with no poll counter:
 *                          the platform sets g_irq_line every millisecond or two (frame timing);
 *                          the counter (every 4,096th poll) is the deterministic reference
 *   ECA_FRAME_TICK=<n>     a fixed frame tick (0xCDABC's calibration replaced: decrementer ticks
 *                          after vblank); without it the game calibrates itself (the reference)
 *   MATHLIB_FAST           sh4zam's matrix/trigonometry (approximate; -I<kos-ports>/include off the
 *                          Dreamcast); on SH-4 also FSRRA for 1/sqrt. Without it: exact (the reference)
 *   ECA_NO_ENV             no environment variables: settings the host reads from the environment
 *                          are compile-time (-DECA_AUTOPILOT, ...), logs go to stdout
 *   ECA_SKIP_DRAW          draw-only object handlers skipped on steps whose frame the platform will
 *                          not draw (needs skipdraw_decide below)
 *   ECA_SKIP_DELAYS        the ROM bank switch's settle loop left out (0xD35B8)
 *   ECA_STREAM_WHEN_LATE   the texture streamer is not told a frame was dropped (0xB5538)
 *   ECA_FRAME_PTR          a native frame pointer for decompiled locals (the default off SH-4)
 *   ECA_GSAVE              see decomp_rt.h
 * Measurement (off by default): ECA_COUNT_CALLS, ECA_COUNT_MEM, ECA_PACETRACE (needs pt_rec),
 *   ECA_TRACE, ECA_PROFILE, ECA_CALLLOG, ECA_DECLOG, ECA_TPROF_TASKS (rt_in_irq), ECA_CC438_SLOW.
 * Test builds: DECOMP_SWITCH (both versions of each converted function; needs the switch hooks below,
 *   which host/host_main.c has).
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "cpu.h"

/* ---- supplied by the platform ---- */
uint64_t rt_time_us(void);   /* a monotonic microsecond clock */
void rt_log(const char *fmt, ...);
void rt_diag(const char *fmt, ...);   /* diagnostics: as rt_log, never capped */
void rt_fatal(cpu_t *c, const char *fmt, ...);   /* does not return */
void rt_poll_frame(void);   /* called at every interrupt poll: raise the frame IRQs when due
                               (rt_frame_flip, rt_irq_assert) */
uint8_t rt_rtc_digit(unsigned reg);   /* RTC-72421 time digit (0-12), 0 for control registers */
uint32_t rt_mmio_read_default(uint32_t a, int size);   /* an address no device answers */
void rt_mmio_write_default(uint32_t a, uint32_t v, int size);
void rt_midi_byte(uint8_t b);   /* a byte for the sound board (MIDI port) */
/* 64 KB page of ROM (region 0 = fixed CROM, 1 = banked CROM) as native words */
const uint32_t *rt_rom_page(int region, uint32_t page);
const uint32_t *rt_rom_block(int region, uint32_t blk);   /* 4 KB block (0 fixed CROM, 1 banked), CPU words */
void *rt_alloc_page(void);   /* 64 KB, 32-byte aligned (paged RAM / Real3D memories) */
void rt_idle(void);   /* the game is spinning in a wait loop with nothing due (yield the CPU) */
void r3d_frame_trigger(void);   /* the game finished a Real3D frame (draw it, count it, script inputs) */
#ifdef ECA_SKIP_DRAW
int skipdraw_decide(void);   /* once a game step: 1 = this step's frame will not be drawn */
#endif
#ifdef ECA_PACETRACE
void pt_rec(uint32_t what, uint32_t where);   /* a frame-pacing event */
#endif
#ifdef DECOMP_SWITCH   /* differential tests (host/host_main.c) */
uint64_t host_wall_us(void);
extern uint64_t g_irq_hold_until;
extern void *g_shadow_jmp;
void shadow_abort(void);
#endif

/* ---- supplied by the runtime to the platform ---- */
void rt_boot(cpu_t *c);   /* runs the game (returns only if main returns) */
void rt_irq_assert(uint8_t bits);
void rt_frame_flip(void);   /* the Real3D frame flag flips (vblank) */
void rt_nmi(int on);   /* Real3D DMA completion line (Supermodel: NMI, ignores the enable mask) */
int rt_in_irq(void);   /* inside an interrupt handler (profilers) */
void rt_script_inputs(const char *script, uint32_t frame);   /* "a-b:name[=value];..." over Real3D frames */
#ifdef ECA_SKIP_DRAW
int skipdraw_now(void);   /* this step's decision (decomp/hand/000DC164.final.c) */
int skipdraw_ended_step_skipped(void);   /* at the frame trigger: the step that ended was skipped */
extern uint32_t g_nodraw_steps, g_nodraw_handlers;
#endif
/* statistics the platform may print */
extern uint32_t g_irq_calls, g_irq_delivered, g_irq_sound;
extern uint32_t g_tg_writes[5], g_tg_regwrites;   /* TileGen: patterns, mask, line scroll, name tables, palette; registers */
