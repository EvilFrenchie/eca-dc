/* eca-decomp runtime: memory map, MMIO, interrupts and dispatch for the recompiled program.
 * Portable C (host and Dreamcast); platform specifics are in host_main.c / dc_main.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#if defined(__sh__) && defined(MATHLIB_FAST)
#include <sh4zam/shz_mem.h>
#endif
#include "hw.h"
#ifdef ECA_PAGED
#include <malloc.h>   /* memalign */
#endif

uint8_t *g_ram;
#ifdef ECA_PAGED
uint8_t g_zero_page[65536] __attribute__((aligned(32)));
uint8_t *g_ram_pages[128];
unsigned g_ram_pages_used;
uint8_t *ram_page_alloc(uint32_t page)
{
    uint8_t *p = rt_alloc_page();
    memset(p, 0, 65536);
    g_ram_pages[page] = p;
    g_ram_pages_used++;
#if defined(ECA_PAGE_GUARD) && defined(__sh__)
    /* a page outside the regions the game grows into: code addresses on this thread's stack (who wrote) */
    if ((page >= 0x20 && page < 0x39) || (page >= 0x58 && page != 0x7B && page != 0x7F)) {
        static int shown;
        if (shown++ < 6) {
            uint32_t sp;
            __asm__ volatile("mov r15, %0" : "=r"(sp));
            const uint32_t *w = (const uint32_t *)sp;
            char line[400]; int n = 0;
            for (int i = 0; i < 160 && n < 380; i++)
                if (w[i] >= 0x8C010000u && w[i] < 0x8C400000u) n += snprintf(line + n, sizeof line - n, " %08lX", (unsigned long)w[i]);
            line[n] = 0;
            fprintf(stderr, "STRAY page %02lX stack:%s\n", (unsigned long)page, line);
        }
    }
#endif
    {   /* rare (tens per session): which page, when, and the game's link register */
        extern uint32_t g_r3d_frames;
        extern cpu_t *g_cpu;
        fprintf(stderr, "RAM page %02lX allocated (%u in use) at Real3D %lu, lr %08lX\n", (unsigned long)page, g_ram_pages_used,
                      (unsigned long)g_r3d_frames, g_cpu ? (unsigned long)g_cpu->lr : 0ul);
    }
    return p;
}
/* Releasing dead game heap pages. The game's heap (first fit: 0xDA668 allocates, 0xDA330 resets it)
   is a run of blocks of 32-bit words from 0x3B352C to the address at 0x173808 (an end marker, 1, in
   its last word). A block's first word is its size in words (negative: free; used blocks may carry
   a flag in bit 30), the next two link the free list, and the last repeats the size. The allocator
   never reads the rest of a free block, so a 64 KB page wholly inside that rest holds nothing the
   game needs: it goes back (rt_release_page) and reads as zeros until the game writes there again.
   Fragmentation only ever raises the heap's high-water mark; on the Dreamcast the pages behind it
   stayed allocated, and a second game ran out of memory. Run on the game thread (from rt_alloc_page
   when RAM is short), so the heap is never half-updated in a way that frees live data: a block being
   split reads as used. Returns the pages released; 0 (releasing nothing) if the heap does not look
   as described. */
void rt_release_page(void *p);   /* platform: keeps the memory for the next page */
uint32_t g_ram_released;
static inline uint32_t ram_word(uint32_t a) { return *(const uint32_t *)(g_ram_pages[a >> 16] + (a & 0xFFFCu)); }
int ram_release_free_heap(void)
{
    static uint8_t dead[128];
    const uint32_t base = 0x3B352Cu, end = ram_word(0x173808u);
    if (end <= base + 32u || end > 0x800000u || (end & 3u)) return 0;
    memset(dead, 0, sizeof dead);
    uint32_t p = base;
    for (;;) {
        if (p + 4u > end) return 0;
        const uint32_t h = ram_word(p);
        if (h == 1u) break;
        const int32_t sz = (int32_t)h;
        const uint32_t words = sz < 0 ? (uint32_t)-sz : (h & 0x3FFFFFFFu);
        if (words < 4u || words > (end - p) / 4u) return 0;
        if (sz < 0) {
            if (ram_word(p + (words - 1u) * 4u) != h) return 0;   /* footer must match */
            const uint32_t lo = p + 12u, hi = p + (words - 1u) * 4u;   /* [lo, hi): never read while free */
            for (uint32_t pg = (lo + 0xFFFFu) >> 16; pg < (hi >> 16); pg++) dead[pg] = 1;
        }
        p += words * 4u;
    }
    int n = 0;
    for (int pg = 0; pg < 128; pg++) {
        if (!dead[pg] || g_ram_pages[pg] == g_zero_page) continue;
        if (pg < 0x20 || (pg >= 0x39 && pg < 0x47)) continue;   /* inside the pre-allocated blocks */
        uint8_t *m = g_ram_pages[pg];
        g_ram_pages[pg] = g_zero_page;
        g_ram_pages_used--;
        rt_release_page(m);
        n++;
    }
    g_ram_released += (uint32_t)n;
    return n;
}
/* The regions the game always fills are allocated as single blocks, so native code (phase B,
   docs/DECOMP.md) can use plain pointers into them: pages 0x00-0x1F (code, tables, small data;
   2 MB) and 0x39-0x46 (the object heap; 896 KB). The game touches every page of both. */
uint8_t *g_ram_block_lo, *g_ram_block_heap;
static void ram_pages_init(void)
{
    for (int i = 0; i < 128; i++)
        g_ram_pages[i] = g_zero_page;
    static const struct { int first, count; uint8_t **block; } blocks[2] = {
        { 0x00, 0x20, &g_ram_block_lo }, { 0x39, 0x0E, &g_ram_block_heap } };
    for (int b = 0; b < 2; b++) {
        uint8_t *m = memalign(32, (size_t)blocks[b].count << 16);
        if (!m) continue;   /* pages are then allocated one by one, as before */
        memset(m, 0, (size_t)blocks[b].count << 16);
        *blocks[b].block = m;
        for (int i = 0; i < blocks[b].count; i++) {
            g_ram_pages[blocks[b].first + i] = m + ((size_t)i << 16);
            g_ram_pages_used++;
        }
    }
}
#endif
volatile int g_irq_line;
uint32_t g_poll;
volatile uint32_t g_where, g_func;
#ifdef ECA_COUNT_CALLS
uint32_t g_calls;
#endif
#ifdef ECA_SKIP_DRAW
/* draw-only object handlers on steps whose frame will not be drawn (decomp/hand/000DC164.final.c):
   decided once a step (the platform's skipdraw_decide: the Dreamcast's renderer still busy), and
   the frame the step ends with is then not handed to the renderer */
extern uint32_t g_r3d_frames;
int skipdraw_decide(void);
static int nodraw;
static uint32_t nodraw_frame = 0xFFFFFFFFu;
uint32_t g_nodraw_steps, g_nodraw_handlers;
void (*g_skipdraw_hook)(int nodraw);   /* told each decision (decomp/hand/0006BD58.final.c) */
int skipdraw_now(void)
{
    if (nodraw_frame != g_r3d_frames) {
        nodraw_frame = g_r3d_frames;
        nodraw = skipdraw_decide();
        g_nodraw_steps += nodraw;
        if (g_skipdraw_hook)
            g_skipdraw_hook(nodraw);
    }
    return nodraw;
}
int skipdraw_ended_step_skipped(void)   /* at the frame trigger (g_r3d_frames just counted up) */
{
    return nodraw && nodraw_frame == g_r3d_frames - 1;
}
#endif
#ifdef ECA_COUNT_MEM
uint32_t g_memacc_r, g_memacc_w;
#endif
uint32_t *g_crom;          /* fixed CROM, 8 MB, word-native */
uint32_t *g_crom_banked;   /* banked CROM, word-native, may be NULL */
size_t g_crom_banked_words;

void trace_dump(void);
static uint8_t irq_enable, irq_pending;
uint32_t g_crom_bank;   /* written to F0100008 (active low); read cursors check it (decomp_rt.h) */
static int rt_log_level = 1;

/* ---- MMIO logging: first few accesses per address */
#define LOG_SLOTS 4096
static struct { uint32_t addr; uint32_t count; } log_slots[LOG_SLOTS];
static uint32_t log_done[16];   /* addresses already logged their 3 times: answered without the search */
static uint32_t log_used;   /* slots taken: once the table is full, new addresses are not logged (each one probed 64 slots,
                               and every Real3D register and culling-RAM write asks: 0.9% of the game thread) */
