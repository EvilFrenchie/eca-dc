/* hand-written: 0xD79D4, the task scheduler (run a task list until it finishes). Assembly-style
   state on the cpu: the frame (320 bytes) keeps the caller's scheduler context so schedulers nest:
     1. the outer context buffer 0x3B2FA0 (248 bytes) copied to r1 + 32 (0xCB494, memcpy), the
        frame chain word 0x3B2F78 (-> r1 + 24), the current task 0x3B30A0, the pending switch
        0x3B30C4, the list head 0x3B2F9C and the task word 0x3B30CC (= list + 56) saved at
        r1 + 280..292, then the new list installed;
     2. setjmp(0x3B2FA0) (0xDB9F8, called with the real return address 0xD7A70: a task's longjmp
        comes back there with a code in r3, through the runtime's unwind to that address);
     3. dispatch: 0 / 1 (first time, or a task asked for the next one): take a pending switch if
        any, then step to the next task (task + 24) and call it (entry = its first word, r3 = the
        task); 2: call the current task again; 3: take a pending switch (or the current task) and
        call it; 4: the list is done: restore the saved state and the outer buffer, return.
   Every call passes its real return address and an unwind to one of them resumes there, as the
   recompiled code does (calls into tasks may also return through lr_jump). Interrupts are polled
   at 0xD7AD8 / 0xD7B08 as the original. */
#include "decomp_rt.h"
#ifdef ECA_TPROF_TASKS   /* the running task per scheduler depth, for the sampling profiler (dc_main.c) */
volatile uint32_t g_task_cur[8];
volatile int g_task_depth;
#define TASK_LEAVE() do { g_task_cur[tdepth_] = 0; g_task_depth = tdepth_; } while (0)
#else
#define TASK_LEAVE() do { } while (0)
#endif

void task_scheduler(uint32_t list)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0_ = c->lr;
#ifdef ECA_TPROF_TASKS
    const int tdepth_ = g_task_depth < 7 ? g_task_depth : 7;
    g_task_depth = tdepth_ + 1;
#endif
#define D79D4_CALL(ra, fn_call) do { c->lr = (ra); fn_call; if (g_unwind) goto unwind_dispatch; } while (0)
    {
        uint32_t sp0 = c->r[1];
        c->r[1] = sp0 - 320u;
        WR32(c->r[1], sp0);
    }
    c->r[0] = lr0_;
    WR32(c->r[1] + 308u, c->r[29]);
    WR32(c->r[1] + 312u, c->r[30]);
    WR32(c->r[1] + 316u, c->r[31]);
    WR32(c->r[1] + 324u, c->r[0]);
    c->r[9] = 0x3B0000u;
    c->r[10] = RD32(0x3B2F78u);
    c->r[0] = c->r[1] + 24u;
    WR32(0x3B2F78u, c->r[0]);
    c->r[31] = list;
    c->r[3] = c->r[1] + 32u;
    c->r[29] = 0x3B2FA0u;
    c->r[4] = c->r[29];
    c->r[5] = 248u;
    WR32(c->r[1] + 24u, c->r[10]);
    CRBIT_SET(c, 6, 0);
    D79D4_CALL(0xD7A20u, mem_copy_ppc(c));            /* save the outer context buffer */
L_D7A20:
    c->r[10] = 0x3B0000u;
    c->r[6] = RD32(0x3B30A0u);
    c->r[9] = 0x3B0000u;
    c->r[5] = RD32(0x3B2F9Cu);
    WR32(0x3B2F9Cu, c->r[31]);
    WR32(0x3B30A0u, c->r[31]);
    c->r[10] = RD32(0x3B30C4u);
    c->r[7] = 0x3B0000u;
    c->r[8] = RD32(0x3B30CCu);
    c->r[0] = 0;
    WR32(0x3B30C4u, 0);
    WR32(c->r[1] + 280u, c->r[6]);
    WR32(c->r[1] + 284u, c->r[10]);
    WR32(c->r[1] + 288u, c->r[5]);
    WR32(c->r[1] + 292u, c->r[8]);
    c->r[0] = RD32(c->r[31] + 56u);
    c->r[3] = c->r[29];
    WR32(0x3B30CCu, c->r[0]);
    D79D4_CALL(0xD7A70u, ctx_save_ppc(c));            /* setjmp: returns 0, later the task's code */
