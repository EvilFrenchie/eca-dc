/* hand-written: 0xB79A4 registers a vehicle-move task (0x79F34) for the object, then hands its
   result to 0x7A0AC with the slot 0x1F0384 + player * 4. 0x79F34 takes five integers and four
   floats (f1 = [[obj+0xAC]+0x28], f2-f4 = obj+0x3C..0x44); Ghidra's draft passed the integers only. */
#include "decomp_rt.h"

void vehicle_move_register(uint32_t obj)
{
    enum { DFUNC_ = 0xB79A4, DRET_ = 0xB79A6 };
    cpu_t *c = g_cpu;
    GFRAME(16);
    WR32(sp0_ - 16u, sp0_);
    WR32(sp0_ + 4u, c->lr);
    uint32_t lr = c->lr;
    uint32_t info = RD32(obj + 0xACu);
    c->r[3] = RD32(obj + 0xA8u);
    c->f[2] = RDF32(obj + 0x3Cu); c->f[3] = RDF32(obj + 0x40u); c->f[4] = RDF32(obj + 0x44u);
    c->r[5] = obj + 0x48u;
    c->r[4] = RD32(info + 0x24u);
    c->f[1] = RDF32(info + 0x28u);
    c->r[6] = 0xBAAA8u;   /* the task's handler */
    c->r[7] = obj;
    c->lr = DRET_;
    vehicle_move_task_ppc(c);
    if (g_unwind) { c->lr = lr; return; }
    c->r[4] = c->r[3];
    c->r[3] = 0x1F0384u + RD32(PLAYER_NUM) * 4u;
    c->lr = DRET_;
    f_0007A0AC(c);
    c->lr = lr;
}

void DECOMP_BRIDGE(f_000B79A4)(cpu_t *c)
{
    TRACE_ENTER(c, 0xB79A4u);
    vehicle_move_register((uint32_t)c->r[3]);
}