static int log_once(uint32_t addr)
{
    uint32_t *done = &log_done[(addr ^ (addr >> 4) ^ (addr >> 12)) & 15];
    if (*done == addr)
        return 0;
    if (__builtin_expect(log_used >= LOG_SLOTS, 0))
        return 0;
    uint32_t h = (addr * 2654435761u) >> 20;
    for (int i = 0; i < 64; i++) {
        uint32_t k = (h + i) & (LOG_SLOTS - 1);
        if (log_slots[k].addr == addr || log_slots[k].count == 0) {
            if (log_slots[k].count == 0 && ++log_used == LOG_SLOTS * 3 / 4)
                log_used = LOG_SLOTS;   /* three quarters full: probes get long, stop here */
            log_slots[k].addr = addr;
            if (log_slots[k].count++ < 3)
                return 1;
            *done = addr;
            return 0;
        }
    }
    return 0;
}

#ifdef ECA_PACETRACE   /* frame pacing events, in memory (logging them as they happened changed the timing) */
void pt_rec(uint32_t what, uint32_t where);
#endif
static int nmi_line;
static int in_irq;
int rt_in_irq(void) { return in_irq; }   /* the sampling profiler (ECA_TPROF_TASKS) */
static int dec_armed;   /* DEC was written with a value <= 0: the exception is due at once */
static void update_irq_line(cpu_t *c)
{
    /* no delivery is possible while a handler runs: keep the line low so loops do not poll */
    g_irq_line = !in_irq && ((irq_enable & irq_pending) || nmi_line || dec_armed) && (c ? (c->msr & 0x8000) : 1);
}

cpu_t *g_cpu;   /* also used by decompiled code (decomp_rt.h) */

void rt_nmi(int on)
{
    nmi_line = on;
    update_irq_line(g_cpu);
}

void rt_irq_assert(uint8_t bits)
{
    irq_pending |= bits;
    update_irq_line(g_cpu);
}

/* ---- devices that behave as plain memory (stored big-endian, byte addressed) */
typedef struct { uint32_t base, size; uint8_t *mem; const char *name; } memdev_t;
static memdev_t memdevs[] = {
    { 0xF00C0000u, 0x20000, NULL, "backup RAM" },
    { 0xF1000000u, 0x120000, NULL, "TileGen VRAM" },
    { 0xF0180000u, 0x20000, NULL, "security RAM" },
};
static memdev_t *memdev_find(uint32_t a)
{
    static memdev_t *last;   /* the device found last (mostly TileGen VRAM) */
    if (last && a - last->base < last->size)
        return last;
    for (unsigned i = 0; i < sizeof memdevs / sizeof memdevs[0]; i++)
        if (a - memdevs[i].base < memdevs[i].size) {
            if (!memdevs[i].mem) {
                memdevs[i].mem = calloc(1, memdevs[i].size);
                if (!memdevs[i].mem) rt_fatal(g_cpu, "out of memory: %s\n", memdevs[i].name);
            }
            return last = &memdevs[i];
        }
    return NULL;
}
static uint32_t memdev_read(memdev_t *d, uint32_t a, int size)
{
    uint32_t o = a - d->base, v = 0;
    if (__builtin_expect(o + (uint32_t)size <= d->size, 1)) {   /* no division per byte, as memdev_write */
        for (int i = 0; i < size; i++)
            v = (v << 8) | d->mem[o + i];
        return v;
    }
    for (int i = 0; i < size; i++)
        v = (v << 8) | d->mem[(o + i) % d->size];
    return v;
}
static void memdev_write(memdev_t *d, uint32_t a, uint32_t v, int size)
{
    uint32_t o = a - d->base;
    if (__builtin_expect(o + (uint32_t)size <= d->size, 1)) {   /* no division per byte (TileGen's size is not a power of 2) */
        for (int i = size - 1; i >= 0; i--, v >>= 8)
            d->mem[o + i] = (uint8_t)v;
        return;
    }
    for (int i = size - 1; i >= 0; i--, v >>= 8)
        d->mem[(o + i) % d->size] = (uint8_t)v;
}

/* ---- security board: the 315-5881 decrypts data the game places in security RAM */
static int security_first_read;
static uint16_t security_ram_read(uint32_t addr)   /* 16-bit word addr: top half of the 32-bit word */
{
    memdev_t *md = memdev_find(0xF0180000u);
    if (addr >= 0x8000)
        return 0;
    return (uint16_t)(memdev_read(md, 0xF0180000u + addr * 4, 4) >> 16);
}

/* ---- sound board MIDI port: an 8251-style USART at F0080000 (data at +0, control/status at +4).
   After an internal reset the first control byte is the mode, later ones are commands (bit 0
   enables the transmitter). The sound IRQ (0x40) is level-triggered: transmitter enabled and empty,
   held off briefly after each data byte (Supermodel: ~1000 CPU cycles). */
static int sound_hold, usart_expect_mode = 1, usart_tx_enable;
uint32_t g_midi_bytes;
static void sound_irq_update(void)
{
    if (usart_tx_enable && !sound_hold)
        irq_pending |= 0x40;
    else
        irq_pending &= ~0x40;
    update_irq_line(g_cpu);
}
static uint8_t sound_read(uint32_t reg)
{
    if (reg == 4)
        return 0x83;   /* status: as Supermodel answers (TxRDY, RxRDY bits and DSR) */
    return 0x00;
}
static void sound_write(uint32_t reg, uint8_t v)
{
    if (reg == 0) {
        g_midi_bytes++;
        rt_midi_byte(v);
        sound_hold = 2;   /* cleared after two interrupt polls */
    } else if (reg == 4) {
        if (usart_expect_mode) {
            usart_expect_mode = 0;   /* mode byte (baud, framing): nothing to model */
        } else {
            usart_tx_enable = v & 1;
            if (v & 0x40) { usart_expect_mode = 1; usart_tx_enable = 0; }   /* internal reset */
        }
    }
    sound_irq_update();
}

/* ---- TileGen (2D layers): registers at F1180000, VRAM (tiles, tables) + palette in the memdev */
uint32_t g_tilegen_regs[64];
uint32_t g_tg_writes[5], g_tg_regwrites;   /* patterns, mask, line scroll, name tables, palette */
volatile int g_tilegen_dirty = 1, g_tilegen_pal_dirty = 1;
uint32_t g_tilegen_pal_bits[1024] = { [0 ... 1023] = 0xFFFFFFFFu };
volatile uint64_t g_tilegen_cells[4][64];   /* per layer and tilemap row: the tiles (bit per column) whose name entries changed */
volatile int g_tilegen_full = 1;       /* other TileGen changes: recompose everything */
volatile uint32_t g_tilegen_patdirty[1024];   /* tile pattern memory written, per 32 bytes (one 4-bit tile) */
volatile int g_tilegen_pat_changed;
volatile uint32_t g_tilegen_gen;       /* pattern or palette changes (converted PVR tiles go stale) */   /* palette entries written (bit per entry) */
const uint8_t *tilegen_vram(void)
{
    memdev_t *md = memdev_find(0xF1000000u);
    return md->mem;   /* big-endian bytes, as the CPU wrote them */
}

/* ---- PCI configuration space: MPC106 host bridge (device 0), Real3D (13), board (16) */
static uint8_t mpc106[256];
static uint32_t pci_dev, pci_reg;

