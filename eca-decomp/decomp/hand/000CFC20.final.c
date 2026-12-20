/* hand-written: 0xCFC20 (kernel, Real3D) emits the current node. The dirty flags at 0x1E0338 pick
   which parts to rebuild first, each flag cleared as its builder runs with r18 = the node buffer
   0x1E043C and r19 = the scratch word 0x1E02F0 (0xCF290, 0xCF348, 0xCFB04, 0xCFB54, 0xCFB68,
   0xCF76C: the hidden r18 / r19 inputs that kept those in assembly). Then the node index at
   0x1E021C goes into the buffer's link words (index + 58 at +4, index + 48 at +8, low 24 bits,
   little-endian), the 48-word node is copied to the node table (0x1E0214 + index * 4), the culling
   list pointer (0x1E0514 or 0x1E0510 by the low bit of 0x1E0508) is chained, and unless flag 19 is
   set a 10-word leaf (the template at 0x170BD8, filled with the pending fields) is built on the stack
   and copied after it. The index advances by 10. Kernel assembly: registers (r0, r2-r10, CR0,
   CA) as the original leaves them; r16-r19 saved and restored as it does. */
#include "decomp_rt.h"

#define SDA(off) (c->r[13] - (off))
#define CFC20_CALL(ra, fn)                                \
    do {                                                  \
        c->lr = (ra);                                     \
        fn(c);                                            \
        if (g_unwind == (ra))                             \
            g_unwind = 0;                                 \
        else if (__builtin_expect(g_unwind != 0, 0))      \
            return;                                       \
    } while (0)
/* a little-endian word of the buffer: replace the bits in mask with v (lwbrx, rlwimi, stwbrx) */
#define CFC20_PATCH(addr, v, mask)                                            \
    do {                                                                      \
        c->r[2] = (addr);                                                     \
        c->r[0] = BSWAP32(RD32(c->r[2]));                                     \
        c->r[0] = ((v) & (mask)) | (c->r[0] & ~(uint32_t)(mask));             \
        WR32(c->r[2], BSWAP32(c->r[0]));                                      \
    } while (0)
#define CFC20_DEC(c)   /* addic. r9,r9,-1 */                                  \
    do {                                                                      \
        uint32_t a_ = (c)->r[9];                                              \
        (c)->r[9] = a_ - 1u;                                                  \
        (c)->ca = (c)->r[9] < a_;                                             \
        CR0_SET(c, (int32_t)(c)->r[9]);                                       \
    } while (0)

