/* 0xDC164, the object list runner (calls each entry's handler with its argument): its generated C,
   plus two hooks.
   - ECA_TPROF_TASKS: the handler being run, for the sampling profiler.
   - ECA_SKIP_DRAW: on a step whose frame will not be drawn (skipdraw_now, rt.c), the handlers that
     only draw (matrices, Real3D nodes through 0xD00E8) are not called; those that also keep state
     run that part here (nd_*: the generated C of the state part, unchanged). Checked on the host
     with every other step skipped (ECA_SKIPDRAW=2): the drawn frames' model draws, transforms and
     polygon RAM, and all game RAM outside the scene buffers, stay identical through attract 3900
     and play 6000. Not 0x6D3E0 (characters): its skinned meshes carry state from frame to frame,
     so a skipped deformation changes the next drawn pose. */
#include "decomp_rt.h"

#ifdef ECA_SKIP_DRAW
/* 0xC1EA0 (sprite: animation counter, then matrix and node): the counter */
static void nd_C1EA0(int32_t param_1)
    {
    GBASE(param_1, 72, 132);
        int32_t iVar1;
        uint32_t piVar2;
        if ((BRD32S(bp_param_1, 128, (uint32_t)((param_1 + 0x80))) != 0))
            {
                (iVar1 = (int32_t)((BRD32S(bp_param_1, 124, (uint32_t)((param_1 + 0x7c))) + 1)));
                BWR32(bp_param_1, 124, (uint32_t)((param_1 + 0x7c)), iVar1);
                if ((BRD32S(bp_param_1, 128, (uint32_t)((param_1 + 0x80))) == 3))
                    {
                        (piVar2 = (uint32_t)((uint32_t)(RD32((0x17083Cu + (uint32_t)((BRD32S(bp_param_1, 116, (uint32_t)((param_1 + 0x74))) * 3)) * 4u)))));
                    }
                else
                    {
                        (piVar2 = (uint32_t)((uint32_t)(RD32((0x170838u + (uint32_t)((BRD32S(bp_param_1, 116, (uint32_t)((param_1 + 0x74))) * 3)) * 4u)))));
                    }
                if ((RD32S(piVar2) <= iVar1))
                    {
                        BWR32(bp_param_1, 124, (uint32_t)((param_1 + 0x7c)), 0);
                    }
            }
    }

/* 0x1B5AC (object model: ends its task when its sequence is over, then matrix and node): the end */
static void nd_1B5AC(int32_t param_1)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x1B5AC, DRET_ = 0x1B5AE };
    GBASE(param_1, 64, 96);
    GFRAME(16);
        if ((RD32S((uint32_t)((RD32S(BRD32(bp_param_1, 64, (uint32_t)((param_1 + 0x40)))) + 8))) == 0))
            {
                RCALL( g_cpu->lr = DRET_; f_000D806C(g_cpu);, g_cpu->r[3]);
            }
    }