static void pci_init(void)
{
    static const struct { uint8_t off; uint32_t v; } init[] = {
        { 0x00, 0x00021057 }, { 0x04, 0x00800006 }, { 0x08, 0x00060000 }, { 0x0C, 0x00000800 },
        { 0x70, 0x00CD0000 }, { 0xA8, 0x0010FF00 }, { 0xAC, 0x060C000C }, { 0xB8, 0x04000000 },
        { 0xC0, 0x00000100 }, { 0xE0, 0x00420FFF }, { 0xE8, 0x00200000 }, { 0xF0, 0x0000FF02 },
        { 0xF4, 0x00030000 }, { 0xFC, 0x00000010 },
    };
    for (unsigned i = 0; i < sizeof init / sizeof init[0]; i++)
        for (int b = 0; b < 4; b++)
            mpc106[init[i].off + b] = (uint8_t)(init[i].v >> (8 * b));   /* little-endian registers */
}
static void pci_addr_write(uint32_t v)
{
    uint32_t d = __builtin_bswap32(v);   /* the CPU writes CONFIG_ADDR byte-reversed */
    pci_dev = (d >> 11) & 0x1F;
    pci_reg = d & 0xFF;
}
static uint32_t pci_data_read(int size, uint32_t off)
{
    if (pci_dev == 0) {
        uint32_t r = pci_reg + off;
        if (size == 1) return mpc106[r & 0xFF];
        if (size == 2) return (mpc106[r & 0xFF] << 8) | mpc106[(r + 1) & 0xFF];
        return ((uint32_t)mpc106[r & 0xFF] << 24) | (mpc106[(r + 1) & 0xFF] << 16) | (mpc106[(r + 2) & 0xFF] << 8) |
               mpc106[(r + 3) & 0xFF];
    }
    uint32_t reg = (pci_reg >> 2) & 0x3C;
    if (pci_dev == 13 && reg == 0) {
        uint32_t d = __builtin_bswap32(0x178611DBu);   /* Real3D, Step 2.x, little-endian device */
        if (size == 2) return (d >> ((2 - off) * 8)) & 0xFFFF;
        if (size == 1) return (d >> ((3 - off) * 8)) & 0xFF;
        return d;
    }
    if (pci_dev == 16 && reg == 0 && size == 4)
        return 0x182711DBu;
    return 0;
}
static void pci_data_write(int size, uint32_t off, uint32_t v)
{
    if (pci_dev != 0)
        return;
    uint32_t r = pci_reg + off;
    if (size == 1) mpc106[r & 0xFF] = (uint8_t)v;
    else if (size == 2) { mpc106[r & 0xFF] = (uint8_t)(v >> 8); mpc106[(r + 1) & 0xFF] = (uint8_t)v; }
    else for (int b = 0; b < 4; b++) mpc106[(r + b) & 0xFF] = (uint8_t)(v >> (24 - 8 * b));
}

/* ---- Real3D / TileGen / system stubs (expanded as boot needs them) */
static uint32_t real3d_status;

void rt_frame_flip(void)
{
    r3d_flip_ping_pong();
}

static uint32_t sys_r8(uint32_t reg)
{
    switch (reg) {
    case 0x14: return irq_enable;
    case 0x18: return irq_pending;
    case 0x10: return (uint32_t)jtag_tdo() << 5;   /* JTAG TDO */
    default: return 0xFF;
    }
}
static void sys_w8(uint32_t reg, uint8_t v)
{
    switch (reg) {
    case 0x08: g_crom_bank = v; break;
    case 0x0C: jtag_write(v); break;   /* JTAG pins */
    case 0x14: irq_enable = v; update_irq_line(g_cpu); break;
    case 0x18: irq_pending &= ~v; update_irq_line(g_cpu); break;
    default: break;
    }
}

#ifdef DECOMP_SWITCH
unsigned g_mmio_n;   /* hardware accesses (differential tests skip functions that make any) */
#endif
static uint32_t mmio_read(uint32_t a, int size)
{
#ifdef DECOMP_SWITCH
    if (a < 0xFF000000u) g_mmio_n++;   /* boot ROM reads have no side effects */
#endif
    uint32_t v = 0;
    uint32_t a2 = a;
    if (a >= 0xFEE00000u && a < 0xFEF00000u) {
        v = pci_data_read(size, a & 3);
        if (rt_log_level && log_once(a))
            rt_log("pci r%d dev %u reg %02X -> %08X\n", size * 8, pci_dev, pci_reg, v);
        return v;
    }
    if ((a >> 24) == 0xFE && a < 0xFEC00000u)
        a2 = a - 0x0E000000u;   /* FE pages mirror F0 */
    memdev_t *md = memdev_find(a2);
    if (md)
        return memdev_read(md, a2, size);
    if (r3d_handles(a2)) {
        v = r3d_read(a2, size);
        if (rt_log_level > 1 && log_once(a))
            rt_log("r3d r%d %08X -> %08X\n", size * 8, a, v);
        return v;
    }
    if ((a2 & 0xFFFFFFC0u) == 0xF0040000u) {
        if (size == 1) v = inputs_read(a2);
        else if (size == 2) v = (inputs_read(a2) << 8) | inputs_read(a2 + 1);
        else v = ((uint32_t)inputs_read(a2) << 24) | (inputs_read(a2 + 1) << 16) | (inputs_read(a2 + 2) << 8) | inputs_read(a2 + 3);
    } else if ((a2 & 0xFFFFFF00u) == 0xF0080000u) {
        v = sound_read(a2 & 0xF);
        if (size == 4) v <<= 24;
    } else if ((a2 & 0xFFFFFFC0u) == 0xF0140000u) {
        /* RTC-72421: one 4-bit register per word, in the top byte; byte 1 reads 3, which passes the
           backup battery voltage test (as Supermodel answers) */
        v = rt_rtc_digit((a2 >> 2) & 0xF);
        if (size == 4) v = (v << 24) | 0x00030000u;
        else if (size == 1 && (a2 & 3) == 1) v = 3;
        else if (size == 1 && (a2 & 3) != 0) v = 0;
    } else if ((a2 & 0xFFFF0000u) == 0xF01A0000u) {
        /* security board: status 0 (ready); the data register streams 315-5881 decrypted data,
           not implemented yet (logged); other registers read all ones, as Supermodel answers */
        uint32_t reg = a2 & 0xFF;
        if (reg == 0x00) v = 0;
        else if (reg == 0x1C) {
            if (security_first_read) { security_first_read = 0; v = 0xFFFF0000u; }
            else {
                uint8_t *base;
                static int logged;
                v = (uint32_t)crypto_decrypt(&base) << 16;
                if (logged++ < 8) rt_log("security data -> %04X\n", v >> 16);
            }
        } else v = 0xFFFFFFFFu;
    } else if ((a2 & 0xFFFFFF00u) == 0xF0100000u) {
        v = sys_r8(a2 & 0xFF);
        if (size == 4) v = v << 24;
    } else {
        v = rt_mmio_read_default(a2, size);
    }
    if (rt_log_level && log_once(a))
        rt_log("mmio r%d %08X -> %08X\n", size * 8, a, v);
    return v;
}
/* a TileGen VRAM write: only changes count (and mark what to recompose) */
static void tilegen_write(memdev_t *md, uint32_t a2, uint32_t v, int size)
{
            /* only changes count: the game rewrites the same HUD tiles every frame, and each change
               costs a recomposition of the 2D layers */
            uint32_t o = a2 - md->base, same = 1;
            uint32_t vv = v;
            for (int i = size - 1; i >= 0; i--, vv >>= 8) {
                uint32_t oi = o + i;
                if (oi >= md->size) oi -= md->size;   /* (a remainder here cost a division per byte) */
                if (md->mem[oi] != (uint8_t)vv) { same = 0; break; }
            }
            if (same)
                return;
            /* the data first, then the marks: the renderer composes on another thread, and a mark it
               saw before the data was there left that palette entry or tile stale until its next
               write (the attract's promo pictures came out with their colours scrambled) */
            memdev_write(md, a2, v, size);
            __atomic_signal_fence(__ATOMIC_SEQ_CST);
            g_tilegen_dirty = 1;
            {   /* which part of TileGen memory the game writes (statistics) */
                extern uint32_t g_tg_writes[5];
                uint32_t o = a2 - 0xF1000000u;
                g_tg_writes[o >= 0x100000u ? 4 : o >= 0xF8000u ? 3 : o >= 0xF7000u ? 1 : o >= 0xF6000u ? 2 : 0]++;
            }
            if (o >= 0xF8000u && o < 0x100000u) {   /* a name table entry: just its tile row */
                /* the name word holds two entries (tiles 2w, 2w + 1): mark both */
                uint32_t layer = (o - 0xF8000u) >> 13, e = ((o & 0x1FFFu) >> 2) * 2;
                __atomic_fetch_or((volatile uint32_t *)&g_tilegen_cells[layer][e >> 6] + ((e & 63) >= 32), 3u << (e & 31), __ATOMIC_RELEASE);
            } else if (o < 0xF6000u) {   /* a tile pattern: the screen rows showing it (tilegen_dirty_strips) */
                __atomic_fetch_or(&g_tilegen_patdirty[o >> 10], 1u << ((o >> 5) & 31), __ATOMIC_RELEASE);
                g_tilegen_pat_changed = 1;
                g_tilegen_gen++;
            } else {
                g_tilegen_full = 1;   /* tables, palette: everything may change */
                if (o >= 0x100000u) g_tilegen_gen++;   /* palette */
            }
            if (a2 - 0xF1000000u >= 0x100000u) {   /* palette: 32768 entries of 4 bytes */
                uint32_t i = ((a2 - 0xF1100000u) >> 2) & 0x7FFF;
                __atomic_fetch_or(&g_tilegen_pal_bits[i >> 5], 1u << (i & 31), __ATOMIC_RELEASE);
                g_tilegen_pal_dirty = 1;
            }
        
    if (rt_log_level && log_once(a2 & ~0xFFFu))
        rt_log("mem w%d %s %08X <- %08X (first write to this page)\n", size * 8, md->name, a2, v);
}

