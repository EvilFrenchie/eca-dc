/* Input board (F0040000): input banks, active-low buttons, ADC (steering / accelerator / brake),
 * and the 93C46 serial EEPROM (64 x 16-bit) bit-banged through register 0:
 * bit 6 = chip select, bit 7 = clock, bit 5 = data in; data out is bit 5 of register 4 in bank 1. */
#include <string.h>
#include "hw.h"

static uint8_t input_bank, adc_channel;
uint8_t g_input_buttons = 0xFF;          /* bank 0: coin, test, service, start (active low) */
uint8_t g_input_game = 0xFF;             /* register 8: game buttons (siren, gear, view) */
uint8_t g_adc[8] = { 0x80, 0x00, 0x00 }; /* steering, accelerator, brake */

/* ---- 93C46 */
static uint16_t ee_mem[64];
static int ee_cs, ee_clk, ee_do = 1, ee_state, ee_bits, ee_write_enable;
static uint32_t ee_shift;
static uint16_t ee_out;
static uint8_t ee_addr, ee_op;
enum { EE_IDLE, EE_CMD, EE_DATA, EE_READ };

void eeprom_load(const uint16_t *words)
{
    if (words)
        memcpy(ee_mem, words, sizeof ee_mem);
    else
        memset(ee_mem, 0xFF, sizeof ee_mem);
}
const uint16_t *eeprom_words(void) { return ee_mem; }

static void ee_finish_data(void)
{
    if (!ee_write_enable)
        return;
    if (ee_op == 1)
        ee_mem[ee_addr] = (uint16_t)ee_shift;
    else   /* WRAL */
        for (int i = 0; i < 64; i++) ee_mem[i] = (uint16_t)ee_shift;
}

static void ee_clock(int di)
{
    switch (ee_state) {
    case EE_IDLE:
        if (di) { ee_state = EE_CMD; ee_bits = 0; ee_shift = 0; }
        break;
    case EE_CMD:
        ee_shift = (ee_shift << 1) | (uint32_t)di;
        if (++ee_bits == 8) {
            ee_op = (uint8_t)(ee_shift >> 6);
            ee_addr = (uint8_t)(ee_shift & 63);
            ee_bits = 0;
            ee_shift = 0;
            switch (ee_op) {
            case 2: ee_out = ee_mem[ee_addr]; ee_state = EE_READ; ee_do = 0; break;   /* dummy 0 first */
            case 1: ee_state = EE_DATA; break;
            case 3: if (ee_write_enable) ee_mem[ee_addr] = 0xFFFF; ee_state = EE_IDLE; ee_do = 1; break;
            default:
                switch (ee_addr >> 4) {
                case 3: ee_write_enable = 1; break;
                case 0: ee_write_enable = 0; break;
                case 2: if (ee_write_enable) memset(ee_mem, 0xFF, sizeof ee_mem); break;
                case 1: ee_op = 0; ee_state = EE_DATA; return;
                }
                ee_state = EE_IDLE;
                ee_do = 1;
            }
        }
        break;
    case EE_DATA:
        ee_shift = (ee_shift << 1) | (uint32_t)di;
        if (++ee_bits == 16) { ee_finish_data(); ee_state = EE_IDLE; ee_do = 1; }   /* programs instantly */
        break;
    case EE_READ:
        ee_do = (ee_out >> 15) & 1;
        ee_out <<= 1;
        if (++ee_bits == 16) {   /* sequential read continues with the next word */
            ee_bits = 0;
            ee_addr = (ee_addr + 1) & 63;
            ee_out = ee_mem[ee_addr];
        }
        break;
    }
}

static void ee_pins(int cs, int clk, int di)
{
    if (!cs) {
        ee_state = EE_IDLE;
        ee_do = 1;
    } else if (clk && !ee_clk) {
        ee_clock(di);
    }
    ee_cs = cs;
    ee_clk = clk;
}

uint8_t inputs_read(uint32_t reg)
{
    reg &= 0x3F;
    switch (reg) {
    case 0x00: return input_bank;
    case 0x04:
        if (!(input_bank & 1))
            return g_input_buttons;
        return (uint8_t)((0xFF & 0xDF) | (ee_do << 5));
    case 0x08: return g_input_game;
    case 0x3C: return g_adc[adc_channel++ & 7];
    default: return 0xFF;
    }
}

void inputs_write(uint32_t reg, uint8_t v)
{
    reg &= 0x3F;
    if (reg == 0x00) {
        ee_pins((v >> 6) & 1, (v >> 7) & 1, (v >> 5) & 1);
        input_bank = v;
    } else if (reg == 0x3C) {
        adc_channel = v & 7;
    }
}
