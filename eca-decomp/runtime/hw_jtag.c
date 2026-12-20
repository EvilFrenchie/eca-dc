/* Real3D JTAG scan chain (system register 0x0C: TCK bit 6, TMS bit 2, TDI bit 5, TRST bit 7;
 * TDO at register 0x10 bit 5). The game reads the ASIC ID codes at boot and refuses to run on an
 * unknown board. Step 2.1 chain (17 devices): Jupiter, Mercury, Venus, Earth, 3D-RAM, Mars, Mars,
 * 3D-RAM x3, Earth, 3D-RAM, Mars, Mars, 3D-RAM x3. ASICs: 5-bit IR, IDCODE (3), MODEWORD (8),
 * Mercury memory configuration (9, 57 bits); 3D-RAM: 4-bit IR, always BYPASS. */
#include <string.h>
#include "hw.h"

#define MAXBITS 64
typedef struct {
    int asic;              /* 0 = 3D-RAM */
    uint32_t idcode;
    uint8_t ir;
    uint32_t modeword;
    uint64_t memcfg;       /* Mercury instruction 9 */
    uint8_t bits[MAXBITS]; /* shift register, bit 0 shifts out first */
    int size;
} jdev_t;

static jdev_t dev[17];
static int state, last_tck, tdo;

enum { TLR, RTI, SELDR, CAPDR, SHDR, EX1DR, PAUSEDR, EX2DR, UPDR, SELIR, CAPIR, SHIR, EX1IR, PAUSEIR, EX2IR, UPIR };
static const int fsm[16][2] = {
    { RTI, TLR }, { RTI, SELDR }, { CAPDR, SELIR }, { SHDR, EX1DR }, { SHDR, EX1DR }, { PAUSEDR, UPDR },
    { PAUSEDR, EX2DR }, { SHDR, UPDR }, { RTI, SELDR }, { CAPIR, TLR }, { SHIR, EX1IR }, { SHIR, EX1IR },
    { PAUSEIR, UPIR }, { PAUSEIR, EX2IR }, { SHIR, UPIR }, { RTI, SELDR },
};

static void load(jdev_t *d, uint64_t v, int size)
{
    d->size = size;
    for (int i = 0; i < size && i < MAXBITS; i++)
        d->bits[i] = (v >> i) & 1;
}
static uint64_t value(const jdev_t *d)
{
    uint64_t v = 0;
    for (int i = 0; i < d->size && i < 64; i++)
        v |= (uint64_t)d->bits[i] << i;
    return v;
}
static void dev_reset(jdev_t *d)
{
    if (d->asic) { d->ir = 3; load(d, d->idcode, 32); }
    else { d->ir = 15; load(d, 0, 1); }
}
static void capture_dr(jdev_t *d)
{
    if (!d->asic) { load(d, 0, 1); return; }
    switch (d->ir) {
    case 3: load(d, d->idcode, 32); break;
    case 8: load(d, d->modeword, 32); break;
    case 9: if (d->asic == 2) { load(d, d->memcfg, 57); break; } /* fall through */
    default: load(d, 0, 1); break;
    }
}
static void update_dr(jdev_t *d)
{
    if (!d->asic) return;
    if (d->ir == 8) d->modeword = (uint32_t)value(d);
    else if (d->ir == 9 && d->asic == 2) d->memcfg = value(d) & ((1ull << 57) - 1);
}
static int shift(jdev_t *d, int tdi)
{
    int out = d->bits[0];
    memmove(d->bits, d->bits + 1, (size_t)(d->size - 1));
    d->bits[d->size - 1] = (uint8_t)tdi;
    return out;
}

void jtag_init(void)
{
    static const uint32_t ids[9] = { 0x516c7057, 0x416c3057, 0x316c4057, 0x516c5057, 0x316c6057, 0x316c6057,
                                     0x516c5057, 0x316c6057, 0x316c6057 };
    /* chain order: J, Me, V, E0, R, Ma00, Ma01, R, R, R, E1, R, Ma10, Ma11, R, R, R */
    static const int asic_at[17] = { 1, 2, 1, 1, 0, 1, 1, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0 };
    int k = 0;
    for (int i = 0; i < 17; i++) {
        memset(&dev[i], 0, sizeof dev[i]);
        dev[i].asic = asic_at[i];
        if (dev[i].asic)
            dev[i].idcode = ids[k++];
        dev_reset(&dev[i]);
    }
    state = TLR;
}

static void rising(int tms, int tdi)
{
    switch (state) {
    case TLR: for (int i = 0; i < 17; i++) dev_reset(&dev[i]); break;
    case CAPDR: for (int i = 0; i < 17; i++) capture_dr(&dev[i]); break;
    case CAPIR:
        for (int i = 0; i < 17; i++) {
            if (dev[i].asic) load(&dev[i], 1, 5);
            else load(&dev[i], 9, 4);
        }
        break;
    case SHDR: case SHIR:
        for (int i = 0; i < 17; i++) tdi = shift(&dev[i], tdi);
        break;
    default: break;
    }
    state = fsm[state][tms ? 1 : 0];
}
static void falling(void)
{
    switch (state) {
    case SHDR: case SHIR: tdo = dev[16].bits[0]; break;
    case UPDR: for (int i = 0; i < 17; i++) update_dr(&dev[i]); break;
    case UPIR: for (int i = 0; i < 17; i++) dev[i].ir = (uint8_t)value(&dev[i]); break;
    default: break;
    }
}

void jtag_write(uint8_t v)
{
    int tck = (v >> 6) & 1, tms = (v >> 2) & 1, tdi = (v >> 5) & 1, trst = (v >> 7) & 1;
    if (!trst) {
        for (int i = 0; i < 17; i++) dev_reset(&dev[i]);
        return;
    }
    if (tck == last_tck)
        return;
    last_tck = tck;
    if (tck) rising(tms, tdi);
    else falling();
}
int jtag_tdo(void) { return tdo; }