static void mmio_write(uint32_t a, uint32_t v, int size)
{
#ifdef DECOMP_SWITCH
    g_mmio_n++;
#endif
    uint32_t a2 = a;
    if (a >= 0xFFFF0000u) {
        static int dumped;
        if (!dumped++) {
            rt_log("write to %08X: stack at the top of memory\n", a);
            trace_dump();
        }
    }
    if (a >= 0xFEC00000u && a < 0xFEE00000u) {
        pci_addr_write(v);
        return;
    }
    if (a >= 0xFEE00000u && a < 0xFEF00000u) {
        pci_data_write(size, a & 3, v);
        return;
    }
    if ((a >> 24) == 0xFE && a < 0xFEC00000u)
        a2 = a - 0x0E000000u;
    if (r3d_handles(a2)) {
        r3d_write(a2, v, size);
        return;
    }
    if ((a2 & 0xFFFFFF00u) == 0xF1180000u && a2 != 0xF1180010u) {
        uint32_t r = (a2 & 0xFF) >> 2;
        uint32_t nv = (size == 4) ? v : v << (8 * (3 - (a2 & 3)));
        /* (Filtering this to the registers the compositor reads, layer control and scroll, made
           the briefings cheaper but changed the game's timing enough to expose a freeze at the start
           of stage 1: the tile queue freeze) */
        if (g_tilegen_regs[r] != nv && a2 != 0xF118000Cu) {
            g_tilegen_dirty = 1;
            g_tilegen_full = 1;
            g_tg_regwrites++;
        }
        g_tilegen_regs[r] = nv;
        if (a2 != 0xF118000Cu)   /* 0x0C triggers the 2D frame */
            return;
    }
    memdev_t *md = memdev_find(a2);
    if (md) {
        if (md->base == 0xF1000000u) {
            tilegen_write(md, a2, v, size);
            return;
        }
        if (rt_log_level && log_once(a2 & ~0xFFFu))
            rt_log("mem w%d %s %08X <- %08X (first write to this page)\n", size * 8, md->name, a2, v);
        memdev_write(md, a2, v, size);
        return;
    }
    if (rt_log_level && log_once(a))
        rt_log("mmio w%d %08X <- %08X\n", size * 8, a, v);
    if ((a2 & 0xFFFFFF00u) == 0xF0100000u) {
        sys_w8(a2 & 0xFF, (uint8_t)(size == 4 ? v >> 24 : v));
        return;
    }
    if ((a2 & 0xFFFFFFC0u) == 0xF0040000u) {
        if (size == 1) inputs_write(a2, (uint8_t)v);
        else for (int i = 0; i < size; i++) inputs_write(a2 + i, (uint8_t)(v >> (8 * (size - 1 - i))));
        if (log_once(0xF0040000u ^ (a2 & 0x3F)) && rt_log_level > 1) rt_log("inputs w %08X <- %02X\n", a2, v);
        return;
    }
    if ((a2 & 0xFFFFFF00u) == 0xF0080000u) {
        sound_write(a2 & 0xF, (uint8_t)(size == 4 ? v >> 24 : v));
        return;
    }
    if ((a2 & 0xFFFF0000u) == 0xF01A0000u) {   /* security board */
        uint32_t reg = a2 & 0xFF;
        if (reg == 0x10 || reg == 0x14) {
            crypto_set_address_low(0);
            crypto_set_address_high(0);
            security_first_read = 1;
        } else if (reg == 0x18) {
            uint16_t sk = (uint16_t)(v >> 16);
            crypto_set_subkey((uint16_t)(((sk & 0xFF00) >> 8) | ((sk & 0xFF) << 8)));
        }
        return;
    }
    if (a2 == 0xF1180010u) {   /* TileGen IRQ acknowledge: bits in the top byte */
        irq_pending &= ~(uint8_t)(size == 4 ? v >> 24 : v);
        sound_irq_update();   /* the sound IRQ is a level: it stays while the USART is ready */
        return;
    }
    rt_mmio_write_default(a2, v, size);
}

uint32_t mmio_r32(uint32_t a) { return mmio_read(a, 4); }
uint16_t mmio_r16(uint32_t a) { return (uint16_t)mmio_read(a, 2); }
uint8_t mmio_r8(uint32_t a) { return (uint8_t)mmio_read(a, 1); }
/* TileGen VRAM (the HUD, rewritten every frame) straight to its handler, past the device checks */
static memdev_t *tg_dev;
static inline int tg_fast(uint32_t a, uint32_t v, int size)
{
    if (a - 0xF1000000u >= 0x120000u - 3) return 0;
    if (__builtin_expect(!tg_dev, 0)) tg_dev = memdev_find(0xF1000000u);
#ifdef DECOMP_SWITCH
    g_mmio_n++;
#endif
    tilegen_write(tg_dev, a, v, size);
    return 1;
}
void mmio_w32(uint32_t a, uint32_t v)
{
    if (r3d_fast_w32(a, v) || tg_fast(a, v, 4))
        return;
    mmio_write(a, v, 4);
}
void mmio_w16(uint32_t a, uint16_t v) { if (!tg_fast(a, v, 2)) mmio_write(a, v, 2); }
void mmio_w8(uint32_t a, uint8_t v) { if (!tg_fast(a, v, 1)) mmio_write(a, v, 1); }

/* page statistics (ECA_PAGESTATS): which 64 KB pages of each region the game touches */
uint32_t rt_banked_offset(uint32_t a)
{
    if (a < 0xFF000000u || a >= 0xFF800000u) return 0xFFFFFFFFu;
    uint32_t o = ((~g_crom_bank) & 0x0F) * 0x800000u + (a - 0xFF000000u);
    return o < 0x4000000u ? o : 0xFFFFFFFFu;
}
uint8_t g_pg_crom[128], g_pg_bank[16 * 128];
uint32_t g_rom_evictions;   /* platform: bumped whenever a ROM cache page is reused */
/* block cache, 8 entries by the 4 KB block's low address bits: ROM data is mostly read in runs, but
   some loops read two tables in turn (0x6F778: 0xFFEFE000 and 0xFF4C1000 on every access), which
   missed a one-entry cache every time (mem_r32_slow checks it first) */
static struct { uint32_t base, bank, gen; const uint32_t *ptr; } rcache[8] = {
    { 1 }, { 1 }, { 1 }, { 1 }, { 1 }, { 1 }, { 1 }, { 1 } };
#define RC_HIT(a) (rcache[((a) >> 12) & 7].base == ((a) & ~0xFFFu) && rcache[((a) >> 12) & 7].bank == g_crom_bank && \
                   rcache[((a) >> 12) & 7].gen == g_rom_evictions)
#define RC_WORD(a) (rcache[((a) >> 12) & 7].ptr[((a) & 0xFFF) >> 2])
uint32_t rom_r32(uint32_t a)
{
    if (RC_HIT(a))
        return RC_WORD(a);
    const uint32_t *pp;
    if (a >= 0xFF800000u) {
        uint32_t o = a - 0xFF800000u;
        g_pg_crom[o >> 16] = 1;
        pp = rt_rom_block(0, o >> 12);
    } else {
        uint32_t bank = (~g_crom_bank) & 0x0F;
        uint32_t o = bank * 0x800000u + (a - 0xFF000000u);
        if (o >= 0x4000000u)
            return 0;
        g_pg_bank[(o >> 16) & 2047] = 1;
        pp = rt_rom_block(1, o >> 12);
    }
    unsigned e = (a >> 12) & 7;
    rcache[e].base = a & ~0xFFFu; rcache[e].bank = g_crom_bank; rcache[e].gen = g_rom_evictions; rcache[e].ptr = pp;
    return pp[(a & 0xFFF) >> 2];
}

/* read cursors (decomp_rt.h RCUR32): point c at the 4 KB ROM block or allocated RAM window that
   holds the word at a; 0 when there is none (MMIO, an unallocated RAM page, ROM past its end) */
uint32_t pcur_fill32(pcur_t *c, uint32_t a)
{
#ifdef ECA_PAGED
    if (a < 0x800000u && !(a & 3u) && g_ram_pages[a >> 16] != g_zero_page) {
        c->page = a >> 16;
        c->p = g_ram_pages[a >> 16];
        return RW(c->p + (a & 0xFFFFu))->w;
    }
#else
    if (a < 0x800000u && !(a & 3u)) {
        c->page = a >> 16;
        c->p = RAM_RPTR(a & ~0xFFFFu);
        return RW(c->p + (a & 0xFFFFu))->w;
    }
#endif
    return mem_r32(a);
}