/* 0x16788 (animated model: frame index, billboard angles, then its matrix and node): the state part */
static void nd_16788(int32_t param_1)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x16788, DRET_ = 0x1678A };
    GBASE(param_1, 20, 376);
    GFRAME(64);
        int16_t sVar1;
        uint16_t uVar2;
        int32_t iVar3;
        uint32_t uVar4;
        (iVar3 = (int32_t)(BRD32S(bp_param_1, 220, (uint32_t)((param_1 + 0xdc)))));
        if ((iVar3 == 2))
            {
                (sVar1 = (int16_t)(RD16S((uint32_t)(((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 2) + RD32S((uint32_t)((BRD32S(bp_param_1, 340, (uint32_t)((param_1 + 0x154))) + 4))))))));
                (iVar3 = (int32_t)((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) + 1)));
                BWR32(bp_param_1, 212, (uint32_t)((param_1 + 0xd4)), iVar3);
                BWR32(bp_param_1, 20, (uint32_t)((param_1 + 0x14)), ((int32_t)(sVar1)));
                if ((RD32S(BRD32(bp_param_1, 340, (uint32_t)((param_1 + 0x154)))) <= iVar3))
                    {
                        LAB_000168a4:
                        BWR32(bp_param_1, 212, (uint32_t)((param_1 + 0xd4)), 0);
                    }
            }
        else
            if ((iVar3 < 3))
                {
                    if ((iVar3 == 1))
                        {
                            (sVar1 = (int16_t)(RD16S((uint32_t)(((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 2) + RD32S((uint32_t)((BRD32S(bp_param_1, 340, (uint32_t)((param_1 + 0x154))) + 4))))))));
                            (iVar3 = (int32_t)((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) + 1)));
                            BWR32(bp_param_1, 212, (uint32_t)((param_1 + 0xd4)), iVar3);
                            BWR32(bp_param_1, 20, (uint32_t)((param_1 + 0x14)), ((int32_t)(sVar1)));
                            if ((RD32S(BRD32(bp_param_1, 340, (uint32_t)((param_1 + 0x154)))) <= iVar3))
                                {
                                    BWR32(bp_param_1, 220, (uint32_t)((param_1 + 0xdc)), 0);
                                }
                        }
                }
            else
                if ((iVar3 == 3))
                    {
                        (uVar4 = (uint32_t)(RD32((uint32_t)(((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 8) + BRD32S(bp_param_1, 344, (uint32_t)((param_1 + 0x158))))))));
                        (iVar3 = (int32_t)((BRD32S(bp_param_1, 216, (uint32_t)((param_1 + 0xd8))) + 1)));
                        BWR32(bp_param_1, 216, (uint32_t)((param_1 + 0xd8)), iVar3);
                        BWR32(bp_param_1, 20, (uint32_t)((param_1 + 0x14)), uVar4);
                        if ((RD32S((uint32_t)((((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 8) + BRD32S(bp_param_1, 344, (uint32_t)((param_1 + 0x158)))) + 4))) < iVar3))
                            {
                                BWR32(bp_param_1, 212, (uint32_t)((param_1 + 0xd4)), (BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) + 1));
                                BWR32(bp_param_1, 216, (uint32_t)((param_1 + 0xd8)), 0);
                                if ((RD32S((uint32_t)(((BRD32S(bp_param_1, 212, (uint32_t)((param_1 + 0xd4))) * 8) + BRD32S(bp_param_1, 344, (uint32_t)((param_1 + 0x158)))))) == 0))
                                    { DPOLL(); goto LAB_000168a4; }
                            }
                    }
        (iVar3 = (int32_t)(BRD32S(bp_param_1, 248, (uint32_t)((param_1 + 0xf8)))));
        if ((iVar3 == 3))
            {
                        WRF32((sp0_ + (uint32_t)-40), (BRDF32(bp_param_1, 116, (uint32_t)((param_1 + 0x74))) - BRDF32(bp_param_1, 200, (uint32_t)((param_1 + 200)))));
                        WRF32((sp0_ + (uint32_t)-36), (BRDF32(bp_param_1, 120, (uint32_t)((param_1 + 0x78))) - BRDF32(bp_param_1, 204, (uint32_t)((param_1 + 0xcc)))));
                        WRF32((sp0_ + (uint32_t)-32), (BRDF32(bp_param_1, 124, (uint32_t)((param_1 + 0x7c))) - BRDF32(bp_param_1, 208, (uint32_t)((param_1 + 0xd0)))));
                        RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-40)); g_cpu->lr = DRET_; vec_hook_ppc(g_cpu);, g_cpu->r[3]);
                        WRF32((sp0_ + (uint32_t)-56), RDF32((sp0_ + (uint32_t)-40)));
                        WRF32(((sp0_ + (uint32_t)-48) + (uint32_t)(0) * 4u), RDF32((sp0_ + (uint32_t)-32)));
                        WRF32((sp0_ + (uint32_t)-52), RDF32((sp0_ + (uint32_t)-36)));
                        RCALL(g_cpu->r[3] = (uint32_t)((sp0_ + (uint32_t)-24)); g_cpu->r[4] = (uint32_t)((sp0_ + (uint32_t)-20)); g_cpu->f[1] = (fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-40))))); g_cpu->f[2] = (fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-36))))); g_cpu->f[3] = (fpr_t)(((double_t_)(RDF32((sp0_ + (uint32_t)-32))))); g_cpu->lr = DRET_; vec_to_angles_ppc(g_cpu);, g_cpu->r[3]);
                        BWR32(bp_param_1, 132, (uint32_t)((param_1 + 0x84)), (BRD32S(bp_param_1, 132, (uint32_t)((param_1 + 0x84))) + (IDIV(((int32_t)(((int16_t)(((RD16S((sp0_ + (uint32_t)-18)) + ((int16_t)(BRD32(bp_param_1, 328, (uint32_t)((param_1 + 0x148)))))) - ((int16_t)(BRD32S(bp_param_1, 132, (uint32_t)((param_1 + 0x84)))))))))), BRD32S(bp_param_1, 332, (uint32_t)((param_1 + 0x14c)))))));
                        (uVar2 = (uint16_t)(BRD16(bp_param_1, 134, (uint32_t)((param_1 + 0x86)))));
                        BWR32(bp_param_1, 128, (uint32_t)((param_1 + 0x80)), (BRD32S(bp_param_1, 128, (uint32_t)((param_1 + 0x80))) + (IDIV(((int32_t)(((int16_t)((RD16S((sp0_ + (uint32_t)-22)) - ((int16_t)(BRD32S(bp_param_1, 128, (uint32_t)((param_1 + 0x80)))))))))), BRD32S(bp_param_1, 332, (uint32_t)((param_1 + 0x14c)))))));
                (void)uVar2; (void)uVar4;
            }
        return;
    }

