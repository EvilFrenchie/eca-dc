/* 0x6BD58 (skinned character meshes, run by 0x6D3E0 through 0x4F478): its generated C, plus one
   hook. Per mesh: the bone matrices (0x6BA3C), the points from them (0x8D910), the packed vertices
   (0x8D878), the packed triangle normals (0x8D6EC), and the upload of the packed polygons to Real3D
   polygon RAM (0x8F1E4: queued; 0x8F2CC sends the queue at the end of the main step, after the frame
   trigger, so a step's poses are drawn in the next frame).
   ECA_SKIP_DRAW: the packing and the normals wait for the next step's skip decision (skipdraw_now,
   rt.c, unchanged). If that frame will be drawn they are run then, before any 0x8D910 of that step
   (the points are still this step's), and the packed polygons are stored into polygon RAM directly
   (r3d_poly_store: the words the queued transfer would have stored, without the DMA registers); if
   it will not be drawn they are not run. The upload stays queued in place (same heap nodes, same
   order) and sends the last packing, which no drawn frame shows: only the upload reads what the
   packing writes, and a mesh is drawn (0x6BE04) only after its own 0x6BD58 of that step. */
#include "decomp_rt.h"

#ifdef ECA_SKIP_DRAW
enum { SKIN_MAX = 64 };
static struct { uint32_t pts, tris, idx, src, cnt; } skin_q[SKIN_MAX];
static int skin_n;
static uint32_t skin_stamp;
extern uint32_t g_r3d_frames;
extern int skipdraw_now(void);
extern void (*g_skipdraw_hook)(int nodraw);
void r3d_poly_store(uint32_t idx, uint32_t src, uint32_t n);
uint32_t g_skin_packed, g_skin_dropped;
static void skin_run(int n)
{
    enum { DFUNC_ = 0x6BD58, DRET_ = 0x6BD5A };
    for (int i = 0; i < n; i++) {
        RCALL(g_cpu->r[3] = skin_q[i].pts; g_cpu->lr = DRET_; f_0008D878(g_cpu);, g_cpu->r[3]);
        RCALL(g_cpu->r[3] = skin_q[i].tris; g_cpu->lr = DRET_; mesh_tri_normals_ppc(g_cpu);, g_cpu->r[3]);
    }
    for (int i = 0; i < n; i++)
        r3d_poly_store(skin_q[i].idx, skin_q[i].src, skin_q[i].cnt);
}
static void skin_hook(int nodraw)   /* the decision for frame g_r3d_frames */
{
    if (!skin_n || skin_stamp == g_r3d_frames)
        return;   /* nothing waiting from an earlier step */
    const int n = skin_n;
    skin_n = 0;
    if (nodraw) { g_skin_dropped += n; return; }
    g_skin_packed += n;
    skin_run(n);
}
/* The game frees (0xDADAC) or resets (0xDA330) heap memory [lo, hi): if waiting work reads it, run it
   now, as for a drawn frame (what this function did before the work waited: the packing as of this
   step, stored into polygon RAM). Run later, on a freed character, it wrote through whatever the
   memory held by then: stray pages all over RAM, out of memory in long sessions, garbage calls. */
uint32_t g_skin_flushed;
void skin_before_free(uint32_t lo, uint32_t hi)
{
    if (!skin_n) return;
    if (hi <= lo || hi - lo > 0x800000u) { lo = 0; hi = 0x800000u; }   /* a size that makes no sense: assume the worst */
    const uint32_t len = hi - lo;
    int hit = 0;
    for (int i = 0; i < skin_n && !hit; i++)
        hit = skin_q[i].pts - lo < len || skin_q[i].tris - lo < len || skin_q[i].src - lo < len;
    if (!hit) return;
    const int n = skin_n;
    skin_n = 0;
    g_skin_flushed += n;
    skin_run(n);
}
#endif

void d_0006BD58(uint32_t param_1)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x6BD58, DRET_ = 0x6BD5A };
    GBASE(param_1, 0, 8);
    GFRAME(32);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(32u, 1, 0x1B05000Cu, 0x00000000u);
    (void)0;
        int32_t iVar1;
        int32_t iVar2;
        int32_t iVar3;
        int32_t iVar4;