int rcur_fill(rcur_t *c, uint32_t a)
{
    if (a >= 0xFF000000u) {
        if (!RC_HIT(a)) (void)rom_r32(a);   /* fills its rcache entry */
        if (!RC_HIT(a)) return 0;
        c->p = rcache[(a >> 12) & 7].ptr;
        c->gen = rcache[(a >> 12) & 7].gen;
        c->bank = g_crom_bank;
        c->base = a & ~0xFFFu;
        return 1;
    }
    if (a < 0x800000u) {
#ifdef ECA_PAGED
        if (g_ram_pages[a >> 16] == g_zero_page) return 0;
#endif
        c->p = (const uint32_t *)RAM_RPTR(a & ~0xFFFu);
        c->gen = g_rom_evictions;
        c->bank = g_crom_bank;
        c->base = a & ~0xFFFu;
        return 1;
    }
    return 0;
}

#ifdef ECA_TRACE
#define TRACE_N 64
static struct { uint32_t fn, lr, r1; } trace_ring[TRACE_N];
static unsigned trace_pos;
void trace_dump(void);
void trace_enter(cpu_t *c, uint32_t fn)
{
    static int dumped, rom_dumped;
    if (fn >= 0xFF800000u && !rom_dumped++) {
        rt_log("entering ROM function f_%08X (lr %08X)\n", fn, c->lr);
        trace_dump();
    }
    if (c->r[1] >= 0x800000u && !dumped++) {
        rt_log("entering f_%08X with r1 = %08X (outside RAM)\n", fn, c->r[1]);
        trace_dump();
    }
    trace_ring[trace_pos % TRACE_N].fn = fn;
    trace_ring[trace_pos % TRACE_N].lr = c->lr;
    trace_ring[trace_pos % TRACE_N].r1 = c->r[1];
    trace_pos++;
}
void trace_dump(void)
{
    rt_log("last function entries (oldest first):\n");
    for (unsigned i = 0; i < TRACE_N; i++) {
        unsigned k = (trace_pos + i) % TRACE_N;
        if (trace_ring[k].fn)
            rt_log("  f_%08X  lr %08X  r1 %08X\n", trace_ring[k].fn, trace_ring[k].lr, trace_ring[k].r1);
    }
}
#else
void trace_dump(void) {}
#endif

#ifdef ECA_CALLLOG
/* differential test: same format as the Supermodel patch ("C target lr r1 r3 r4"), ECA_CALLLOG=<file> */
static FILE *calllog;
static long calllog_left = -1;
void call_log(cpu_t *c, uint32_t target)
{
    if (calllog_left < 0) {
        const char *p = getenv("ECA_CALLLOG");
        calllog_left = 0;
        if (p && (calllog = fopen(p, "w")))
            calllog_left = getenv("ECA_CALLLOG_N") ? atol(getenv("ECA_CALLLOG_N")) : 2000000;
    }
    if (calllog_left <= 0)
        return;
    fprintf(calllog, "C %08X %08X %08X %08X %08X\n", target, c->lr, c->r[1], c->r[3], c->r[4]);
    if (--calllog_left == 0)
        fclose(calllog);
}
static void call_log_irq(uint32_t v)
{
    if (calllog && calllog_left > 0) {
        fprintf(calllog, "I %08X\n", v);
        calllog_left--;
    }
}
#else
static void call_log_irq(uint32_t v) { (void)v; }
#endif

/* ---- native replacements
 * 0xCB494: memcpy(r3 = dst, r4 = src, r5 = bytes) as a byte loop (addi r3,-1; addi r4,-1;
 * lbzu/stbu; addic. r5,-1; bne). Leaves the registers as the loop does: r3/r4 at the last byte,
 * r5 = 0, r6 = last byte, CR0 = EQ, CA = 1. Same-alignment RAM copies go a word at a time (the
 * word-native layout keeps whole words intact). */
void hle_memcpy_bytes(cpu_t *c)
{
    uint32_t d = c->r[3], s = c->r[4], n = c->r[5];
    if (n == 0) {   /* the original runs 2^32 iterations; treat as nothing */
        return;
    }
    uint32_t i = 0;
    if (((d ^ s) & 3) == 0 && d < 0x800000u && s < 0x800000u && d + n <= 0x800000u && s + n <= 0x800000u) {
        while (i < n && ((d + i) & 3)) { mem_w8(d + i, mem_r8(s + i)); i++; }
        /* runs within one source and one destination page copied directly (word-native layout:
           whole words copy as they are), unless the ranges overlap (the byte loop's forward
           order then matters: kept word by word) or the destination page is not allocated yet
           (the accessors keep zero writes from allocating it) */
        if (d - s >= n && s - d >= n) {
            while (i + 4 <= n) {
                uint32_t sa = s + i, da = d + i, w = (n - i) >> 2;
                uint32_t room = (0x10000u - (sa & 0xFFFFu)) >> 2;
                if (w > room) w = room;
                room = (0x10000u - (da & 0xFFFFu)) >> 2;
                if (w > room) w = room;
                uint8_t *dp = RAM_WPAGE(da);
                if (!dp) { mem_w32(da, mem_r32(sa)); i += 4; continue; }
#if defined(__sh__) && defined(MATHLIB_FAST)
                shz_memcpy(dp + (da & 0xFFFFu), RAM_RPTR(sa), w * 4);   /* sh4zam's (the ranges do not overlap: checked above) */
#else
                memcpy(dp + (da & 0xFFFFu), RAM_RPTR(sa), w * 4);
#endif
                i += w * 4;
            }
        }
        for (; i + 4 <= n; i += 4) mem_w32(d + i, mem_r32(s + i));
    }
    for (; i < n; i++)
        mem_w8(d + i, mem_r8(s + i));
    c->r[6] = mem_r8(s + n - 1);
    c->r[3] = d + n - 1;
    c->r[4] = s + n - 1;
    c->r[5] = 0;
    c->ca = 1;
    CR0_SET(c, 0);
}

/* 0xCC3EC: sqrt(f1). The original rounds to single, classifies through FPSCR (zero, negative,
 * NaN and infinity take special paths), then refines frsqrte with three Newton steps and returns
 * f1 = x * rsqrt(x) in single precision. Scratch left as the original does: f2 = 0.5, f3 = 1.5,
 * f6 = x, r3 = LR. Only positive finite inputs are handled here. */
int hle_sqrt(cpu_t *c)
{
    float x = (float)c->f[1];
    if (!(x > 0.0f) || x > 3.4e38f)
        return 0;
    c->f[6] = x;
    c->f[2] = 0.5f;
    c->f[3] = 1.5f;
    c->r[3] = c->lr;
    c->f[1] = (fpr_t)__builtin_sqrtf(x);
    return 1;
}

/* decompiled functions' prologues (decomp_rt.h GSAVE_FRAME): the stores the original prologue
   makes, in one call. sp = the new r1; the back chain (the old r1) at sp, LR at the old r1 + 4,
   g / f: first register << 24 | count << 16 | offset of a run of GPRs (words) / FPRs (doubles).
   When the whole frame lies in one allocated RAM page the words go there directly; otherwise each
   goes through the accessors (same stores, same values). */
