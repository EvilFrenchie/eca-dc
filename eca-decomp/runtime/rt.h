#pragma once
#include <stddef.h>
#include <stdint.h>
#include "cpu.h"
#include "platform.h"   /* the platform's hooks and the runtime calls it makes */
extern uint32_t *g_crom, *g_crom_banked;
extern size_t g_crom_banked_words;
uint32_t rt_banked_offset(uint32_t a);   /* banked CROM byte offset of a CPU address, 0xFFFFFFFF outside the window */

/* the game's frame-sync wait loops: the platform raises vblank when the game reaches one.
   0xB5538 waits for the decrementer tick, 0xB5508 for the vblank counter, and 0x9A948 (queueing a
   ROM-to-device copy) waits for room in its 128-entry queue, which the vblank work drains */
#define AT_FRAME_SYNC(w) ((w) == 0xB5580u || (w) == 0xB5514u || (w) == 0x9A98Cu)