/* 1: handled here (the handler is not called) */
static int nodraw_handler(uint32_t h, uint32_t arg)
{
    switch (h) {
    case 0x44D8Cu:   /* pure drawing (balanced push / pop) */
    case 0x152B4u:   /* pure drawing (a stored matrix and a node) */
        break;
    case 0xC1EA0u: nd_C1EA0((int32_t)arg); break;
    case 0x1B5ACu: nd_1B5AC((int32_t)arg); break;
    case 0x16788u: nd_16788((int32_t)arg); break;
    default: return 0;
    }
    extern uint32_t g_nodraw_handlers;
    g_nodraw_handlers++;
    return 1;
}
#endif

void obj_list_run(int32_t param_1)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0xDC164, DRET_ = 0xDC166 };
    GBASE(param_1, 52, 60);
    GFRAME(16);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(16u, 1, 0x1E020008u, 0x00000000u);
    (void)0;
        uint32_t puVar1;
        (puVar1 = (uint32_t)(BRD32(bp_param_1, 52, (uint32_t)((param_1 + 0x34)))));
#ifdef ECA_SKIP_DRAW
        /* decided once a step (rt.c): the first call is the one the loop's first entry made */
        extern int skipdraw_now(void);
        const int skip_ = skipdraw_now();
#endif
        do
        {
            DPOLL();
            {
                BWR32(bp_param_1, 56, (uint32_t)((param_1 + 0x38)), puVar1);
#ifdef ECA_TPROF_TASKS
                { extern volatile uint32_t g_obj_cur; g_obj_cur = RD32(puVar1); }
#endif
#ifdef ECA_SKIP_DRAW
                { if (skip_) {
                      g_cpu->r[3] = (uint32_t)(RD32((puVar1 + (uint32_t)(1) * 4u)));
                      g_cpu->lr = DRET_;
                      if (nodraw_handler((uint32_t)(RD32(puVar1)), g_cpu->r[3])) {
                          if (__builtin_expect(g_unwind != 0, 0)) {
                              if (g_unwind == (uint32_t)DRET_) g_unwind = 0; else return;
                          }
                          goto next_;
                      }
                  } }
#endif
                RCALL(g_cpu->r[3] = (uint32_t)(RD32((puVar1 + (uint32_t)(1) * 4u))); g_cpu->lr = DRET_; call_indirect(g_cpu, (uint32_t)(RD32(puVar1)));, g_cpu->r[3]);
#ifdef ECA_SKIP_DRAW
            next_:
#endif
                (puVar1 = (uint32_t)((uint32_t)(RD32((puVar1 + (uint32_t)(4) * 4u)))));
            }
        } while ((puVar1 != (uint32_t)(0x0)));
        return;
    }

void DECOMP_BRIDGE(f_000DC164)(cpu_t *c)
{
    TRACE_ENTER(c, 0xDC164u);
    obj_list_run((int32_t)c->r[3]);
}