/* an FPR as the double its stfd stores: hi, lo words */
#define gs_fpr_bits rt_fpr_bits   /* cpu.h */
static __attribute__((noinline)) void gsave_frame_slow(uint32_t sp, uint32_t size_lr, uint32_t g, uint32_t f)
{
    cpu_t *c = g_cpu;
    uint32_t top = sp + (size_lr & 0xFFFFu);
    uint8_t *p0, *p1;
    if (sp < 0x7F0000u && !(sp & 3u) && ((top + 7u) >> 16) == (sp >> 16) + 1u && (p0 = RAM_WPAGE(sp)) != 0 &&
        (p1 = RAM_WPAGE(top + 7u)) != 0) {
        /* a frame across two allocated stack pages (the stack's page boundary): each word to its page */
        uint32_t hi = (sp >> 16) + 1u;
#define GS_W(a, v) do { uint32_t a_ = (a); RW(((a_ >> 16) == hi ? p1 : p0) + (a_ & 0xFFFFu))->w = (v); } while (0)
        GS_W(sp, top);
        if (size_lr & 0x80000000u) GS_W(top + 4, c->lr);
        for (uint32_t k = 0, gr = g >> 24, gn = (g >> 16) & 0xFF; k < gn; k++) GS_W(sp + (g & 0xFFFF) + 4 * k, c->r[gr + k]);
        for (uint32_t k = 0, fr = f >> 24, fn = (f >> 16) & 0xFF; k < fn; k++) {
            uint32_t w[2];
            gs_fpr_bits(c->f[fr + k], w);
            GS_W(sp + (f & 0xFFFF) + 8 * k, w[0]);
            GS_W(sp + (f & 0xFFFF) + 8 * k + 4, w[1]);
        }
#undef GS_W
        return;
    }
    mem_w32(sp, top);
    if (size_lr & 0x80000000u) mem_w32(top + 4, c->lr);
    for (uint32_t k = 0, gr = g >> 24, gn = (g >> 16) & 0xFF; k < gn; k++) mem_w32(sp + (g & 0xFFFF) + 4 * k, c->r[gr + k]);
    for (uint32_t k = 0, fr = f >> 24, fn = (f >> 16) & 0xFF; k < fn; k++) mem_wf64(sp + (f & 0xFFFF) + 8 * k, c->f[fr + k]);
}
#ifdef ECA_STACK_POISON
#ifndef __sh__
#include <dlfcn.h>
#include <execinfo.h>
#endif
#include <stdio.h>
static uint32_t poison_owner[0x4000];   /* stack word (0x7F0000-0x7FFFFF) -> function | kind << 24 */
static void poison_w(uint32_t a, uint32_t fn, uint32_t kind)
{
    mem_w32(a, 0xDEADBEEFu);
    if (a - 0x7F0000u < 0x10000u) poison_owner[(a - 0x7F0000u) >> 2] = fn | kind << 24;
}
void gsave_poison(uint32_t sp, uint32_t size_lr, uint32_t g, uint32_t f, uint32_t fn)
{
    uint32_t top = sp + (size_lr & 0xFFFFu);
    mem_w32(sp, top);   /* the back chain stays real */
    if (size_lr & 0x80000000u) poison_w(top + 4, fn, 0xFF);   /* kind: 0xFF LR, 0x40 + n FPR n, else GPR n */
    for (uint32_t k = 0, gn = (g >> 16) & 0xFF; k < gn; k++) poison_w(sp + (g & 0xFFFF) + 4 * k, fn, (g >> 24) + k);
    for (uint32_t k = 0, n = (f >> 16) & 0xFF; k < 2 * n; k++) poison_w(sp + (f & 0xFFFF) + 4 * k, fn, 0x40 + (f >> 24) + k / 2);
}
#define PO_(a) ((a) - 0x7F0000u < 0x10000u ? poison_owner[(((a) & ~3u) - 0x7F0000u) >> 2] : 0u)
void stack_poison_hit(uint32_t a, void *ret, void *ret2)
{
    static void *seen[256]; static unsigned ns, total, cnt[256];
    extern uint32_t g_r3d_frames;
    total++;
    for (unsigned i = 0; i < ns; i++) if (seen[i] == ret) {
        if (!(++cnt[i] & (cnt[i] - 1))) rt_diag("stack poison site %u: %u reads (Real3D %u, at %06X)\n", i, cnt[i], g_r3d_frames, a);
        return;
    }
    if (ns < 256) { cnt[ns] = 1; seen[ns++] = ret; }
#ifdef __sh__
    rt_diag("stack poison read at %06X (slot of %06X, kind %02X) by pc %p / %p (r1 %06X lr %08X where %08X, Real3D %u, hit %u)\n", a,
            PO_(a) & 0xFFFFFF, PO_(a) >> 24,
            ret, ret2, g_cpu->r[1], g_cpu->lr, g_where, g_r3d_frames, total);
    return;
#else
    { void *bt[6]; int n = backtrace(bt, 6); char line[512]; int o = 0;
      for (int i = 1; i < n && o < 480; i++) { Dl_info d2; o += snprintf(line + o, sizeof line - o, " %s", dladdr(bt[i], &d2) && d2.dli_sname ? d2.dli_sname : "?"); }
      rt_diag("  stack poison backtrace:%s\n", line); }
    Dl_info di; const char *nm = dladdr(ret, &di) && di.dli_sname ? di.dli_sname : "?";
    rt_diag("stack poison read at %06X (slot of %06X, kind %02X) by %p %s+%lX (r1 %06X lr %08X where %08X, hit %u)\n", a, PO_(a) & 0xFFFFFF, PO_(a) >> 24, ret, nm,
            (unsigned long)((char *)ret - (char *)(di.dli_saddr ? di.dli_saddr : ret)), g_cpu->r[1], g_cpu->lr, g_where, total);
#endif
}
#endif
void gsave_frame(uint32_t sp, uint32_t size_lr, uint32_t g, uint32_t f)
{
    uint32_t top = sp + (size_lr & 0xFFFFu);
    uint8_t *p;
    if (__builtin_expect(sp >= 0x800000u || (sp & 3u) || (sp >> 16) != ((top + 7u) >> 16) || (p = RAM_WPAGE(sp)) == 0, 0)) {
        gsave_frame_slow(sp, size_lr, g, f);
        return;
    }
    const cpu_t *c = g_cpu;
    uint32_t *q = (uint32_t *)(p + (sp & 0xFFFFu));
    q[0] = top;
    if ((int32_t)size_lr < 0)
        *(uint32_t *)((uint8_t *)q + (size_lr & 0xFFFFu) + 4) = c->lr;
    uint32_t n = (g >> 16) & 0xFF;
    if (n) {
        uint32_t *d = (uint32_t *)((uint8_t *)q + (g & 0xFFFFu));
        const uint32_t *r = &c->r[g >> 24];
        do *d++ = *r++; while (--n);
    }
    n = (f >> 16) & 0xFF;
    if (n) {
        uint32_t *d = (uint32_t *)((uint8_t *)q + (f & 0xFFFFu));
        const fpr_t *r = &c->f[f >> 24];
        do {
            gs_fpr_bits(*r++, d);
            d += 2;
        } while (--n);
    }
}

/* ---- memory slow paths: unaligned RAM, page allocation, ROM, MMIO */
static inline uint8_t ram_rb(uint32_t a) { return RW(RAM_RPTR(a & ~3u))->b[(a ^ 3) & 3]; }
static inline void ram_wb(uint32_t a, uint8_t v)
{
    RAM_ZERO_SKIP_V(a, v);
    RW(RAM_WPTR(a & ~3u))->b[(a ^ 3) & 3] = v;
}
uint32_t mem_r32_slow(uint32_t a)
{
    if (a < 0x800000u) {
        if (a & 3)
            return ((uint32_t)ram_rb(a) << 24) | ((uint32_t)ram_rb(a + 1) << 16) | ((uint32_t)ram_rb(a + 2) << 8) | ram_rb(a + 3);
        return RW(RAM_RPTR(a))->w;
    }
    if (a >= 0xFF000000u) {
        if (!(a & 3) && RC_HIT(a))
            return RC_WORD(a);
        return rom_r32(a);
    }
    return mmio_r32(a);
}
uint16_t mem_r16_slow(uint32_t a)
{
    if (a < 0x800000u)
        return (uint16_t)((ram_rb(a) << 8) | ram_rb(a + 1));
    if (a >= 0xFF000000u)
        return (uint16_t)(rom_r32(a & ~3u) >> ((a & 2) ? 0 : 16));
    return mmio_r16(a);
}
uint8_t mem_r8_slow(uint32_t a)
{
    if (a >= 0xFF000000u)
        return (uint8_t)(rom_r32(a & ~3u) >> (8 * (3 - (a & 3))));
    return mmio_r8(a);
}
static void mem_w32_slow_ram(uint32_t a, uint32_t v)
{
    if (a & 3) {
        ram_wb(a, (uint8_t)(v >> 24)); ram_wb(a + 1, (uint8_t)(v >> 16));
        ram_wb(a + 2, (uint8_t)(v >> 8)); ram_wb(a + 3, (uint8_t)v);
        return;
    }
    RAM_ZERO_SKIP(a, v);
    RW(RAM_WPTR(a))->w = v;
}
void mem_w32_slow(uint32_t a, uint32_t v)
{
    if (a < 0x800000u) { mem_w32_slow_ram(a, v); return; }
    mmio_w32(a, v);
}
void mem_w16_slow(uint32_t a, uint16_t v)
{
    if (a < 0x800000u) {
        if (a & 1) { ram_wb(a, (uint8_t)(v >> 8)); ram_wb(a + 1, (uint8_t)v); return; }
        RAM_ZERO_SKIP(a, v);
        RW(RAM_WPTR(a & ~3u))->h[((a ^ 2) >> 1) & 1] = v;
        return;
    }
    mmio_w16(a, v);
}
void mem_w8_slow(uint32_t a, uint8_t v)
{
    if (a < 0x800000u) { ram_wb(a, v); return; }
    mmio_w8(a, v);
}

