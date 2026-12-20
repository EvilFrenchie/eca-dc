/* hand-written: 0xCFB68 (kernel, Real3D) sets a node's light direction: the vector at
   r13 - 0x7C88 (0x1E0378) transformed by the matrix 0x1E03D8 (pushed, loaded, popped around it:
   0xCB5E0 / 0xCB64C / 0xCBC74 / 0xCB614), normalised (0xCC438: 1 / sqrt of the squared length; a
   zero vector stays zero), and stored as (z, -x, y) little-endian at r18 + 0x10 / 0x14 / 0x18,
   through the scratch word at r19. r18 and r19 are its caller's (no C convention), hence hand C:
   f1-f7 and r0 left as the original leaves them; the multiply-adds are the original's fmadds. */
#include "decomp_rt.h"

#define CFB68_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)

static void cfb68_store(cpu_t *c, fpr_t v, uint32_t off)   /* stfs to r19, lwbrx, stw to r18 + off */
{
    mem_wf32(c->r[19], (float)v);
    c->r[0] = BSWAP32(RD32(c->r[19]));
    WR32(c->r[18] + off, c->r[0]);
}

void r3d_set_light_dir(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[1] -= 16u;
    c->r[0] = c->lr;
    WR32(c->r[1], c->r[0]);
    CFB68_CALL(0xCFB78u, mtx_push_ppc);              /* push the matrix stack */
    c->r[3] = c->r[13] - 0x7C28u;                  /* 0x1E03D8 */
    CFB68_CALL(0xCFB80u, mtx_load_ppc);              /* load that matrix */
    c->f[5] = mem_rf32(c->r[13] - 0x7C88u);
    c->f[6] = mem_rf32(c->r[13] - 0x7C84u);
    c->f[7] = mem_rf32(c->r[13] - 0x7C80u);
    c->f[1] = c->f[5];
    c->f[2] = c->f[6];
    c->f[3] = c->f[7];
    CFB68_CALL(0xCFB9Cu, mtx_rotate_vec_ppc);              /* transform the vector */
    c->f[5] = c->f[1];
    c->f[6] = c->f[2];
    c->f[7] = c->f[3];
    c->f[1] = RS(c->f[5] * c->f[5]);
    c->f[1] = RS(FMA3(c->f[6], c->f[6], c->f[1]));
    c->f[1] = RS(FMA3(c->f[7], c->f[7], c->f[1]));
    CR_SETFIELD(c, 0, FPCC_OF(c->f[1]));
    if ((c->cr >> 29) & 1u) {                      /* zero length */
        c->f[5] = c->f[1];
        c->f[6] = c->f[1];
        c->f[7] = c->f[1];
    } else {
        CFB68_CALL(0xCFBC0u, inv_sqrt_ppc);          /* 1 / sqrt */
        c->f[5] = RS(c->f[1] * c->f[5]);
        c->f[6] = RS(c->f[1] * c->f[6]);
        c->f[7] = RS(c->f[1] * c->f[7]);
    }
    c->f[1] = c->f[7];
    c->f[2] = -c->f[5];
    c->f[3] = c->f[6];
    cfb68_store(c, c->f[1], 16u);
    cfb68_store(c, c->f[2], 20u);
    cfb68_store(c, c->f[3], 24u);
    CFB68_CALL(0xCFC10u, mtx_pop_ppc);              /* pop */
    c->r[0] = RD32(c->r[1]);
    c->lr = c->r[0];
    c->r[1] += 16u;
    if (c->lr != lr0)
        lr_jump(c);
}

void DECOMP_BRIDGE(f_000CFB68)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCFB68u);
    r3d_set_light_dir();
}
