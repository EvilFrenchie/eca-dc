/* hand-written: 0xD12C8 (kernel, text formatting: dispatch on a conversion code). Kernel assembly
   with no convention of its own: the code in r10 is clamped to -97..32 and jumps through the table
   at 0x170E5C (indexed backwards from it; the table overlaps a hex-digit string). Its local
   targets:
     0xD1200 / 0xD1210  (r11 &= r28 for the first) scan the string at r31 + 1 onwards: bytes 32..159
                        add 2 to the width in r11, bytes from 160 add nothing, and a control byte
                        (< 32) jumps through the table at 0x170C58 by that byte (as a return:
                        LR = the handler);
     0xD1300            calls 0xD1424 unless r9 was 0 (CR2.EQ), adds 2 to r11 if r9 was not 0,
                        then pops the frame its caller pushed (r30 at r1; r31 / CR / CTR / LR in
                        the next 16 bytes) and returns to the LR it restored;
     0xD1494 / 0xD14A0  r4 += 1 / r3 = 0, then the tail 0xD145C.
   Any other target is a jump into another function (call_indirect / lr_jump, as the recompiled
   code does). CR0 / CR2 are left as the original's compares leave them. Callers read r3 after it
   (a handler's result): d_ returns it, as left in g_cpu. */
#include "decomp_rt.h"

static void d12c8_scan(cpu_t *c, const uint32_t lr0)
{
    for (;;) {
        c->r[31] += 1u;
        c->r[3] = RD8(c->r[31]);
        CMP_S(c, 0, (int32_t)c->r[3], 32);
        if ((int32_t)c->r[3] < 32)
            break;
        CMP_S(c, 0, (int32_t)c->r[3], 160);
        if ((int32_t)c->r[3] < 160) {
            c->r[11] += 2u;
            IRQ_POLL(c, 0xD11B0u);
        } else
            IRQ_POLL(c, 0xD11B4u);
    }
    c->r[3] = c->r[3] << 2;
    c->r[4] = 0x170C58u;
    c->r[3] = RD32(c->r[3] + c->r[4]);
    c->lr = c->r[3];   /* blr into the byte's handler */
    if (c->lr != lr0)
        lr_jump(c);
}

uint32_t text_format_dispatch(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    int32_t k = (int32_t)c->r[10];
    CMP_S(c, 2, (int32_t)c->r[9], 0);
    CMP_S(c, 0, k, -97);
    if (k < -97)
        k = -97;
    else {
        CMP_S(c, 0, k, 32);
        if (k > 32)
            k = 32;
    }
    c->r[10] = (uint32_t)k << 2;
    c->r[8] = RD32(0x170E5Cu + c->r[10]);
    c->ctr = c->r[8];
    switch (c->ctr) {
    case 0xD1200u:
        c->r[11] &= c->r[28];
        IRQ_POLL(c, 0xD1204u);
        d12c8_scan(c, lr0);
        return c->r[3];
    case 0xD1210u:
        IRQ_POLL(c, 0xD1210u);
        d12c8_scan(c, lr0);
        return c->r[3];
    case 0xD1300u: {
        const int r9_zero = (c->cr >> 21) & 1;   /* CR2.EQ: r9 == 0 */
        if (!r9_zero) {
            c->lr = 0xD1304u;
            f_000D1424(c);
            if (g_unwind == 0xD1304u)
                g_unwind = 0;
            else if (__builtin_expect(g_unwind != 0, 0))
                return c->r[3];
        }
        if (!((c->cr >> 21) & 1))
            c->r[11] += 2u;
        c->r[30] = RD32(c->r[1]);
        c->r[1] += 16u;
        c->r[31] = RD32(c->r[1] + 12u);
        c->r[10] = RD32(c->r[1] + 8u);
        c->r[0] = RD32(c->r[1] + 4u);
        c->ctr = c->r[0];
        c->r[0] = RD32(c->r[1]);
        c->lr = c->r[0];
        c->r[1] += 16u;
        c->cr = c->r[10];
        if (c->lr != lr0)
            lr_jump(c);
        return c->r[3];
    }
    case 0xD1494u:
        c->r[4] += 1u;
        f_000D145C(c);
        return c->r[3];
    case 0xD14A0u:
        c->r[3] = 0u;
        f_000D145C(c);
        return c->r[3];
    default:
        call_indirect(c, c->ctr);
        return c->r[3];
    }
}

void DECOMP_BRIDGE(f_000D12C8)(cpu_t *c)
{
    TRACE_ENTER(c, 0xD12C8u);
    c->r[3] = text_format_dispatch();
}