#ifdef ECA_SKIP_DRAW
        g_skipdraw_hook = skin_hook;
        if (skin_n && skin_stamp != g_r3d_frames)
            skin_hook(skipdraw_now());   /* this step's decision first: it runs or drops what waits */
#endif
        (iVar3 = (int32_t)(0));
        for ((iVar1 = (int32_t)(0)); (iVar1 < BRD32S(bp_param_1, 0, param_1)); (iVar1 = (int32_t)((iVar1 + 1))))
        {
            DPOLL();
            {
                (iVar2 = (int32_t)(BRD32S(bp_param_1, 4, (param_1 + (uint32_t)(1) * 4u))));
                (iVar4 = (int32_t)((iVar2 + iVar3)));
                RCALL(g_cpu->r[3] = (uint32_t)(iVar4); g_cpu->r[4] = (uint32_t)(param_1); g_cpu->lr = DRET_; f_0006BA3C(g_cpu);, g_cpu->r[3]);
                RCALL(g_cpu->r[3] = (uint32_t)(RD32((uint32_t)((iVar4 + 0x18)))); g_cpu->lr = DRET_; points_update_ppc(g_cpu);, g_cpu->r[3]);
#ifdef ECA_SKIP_DRAW
                int q_ = -1;
                {
                    const uint32_t pts_ = RD32((uint32_t)((iVar4 + 0x18)));
                    const uint32_t src_ = RD32((uint32_t)((iVar4 + 0x14)));
                    const uint32_t a0_ = RD32((uint32_t)((iVar2 + iVar3)));
                    const uint32_t up_ = RD32S((uint32_t)((iVar4 + 0x10))) != 0;
                    const uint32_t cnt_ = up_ ? RD32(0xFF840000u + a0_ * 8u) : 0;
                    const uint32_t idx_ = up_ ? RD32(0xFF840004u + a0_ * 8u) : 0;
                    for (int k = 0; k < skin_n; k++)
                        if (skin_q[k].pts == pts_ && skin_q[k].idx == idx_) q_ = k;   /* again this step: once is enough */
                    if (q_ < 0 && skin_n < SKIN_MAX && up_ && cnt_ && src_ < 0x800000u - cnt_ * 4u && !(src_ & 3)) {
                        q_ = skin_n++;   /* only meshes this upload sends: nothing else reads their packing */
                        skin_q[q_].pts = pts_;
                        skin_q[q_].tris = RD32((uint32_t)((iVar4 + 0x1c)));
                        skin_q[q_].idx = idx_;
                        skin_q[q_].src = src_;
                        skin_q[q_].cnt = cnt_;
                    }
                    if (q_ >= 0) skin_stamp = g_r3d_frames;
                }
                if (q_ < 0)
#endif
                {
                RCALL(g_cpu->r[3] = (uint32_t)(RD32((uint32_t)((iVar4 + 0x18)))); g_cpu->lr = DRET_; f_0008D878(g_cpu);, g_cpu->r[3]);
                RCALL(g_cpu->r[3] = (uint32_t)(RD32((uint32_t)((iVar4 + 0x1c)))); g_cpu->lr = DRET_; mesh_tri_normals_ppc(g_cpu);, g_cpu->r[3]);
                }
                if ((RD32S((uint32_t)((iVar4 + 0x10))) != 0))
                    {
                        RCALL(g_cpu->r[3] = (uint32_t)(RD32((uint32_t)((iVar2 + iVar3)))); g_cpu->r[4] = (uint32_t)(RD32((uint32_t)((iVar4 + 0x14)))); g_cpu->lr = DRET_; f_0008F1E4(g_cpu);, g_cpu->r[3]);
                    }
                (iVar3 = (int32_t)((iVar3 + 0x110)));
            }
        }
        return;
    }

void DECOMP_BRIDGE(f_0006BD58)(cpu_t *c)
{
    TRACE_ENTER(c, 0x6BD58u);
    d_0006BD58((uint32_t)c->r[3]);
}