void r3d_emit_node(void)
{
    cpu_t *c = g_cpu;
    const uint32_t lr0 = c->lr;
    c->r[1] -= 16u;
    c->r[0] = c->lr;
    WR32(c->r[1], c->r[0]);
    c->r[1] -= 16u;
    WR32(c->r[1] + 0u, c->r[16]);
    WR32(c->r[1] + 4u, c->r[17]);
    WR32(c->r[1] + 8u, c->r[18]);
    WR32(c->r[1] + 12u, c->r[19]);
    c->r[16] = RD32(SDA(0x7CC8u));   /* the dirty flags, 0x1E0338 */
    c->r[18] = SDA(0x7BC4u);         /* the node buffer, 0x1E043C */
    c->r[19] = SDA(0x7D10u);         /* a scratch word, 0x1E02F0 */
    static const struct { int rot; uint32_t keep, ra; void (*fn)(cpu_t *); } parts[6] = {
        { 2, 0xDFFFFFFFu, 0xCFC58u, f_000CF290 }, { 3, 0xEFFFFFFFu, 0xCFC64u, r3d_build_viewport_ppc },
        { 4, 0xF7FFFFFFu, 0xCFC70u, r3d_view_matrix_upload_ppc }, { 5, 0xFBFFFFFFu, 0xCFC7Cu, f_000CFB54 },
        { 6, 0xFDFFFFFFu, 0xCFC88u, r3d_set_light_dir_ppc }, { 7, 0xFEFFFFFFu, 0xCFC94u, f_000CF76C },
    };
    for (int k = 0; k < 6; k++) {
        c->r[0] = ROTL32(c->r[16], parts[k].rot) & 0x80000000u;
        CR0_SET(c, (int32_t)c->r[0]);
        c->r[16] &= parts[k].keep;
        if (c->r[0] != 0u)
            CFC20_CALL(parts[k].ra, parts[k].fn);
    }
    WR32(SDA(0x7CC8u), c->r[16]);
    c->r[19] = RD32(c->r[1] + 12u);
    c->r[18] = RD32(c->r[1] + 8u);
    c->r[17] = RD32(c->r[1] + 4u);
    c->r[16] = RD32(c->r[1] + 0u);
    c->r[1] += 16u;
    /* link words, then the node to the table */
    c->r[5] = SDA(0x7BC4u);
    c->r[6] = RD32(SDA(0x7DE4u));    /* node index, 0x1E021C */
    c->r[3] = c->r[6] + 58u;
    CFC20_PATCH(c->r[5] + 4u, c->r[3], 0xFFFFFFu);
    c->r[3] = c->r[6] + 48u;
    CFC20_PATCH(c->r[5] + 8u, c->r[3], 0xFFFFFFu);
    c->r[0] = RD32(SDA(0x7DECu));    /* the node table, 0x1E0214 */
    c->r[2] = (ROTL32(c->r[6], 2) & 0xFDFFFFFFu) + c->r[0];
    c->r[10] = c->r[5];
    c->r[9] = 48u;
    do {
        c->r[0] = RD32(c->r[10]);
        WR32(c->r[2], c->r[0]);
        c->r[10] += 4u;
        c->r[2] += 4u;
        CFC20_DEC(c);
        if (c->r[9] != 0u)
            IRQ_POLL(c, 0xCFD04u);
    } while (c->r[9] != 0u);
    c->r[6] += 48u;
    /* the culling list */
    c->r[4] = RD32(SDA(0x7AECu));
    c->r[3] = RD32(SDA(0x7AF8u));
    c->r[0] = ROTL32(c->r[3], 31) & 0x80000000u;
    CR0_SET(c, (int32_t)c->r[0]);
    if (c->r[0] != 0u)
        c->r[4] = RD32(SDA(0x7AF0u));
    c->r[3] = SDA(0x7AECu) + 4u;
    WR32(c->r[3], c->r[4]);
    WR32(SDA(0x7AFCu), c->r[3]);
    c->r[3] = RD32(SDA(0x7CC8u));
    c->r[0] = ROTL32(c->r[3], 12) & 0x80000000u;
    CR0_SET(c, (int32_t)c->r[0]);
    if (c->r[0] == 0u) {   /* flag 19 clear: a leaf node, built on the stack from the template */
        c->r[1] -= 48u;
        c->r[5] = c->r[1];
        c->r[3] = 0x170BD8u;
        c->r[2] = c->r[3];
        c->r[10] = c->r[5];
        c->r[9] = 10u;
        do {
            c->r[0] = RD32(c->r[2]);
            WR32(c->r[10], BSWAP32(c->r[0]));
            c->r[2] += 4u;
            c->r[10] += 4u;
            CFC20_DEC(c);
            if (c->r[9] != 0u)
                IRQ_POLL(c, 0xCFD68u);
        } while (c->r[9] != 0u);
        c->r[3] = 5u;
        CFC20_PATCH(c->r[5] + 0u, c->r[3], 0x7u);
        c->r[0] = 0u;
        c->r[3] = RD32(SDA(0x7AF8u));
        WR32(SDA(0x7AF8u), c->r[0]);
        CFC20_PATCH(c->r[5] + 4u, c->r[3], 0xFFFFFFFFu);
        c->r[3] = RD32(SDA(0x7B00u));
        c->r[0] = c->r[3] & 0xFFFF7FFFu;
        WR32(SDA(0x7B00u), c->r[0]);
        CFC20_PATCH(c->r[5] + 8u, c->r[3], 0xFFFFu);
        c->r[0] = RD32(SDA(0x7D0Cu));
        c->r[3] = RD32(SDA(0x7BC8u));
        c->r[3] |= c->r[0];
        CFC20_PATCH(c->r[5] + 12u, c->r[3], 0xFFFFFFFFu);
        c->r[3] = RD32(SDA(0x7D94u));
        CFC20_PATCH(c->r[5] + 28u, c->r[3], 0xFFFFFFu);
        c->r[3] = 0u;
        WR32(SDA(0x7D54u), c->r[3]);
        c->r[0] = RD32(SDA(0x7DECu));
        c->r[2] = (ROTL32(c->r[6], 2) & 0xFDFFFFFFu) + c->r[0];
        c->r[10] = c->r[5];
        c->r[9] = 10u;
        do {
            c->r[0] = RD32(c->r[10]);
            WR32(c->r[2], c->r[0]);
            c->r[10] += 4u;
            c->r[2] += 4u;
            CFC20_DEC(c);
            if (c->r[9] != 0u)
                IRQ_POLL(c, 0xCFE18u);
        } while (c->r[9] != 0u);
        c->r[1] += 48u;
    }
    c->r[6] += 10u;
    WR32(SDA(0x7DE4u), c->r[6]);
    c->r[0] = RD32(c->r[1]);
    c->lr = c->r[0];
    c->r[1] += 16u;
    if (c->lr != lr0)
        lr_jump(c);
}

void DECOMP_BRIDGE(f_000CFC20)(cpu_t *c)
{
    TRACE_ENTER(c, 0xCFC20u);
    r3d_emit_node();
}