void decomp_unwind(void)
{
    rt_fatal(g_cpu, "non-local return (longjmp) through decompiled code to %08X\n", g_unwind);
}

void stmw_c(cpu_t *c, uint32_t ea, int first)
{
    for (int k = first; k < 32; k++, ea += 4) mem_w32(ea, c->r[k]);
}
void lmw_c(cpu_t *c, uint32_t ea, int first)
{
    for (int k = first; k < 32; k++, ea += 4) c->r[k] = mem_r32(ea);
}

/* ---- scripted inputs (coverage runs): */
/* ECA_INPUT="a-b:name[=value];..." holds an input over Real3D frames a..b (as the Supermodel trace
   patch's SM_INPUT): coin, start, view, siren, gbit=<n> (bit n of the game buttons), steer (0-255, 128 centre), accel, brake (0-255) */
/* input scripts: "a-b:name[=value];..." parsed once (re-parsing it with sscanf every frame took half
   the Dreamcast's game-thread time with a long script, which skewed every frame-rate measurement) */
enum { SI_COIN, SI_START, SI_SERVICE, SI_TEST, SI_BIT, SI_VIEW, SI_SIREN, SI_GBIT, SI_STEER, SI_ACCEL, SI_BRAKE };
typedef struct { uint32_t a, b; uint8_t kind; int16_t value; } script_item_t;
void rt_script_inputs(const char *script, uint32_t frame)
{
    extern uint8_t g_input_buttons, g_input_game, g_adc[8];
    static const char *parsed;
    static script_item_t *items;
    static uint32_t nitems;
    if (script != parsed) {
        static const char *const names[] = { "coin", "start", "service", "test", "bit", "view", "siren", "gbit", "steer",
                                             "accel", "brake" };
        uint32_t cap = 1;
        for (const char *p = script; *p; p++) cap += *p == ';';
        free(items);
        items = malloc(cap * sizeof *items);
        nitems = 0;
        for (const char *p = script; items && *p;) {
            long a = 0, b = 0;
            int n = 0;
            char name[16] = { 0 };
            if (sscanf(p, "%ld-%ld:%15[a-z]%n", &a, &b, name, &n) >= 3) {
                const char *q = p + n;
                int value = *q == '=' ? atoi(q + 1) : 1;
                for (unsigned k = 0; k < sizeof names / sizeof names[0]; k++)
                    if (!strcmp(name, names[k])) {
                        items[nitems].a = (uint32_t)a;
                        items[nitems].b = (uint32_t)b;
                        items[nitems].kind = (uint8_t)k;
                        items[nitems].value = (int16_t)value;
                        nitems++;
                        break;
                    }
            }
            const char *e = strchr(p, ';');
            if (!e) break;
            p = e + 1;
        }
        parsed = script;
    }
    uint8_t buttons = 0xFF, game = 0xFF, adc[3] = { 0x80, 0, 0 };
    for (uint32_t i = 0; i < nitems; i++) {
        const script_item_t *it = &items[i];
        if (frame < it->a || frame > it->b) continue;
        int value = it->value;
        switch (it->kind) {
        case SI_COIN: if (value) buttons &= ~1; break;
        case SI_START: if (value) buttons &= ~(1 << 4); break;
        case SI_SERVICE: if (value) buttons &= ~(1 << 2); break;
        case SI_TEST: if (value) buttons &= ~(1 << 3); break;
        case SI_BIT: if (value >= 0 && value < 8) buttons &= ~(1 << value); break;
        case SI_VIEW: if (value) game &= ~(1 << 0); break;
        case SI_SIREN: if (value) game &= ~(1 << 1); break;
        case SI_GBIT: if (value >= 0 && value < 8) game &= ~(1 << value); break;   /* any game button */
        case SI_STEER: adc[0] = (uint8_t)value; break;
        case SI_ACCEL: adc[1] = (uint8_t)value; break;
        case SI_BRAKE: adc[2] = (uint8_t)value; break;
        }
    }
    g_input_buttons = buttons;
    g_input_game = game;
    g_adc[0] = adc[0]; g_adc[1] = adc[1]; g_adc[2] = adc[2];
}


/* ---- dispatch */
static const ppc_func_entry_t *find_func(uint32_t target);
/* find_func's direct-mapped cache (indirect calls repeat a lot). Misses are cached too (key = target | 1,
   e = NULL): lr_jump asks for return addresses of outer frames, which are no function's entry, and
   searched the table on every unwind. 512 slots by (target >> 2) & 511 put targets 2 KB apart in one slot */
static struct { uint32_t key; const ppc_func_entry_t *e; } ff_cache[4096];
static inline unsigned ff_hash(uint32_t target) { return ((target >> 2) ^ (target >> 14)) & 4095; }
void call_indirect(cpu_t *c, uint32_t target)
{
    /* the program's ROM original (the boot code copies 0x180000 bytes from 0xFFC80000 to 0): test
       mode calls a routine through its ROM address (0xFFCAC018 = 0x2C018) */
    if (target - 0xFFC80000u < 0x180000u)
        target -= 0xFFC80000u;
    {   /* the cache's hit inline (object handlers and tasks are dispatched here) */
        const unsigned h = ff_hash(target);
        const ppc_func_entry_t *e = ff_cache[h].e;
        if (__builtin_expect(ff_cache[h].key == (target | 1u) && e != NULL, 1)) {
            e->fn(c);
            return;
        }
    }
    const ppc_func_entry_t *e = find_func(target);   /* cached (was a binary search per call) */
    if (e) {
        e->fn(c);
        return;
    }
    if (target < 0x180000u && mem_r32(target) == 0x4E800020u)
        return;   /* an empty function (a lone blr) used as a callback */
    rt_fatal(c, "call_indirect: no function at %08X (lr %08X)\n", target, c->lr);
}

static const ppc_func_entry_t *find_func(uint32_t target)
{
    unsigned h = ff_hash(target);   /* the cache (ff_cache, above) in front of the binary search */
    if (ff_cache[h].key == (target | 1u))
        return ff_cache[h].e;
    unsigned lo = 0, hi = ppc_func_count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (ppc_func_table[mid].addr < target)
            lo = mid + 1;
        else
            hi = mid;
    }
    const ppc_func_entry_t *e = (lo < ppc_func_count && ppc_func_table[lo].addr == target) ? &ppc_func_table[lo] : NULL;
    ff_cache[h].key = target | 1u;
    ff_cache[h].e = e;
    return e;
}

uint32_t g_unwind;
void lr_jump(cpu_t *c)
{
    const ppc_func_entry_t *e = find_func(c->lr);
    if (e) {
        e->fn(c);   /* computed jump through LR: run the target, then return in its place */
        return;
    }
    g_unwind = c->lr;   /* a return address of an outer frame: unwind the C calls to it */
    {
        static unsigned n;
        if (n++ < 40 || getenv("ECA_LOG_UNWIND"))
            rt_log("unwind to %08X (r1 %08X, from %08X)\n", c->lr, c->r[1], g_where);
    }
}

void unsupported(cpu_t *c, uint32_t addr, uint32_t word)
{
    rt_fatal(c, "unsupported instruction %08X at %08X\n", word, addr);
}

/* ---- timebase and decrementer: the 603's timebase runs at bus clock / 4 (66 MHz / 4) */
#define TB_HZ 16666666ull
uint32_t timebase(cpu_t *c, int upper)
{
    (void)c;
    uint64_t t = rt_time_us() * (TB_HZ / 1000000ull);
    return upper ? (uint32_t)(t >> 32) : (uint32_t)t;
}
static uint64_t dec_set_us;
static uint32_t dec_set_val;
uint32_t spr_read(cpu_t *c, int spr)
{
    switch (spr) {
    case 22: {   /* DEC */
        uint64_t ticks = (rt_time_us() - dec_set_us) * (TB_HZ / 1000000ull);
        uint32_t d = dec_set_val - (uint32_t)ticks;
        /* a negative DEC is a pending decrementer exception: raise the line so the next poll
           delivers it (the frame sync spins on DEC until the handler reloads it) */
        if ((int32_t)d < 0 && !in_irq && (c->msr & 0x8000))
            g_irq_line = 1;
        return d;
    }
    case 26: return c->srr0;
    case 27: return c->srr1;
    case 272: case 273: case 274: case 275: return c->sprg[spr - 272];
    case 287: return 0x00071202;   /* PVR, as Supermodel reports it */
    default:
        if (rt_log_level)
            rt_log("mfspr %d\n", spr);
        return 0;
    }
}
void spr_write(cpu_t *c, int spr, uint32_t v)
{
    switch (spr) {
    case 22:
#ifdef ECA_DECLOG
        {   /* each change of the value the game programs (its frame tick) */
            static uint32_t last = 1;
            if (v != 0x7FFFFFFFu && v != last) { rt_log("DEC <- %08X at frame %u\n", v, g_r3d_frames); last = v; }
        }
#endif
        dec_set_val = v; dec_set_us = rt_time_us();
        /* the vblank handler writes DEC = 0 (or our fixed tick, 1) to start the frame tick at once.
           Under a microsecond counts as due now: DEC = 1 read as "not yet" for the rest of the
           microsecond, the frame sync found nothing pending and yielded the CPU, and the renderer's
           time slice (~8 ms) went by before the game saw its tick: about half the game's speed */
        dec_armed = (int32_t)v <= (int32_t)(TB_HZ / 1000000ull);
        if (dec_armed) { dec_set_val = 0xFFFFFFFFu; update_irq_line(c); }
        break;
    case 26: c->srr0 = v; break;
    case 27: c->srr1 = v; break;
    case 272: case 273: case 274: case 275: c->sprg[spr - 272] = v; break;
    default: break;   /* BATs, HID0, etc.: no effect here */
    }
}
void msr_changed(cpu_t *c)
{
    update_irq_line(c);
}
void syscall(cpu_t *c)
{
    rt_fatal(c, "sc at lr %08X\n", c->lr);
}