L_D7A70:
    CMP_S(c, 1, (int32_t)c->r[3], 3);
    if ((int32_t)c->r[3] == 3)
        goto L_D7ADC;
    if ((int32_t)c->r[3] > 3) {
        CMP_S(c, 1, (int32_t)c->r[3], 4);
        if ((int32_t)c->r[3] == 4)
            goto L_D7B0C;
        goto L_D7A90;
    }
    CMP_S(c, 1, (int32_t)c->r[3], 2);
    if ((int32_t)c->r[3] == 2)
        goto L_D7B00;
L_D7A90:                                            /* 0 / 1: a pending switch, then the next task */
    c->r[10] = 0x3B0000u;
    c->r[0] = RD32(0x3B30C4u);
    CMP_S(c, 1, (int32_t)c->r[0], 0);
    if (c->r[0]) {
        c->r[9] = 0x3B0000u;
        WR32(0x3B30A0u, c->r[0]);
        c->r[0] = 0;
        WR32(0x3B30C4u, 0);
    }
    c->r[9] = 0x3B0000u;
    c->r[31] = RD32(0x3B30A0u);
L_D7AB8:
    c->r[31] = RD32(c->r[31] + 24u);
    c->r[9] = 0x3B0000u;
    WR32(0x3B30A0u, c->r[31]);
L_D7AC4:
    c->r[0] = RD32(c->r[31]);
    c->r[3] = c->r[31];
    CRBIT_SET(c, 6, 0);
#ifdef ECA_TPROF_TASKS
    g_task_cur[tdepth_] = c->r[0];
    g_task_depth = tdepth_ + 1;
#endif
    D79D4_CALL(0xD7AD8u, call_indirect(c, c->r[0])); /* run the task */
L_D7AD8:
    IRQ_POLL(c, 0xD7AD8u);
    goto L_D7AB8;
L_D7ADC:                                            /* 3: a pending switch, else the current task */
    c->r[10] = 0x3B0000u;
    c->r[9] = RD32(0x3B30C4u);
    CMP_S(c, 1, (int32_t)c->r[9], 0);
    if (c->r[9]) {
        c->r[0] = 0;
        WR32(0x3B30C4u, 0);
        c->r[0] = RD32(c->r[9] + 24u);
        c->r[9] = 0x3B0000u;
        WR32(0x3B30A0u, c->r[0]);
    }
L_D7B00:                                            /* 2: call the current task again */
    c->r[9] = 0x3B0000u;
    c->r[31] = RD32(0x3B30A0u);
    IRQ_POLL(c, 0xD7B08u);
    goto L_D7AC4;
L_D7B0C:                                            /* 4: done: restore and return */
    c->r[0] = RD32(c->r[1] + 292u);
    c->r[3] = 0x3B2FA0u;
    c->r[4] = c->r[1] + 32u;
    c->r[5] = 248u;
    c->r[9] = 0x3B0000u;
    WR32(0x3B30CCu, c->r[0]);
    c->r[0] = RD32(c->r[1] + 288u);
    WR32(0x3B2F9Cu, c->r[0]);
    c->r[0] = RD32(c->r[1] + 284u);
    WR32(0x3B30C4u, c->r[0]);
    c->r[0] = RD32(c->r[1] + 280u);
    WR32(0x3B30A0u, c->r[0]);
    CRBIT_SET(c, 6, 0);
    D79D4_CALL(0xD7B54u, mem_copy_ppc(c));            /* restore the outer context buffer */
L_D7B54:
    c->r[0] = RD32(c->r[1] + 24u);
    c->r[9] = 0x3B0000u;
    WR32(0x3B2F78u, c->r[0]);
    c->r[0] = RD32(c->r[1] + 324u);
    c->lr = c->r[0];
    c->r[29] = RD32(c->r[1] + 308u);
    c->r[30] = RD32(c->r[1] + 312u);
    c->r[31] = RD32(c->r[1] + 316u);
    c->r[1] += 320u;
    TASK_LEAVE();
    if (c->lr != lr0_)
        lr_jump(c);
    return;
unwind_dispatch:
    switch (g_unwind) {
    case 0xD7A20u: g_unwind = 0; goto L_D7A20;
    case 0xD7A70u: g_unwind = 0; goto L_D7A70;
    case 0xD7AD8u: g_unwind = 0; goto L_D7AD8;
    case 0xD7B54u: g_unwind = 0; goto L_D7B54;
    default: TASK_LEAVE(); return;
    }
#undef D79D4_CALL
}

void DECOMP_BRIDGE(f_000D79D4)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD79D4u);
    task_scheduler(c->r[3]);
}
