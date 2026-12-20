#pragma once
#include <stdint.h>
uint8_t inputs_read(uint32_t reg);
void inputs_write(uint32_t reg, uint8_t v);
void eeprom_load(const uint16_t *words);
const uint16_t *eeprom_words(void);
extern uint8_t g_input_buttons, g_input_game, g_adc[8];
/* 315-5881 security device (hw_crypto.c) */
void crypto_init(uint32_t key, uint16_t (*read_ram)(uint32_t));
void crypto_reset(void);
uint16_t crypto_decrypt(uint8_t **base);
void crypto_set_address_low(uint16_t data);
void crypto_set_address_high(uint16_t data);
void crypto_set_subkey(uint16_t data);
/* Real3D JTAG scan chain (hw_jtag.c) */
void jtag_init(void);
void jtag_write(uint8_t v);
int jtag_tdo(void);
/* Real3D bus interface (hw_real3d.c) */
void r3d_init(void);
int r3d_handles(uint32_t a);
uint32_t r3d_read(uint32_t a, int size);
void r3d_write(uint32_t a, uint32_t v, int size);
void r3d_flip_ping_pong(void);
void r3d_frame_trigger(void);   /* platform: a frame is complete (rt / renderer) */
extern uint32_t g_r3d_frames;
uint32_t r3d_word(int region, uint32_t i);            /* 0 = culling low, 1 = culling high, 2 = polygon RAM */
const uint32_t *r3d_page(int region, uint32_t page);  /* 64 KB page (zeros if never written) */
/* Real3D texture uploads (hw_real3d.c): records, looked up by the renderer */
#define R3D_MAX_UPLOADS 512   /* records, reused once no cell points at them (live ones: tens) */
typedef struct {
    uint32_t header, x, y, w, h, page, sixteen;
    uint32_t from_vrom, vrom;   /* source: 1 = VROM word address; 2 = banked CROM word index (FIFO data
                                   DMA'd from the banked ROM, not copied); 0 = a copy of FIFO words */
    uint32_t rom_swap;          /* from_vrom 2: the words arrive byte-swapped */
    uint32_t *data;
    uint32_t gen;
    uint32_t data_bytes;
    volatile uint32_t last_used;   /* the Real3D frame the renderer last looked it up (r3d_tex_reclaim) */
} r3d_tex_upload_t;
/* frees the copied FIFO data of uploads not looked up for min_age frames, oldest first, until want
   bytes are freed; returns the bytes freed (the renderer's thread: the data's only reader) */
uint32_t r3d_tex_reclaim(uint32_t min_age, uint32_t want);
const r3d_tex_upload_t *r3d_tex_lookup(uint32_t page, uint32_t x, uint32_t y);
extern uint32_t g_tex_generation;
/* TileGen (rt.c): registers (CPU values, index = offset / 4), VRAM bytes, change flag */
extern uint32_t g_tilegen_regs[64];
extern volatile int g_tilegen_dirty;
const uint8_t *tilegen_vram(void);
void tilegen_compose(uint16_t *out512, int above);
void tilegen_compose_rows(uint16_t *out512, int above, int y0, int y1);   /* rows y0..y1-1 */   /* tilegen.c: 496x384 into a 512-wide ARGB1555 image */

int r3d_fast_w32(uint32_t a, uint32_t v);   /* hw_real3d.c: direct store into Real3D memory */
uint32_t *r3d_fast_run(uint32_t a, uint32_t n);   /* hw_real3d.c: n words in one allocated page, or 0 */
void r3d_mem_stats(uint32_t *lo, uint32_t *hi, uint32_t *poly);
extern uint32_t g_tex_data_bytes;
extern uint32_t g_tilegen_pal_bits[1024];
void tilegen_palette_preview(uint32_t index, uint32_t c);   /* tilegen.c: a queued palette entry, shown before it lands */
extern volatile uint64_t g_tilegen_cells[4][64];   /* rt.c: changed name entries per layer, tilemap row and column */
extern volatile int g_tilegen_full;
extern volatile uint32_t g_tilegen_patdirty[1024];   /* rt.c: tile patterns written (32-byte units) */
extern volatile int g_tilegen_pat_changed;
int tilegen_dirty_cols(uint16_t cols[2][48]);   /* tilegen.c: per side and 8-line row, the 32-pixel columns to recompose */
void tilegen_compose_cols(uint16_t *out512, int above, int y0, int y1, int x0, int x1);   /* rows y0..y1-1, pixels x0..x1-1 only */
int tilegen_simple_side(int above, int layers[2]);   /* tilegen.c: PVR-tile drawing support */
uint32_t tilegen_scroll(int layer);
int tilegen_side_used(int above);   /* tilegen.c: any enabled layer on that side of the 3D */
int tilegen_fourbit(int layer);
uint32_t tilegen_entry(int layer, uint32_t tx, uint32_t ty);
int tilegen_tile_pixels(uint32_t e, int fourbit, uint16_t out[64]);
extern volatile uint32_t g_tilegen_gen;   /* rt.c: bumped by pattern and palette writes */   /* tilegen.c: 32-line screen strips to recompose (bit per strip) */   /* rt.c: which palette entries were written */
extern volatile int g_tilegen_pal_dirty;   /* rt.c: palette memory written since the last conversion */