/* ---- interrupts: external (0x500) and decrementer (0x900) handlers are recompiled functions */
extern void f_00000500(cpu_t *c);
extern void f_00000900(cpu_t *c);

uint32_t g_irq_calls, g_irq_delivered, g_irq_sound;
#ifdef DECOMP_SWITCH
int g_irq_hold;   /* differential tests: no interrupts while a function runs twice */
#endif
static void irq_bank_changed(uint32_t bank0, uint32_t bstate0);
void irq_deliver(cpu_t *c)
{
#ifdef DECOMP_SWITCH
    if (g_irq_hold) {   /* a differential test holds interrupts; one that waits for them gets them after 20 ms */
        extern uint64_t g_irq_hold_until;
        extern uint64_t host_wall_us(void);
        if (host_wall_us() < g_irq_hold_until) return;
        extern void *g_shadow_jmp;   /* the decompiled test run: abandon it (its state is discarded) */
        extern void shadow_abort(void);
        if (g_shadow_jmp) shadow_abort();
        g_irq_hold = 0;
        g_irq_hold_until = 0;   /* tells the test its comparison is void */
    }
#endif
    g_irq_calls++;
#ifdef ECA_POLL_TIMER
    update_irq_line(c);   /* a timer poke: back to the real line */
#endif
    if (in_irq)
        return;   /* nested: nothing can be delivered until the handler returns */
    if (sound_hold && --sound_hold == 0)
        sound_irq_update();
    static uint32_t dump_at = 1;
    if (dump_at == 1)
        dump_at = getenv("ECA_DUMP_AT") ? (uint32_t)strtoul(getenv("ECA_DUMP_AT"), NULL, 16) : 0;
    if (dump_at && g_where == dump_at) {
        rt_log("reached loop at %08X: r3=%08X r4=%08X lr=%08X r31=%08X f0=%g f1=%g f13=%g\n", dump_at, c->r[3], c->r[4],
               c->lr, c->r[31], c->f[0], c->f[1], c->f[13]);
        trace_dump();
        dump_at = 0;
    }
    rt_poll_frame();   /* platform: raise the frame IRQs on time */
    if (in_irq || !(c->msr & 0x8000))
        return;
    /* the game busy-waits for its frame tick here (frame sync 0xB5538): when nothing is due, give
       the time to other threads (the renderer) instead of spinning */
    if (AT_FRAME_SYNC(g_where) && !dec_armed && !((irq_enable & irq_pending) || nmi_line) && (int32_t)spr_read(c, 22) >= 0) {
        rt_idle();
        return;
    }
    if (dec_armed || (int32_t)spr_read(c, 22) < 0) {   /* decrementer exception: the handler reloads DEC */
#ifdef ECA_PACETRACE
        pt_rec(1, g_where);
#endif
        dec_armed = 0;
        uint32_t msr = c->msr, srr0 = c->srr0, srr1 = c->srr1;
        in_irq = 1;
        g_irq_line = 0;
        c->srr1 = msr;
        c->msr &= ~0x8000u;
        spr_write(c, 22, 0x7FFFFFFFu);   /* in case the handler does not reload it */
        f_00000900(c);
        g_unwind = 0;
        c->msr = msr;
        c->srr0 = srr0;
        c->srr1 = srr1;
        in_irq = 0;
        update_irq_line(c);
    }
    if ((irq_enable & irq_pending) || nmi_line) {
#ifdef ECA_PACETRACE
        pt_rec(2 | (irq_enable & irq_pending) << 8 | nmi_line << 16, g_where);
#endif
        uint32_t msr = c->msr, srr0 = c->srr0, srr1 = c->srr1;
        in_irq = 1;
        g_irq_line = 0;
        g_irq_delivered++;
        if (irq_pending & irq_enable & 0x40) g_irq_sound++;
        call_log_irq(1);
        c->srr1 = msr;
        c->msr &= ~0x8000u;
        uint32_t bank0 = g_crom_bank, bstate0 = mem_r8(0x1E0061u);
        f_00000500(c);
        if (__builtin_expect(g_crom_bank != bank0, 0))
            irq_bank_changed(bank0, bstate0);
        g_unwind = 0;
        c->msr = msr;
        c->srr0 = srr0;
        c->srr1 = srr1;
        in_irq = 0;
        update_irq_line(c);
    }
}

/* an interrupt handler that leaves another banked-CROM page selected than the code it interrupted
   had (the tilemap_copy hang): counted and logged */
uint32_t g_irq_bank_changes;
static void irq_bank_changed(uint32_t bank0, uint32_t bstate0)
{
    if (g_irq_bank_changes++ < 20)
        rt_diag("irq: bank register %X -> %X (state %02X -> %02X), interrupted at %08X\n", bank0, g_crom_bank,
               bstate0, mem_r8(0x1E0061u), g_where);
}

void rt_boot(cpu_t *c)
{
    g_cpu = c;
    memset(c, 0, sizeof(*c));
#ifdef ECA_PAGED
    ram_pages_init();
#endif
    pci_init();
    eeprom_load(NULL);
    crypto_init(0x2923AA91u, security_ram_read);   /* eca's security key (Supermodel Games.xml) */
    crypto_reset();
    jtag_init();
    r3d_init();
    /* the boot ROM copies the program image (CROM 0x480000, 1.5 MB) to RAM 0 */
    for (uint32_t a = 0; a < 0x180000u; a += 4)
        mem_w32(a, rom_r32(0xFFC80000u + a));
    mem_w32(0x245E4, 0x60000000u);   /* network check patch, as in tools/ppc2c.py */
    /* what the boot ROM leaves in low RAM after its PCI set-up: the CPU version and the bridge
       configuration (0xD329C skips its own PCI probe when 0x80 matches the PVR) */
    mem_w32(0x80, 0x00071202u);
    mem_w32(0x84, 0x0002FF00u);
    extern void f_00000100(cpu_t *c);
    f_00000100(c);          /* sets r13 and SRR0/SRR1, ends with rfi */
    c->msr = c->srr1;
    rt_log("boot: entering %08X (r13 %08X, msr %08X)\n", c->srr0, c->r[13], c->msr);
    call_indirect(c, c->srr0);
    rt_log("boot: main returned (g_unwind %08X, lr %08X, r1 %08X)\n", g_unwind, c->lr, c->r[1]);
}

/* 0xD7548 (kernel panic: report, then blink the code on the board LED forever), when the board
   check 0xD5E70 calls it: that check compares the Real3D ASICs' JTAG ID codes (and more) with the
   arcade board's, which only matters on the arcade hardware. Here the call returns and the check
   goes on, logged once per code. (A failed check on the Dreamcast also means decompiled code
   computed something differently there: the JTAG path 0xC46C4-0xC5AD8.) */
int hle_board_check(cpu_t *c)
{
    static uint32_t seen[8];
    if (c->lr < 0xD5E70u || c->lr >= 0xD6694u)
        return 0;   /* any other panic: the original */
    for (int i = 0; i < 8; i++) {
        if (seen[i] == c->r[3] + 1u) break;
        if (!seen[i]) {
            seen[i] = c->r[3] + 1u;
            rt_log("board check: code %02X at %08X skipped (no arcade board)\n", (unsigned)c->r[3], (unsigned)c->lr);
            break;
        }
    }
    return 1;
}


