#include "decomp_rt.h"
/* 0x9AA1C copy_queue_run (each vblank): copies the queued ROM-to-device entries (TileGen palettes
   for 0x9A80C's tile sets). Its generated C, except that it empties the queue instead of stopping
   when a time-base budget runs out. The budget (0x1E0080, from the boot calibration at 0xD0510) is
   wall-clock time: the Model 3 copies a palette in microseconds, well inside it, but here each word
   costs far more and interrupts arrive on another clock, so the queue fell behind the pattern
   uploads and the attract's promo pictures showed with an earlier picture's palette. */

void copy_queue_run(void)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x9AA1C, DRET_ = 0x9AA1E };
    (void)0;
        uint32_t puVar1;
        uint32_t uVar2;
        uint32_t puVar3;
        uint32_t puVar4;
        int32_t iVar5;
        uint32_t uVar6;
        (iVar5 = (int32_t)(timebase(g_cpu, 0)));
        (uVar6 = (uint32_t)((iVar5 + RD32S(COPY_QUEUE_BUDGET))));
        (void)uVar6;
#ifdef ECA_TSLOG
        { extern uint32_t g_r3d_frames, g_irq_delivered; extern void rt_diag(const char *fmt, ...);
          if (RD32S(COPY_QUEUE_COUNT)) rt_diag("CQRUN %d entries f %u irq %u\n", RD32S(COPY_QUEUE_COUNT), g_r3d_frames, g_irq_delivered); }
#endif
        while (((uVar2 = (uint32_t)(timebase(g_cpu, 0))), RD32S(COPY_QUEUE_COUNT) != 0))
        {
            DPOLL();
            {
                WR32(COPY_QUEUE_COUNT, (RD32S(COPY_QUEUE_COUNT) + (-1)));
                (puVar3 = (uint32_t)(RD32((uint32_t)((0x2B03BCu + (uint32_t)(RD32(COPY_QUEUE_READ)) * 1u)))));
                (puVar4 = (uint32_t)(RD32((uint32_t)((0x2B03C0u + (uint32_t)(RD32(COPY_QUEUE_READ)) * 1u)))));
                (iVar5 = (int32_t)(RD32S((uint32_t)((0x2B03C4u + (uint32_t)(RD32(COPY_QUEUE_READ)) * 1u)))));
                (puVar1 = (uint32_t)((uint32_t)((0x2B03C8u + (uint32_t)(RD32(COPY_QUEUE_READ)) * 1u))));
                WR32(COPY_QUEUE_READ, ((RD32(COPY_QUEUE_READ) + 0x10) & 0x7ff));
                RCALL(g_cpu->r[3] = (uint32_t)(RD32(puVar1)); g_cpu->lr = DRET_; rom_bank_select_ppc(g_cpu);, g_cpu->r[3]);
                do
                {
                    DPOLL();
                    {
                        (puVar3 = (uint32_t)((puVar3 + (uint32_t)(1) * 2u)));
                        WR32(puVar4, ((((uint32_t)(RD16(puVar3))) << 0x18) | ((RD16(puVar3) & 0xff00) << 8)));
                        (puVar4 = (uint32_t)((puVar4 + (uint32_t)(1) * 4u)));
                        (iVar5 = (int32_t)((iVar5 + (-1))));
                    }
                } while ((iVar5 != 0));
            }
        }
        RCALL(g_cpu->r[3] = (uint32_t)(4); g_cpu->lr = DRET_; rom_bank_select_ppc(g_cpu);, g_cpu->r[3]);
        return;
    }

void DECOMP_BRIDGE(f_0009AA1C)(cpu_t *c)
{
    TRACE_ENTER(c, 0x9AA1Cu);
    copy_queue_run();
}
