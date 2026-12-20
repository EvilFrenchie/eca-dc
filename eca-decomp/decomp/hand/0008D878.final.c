/* hand-written from the generated C of 0x8D878 and its callees: for each point of a deformed mesh
   (88-byte entries after a count), its position (x, y, z at +12) and normal (at +28) packed by
   0x8CA64 into three words (normal component in the top byte through 0x8C9E8, position as 24-bit
   fixed point through 0x8F9E8) and stored in every vertex slot of the point's null-terminated list
   (at most nine, from +52). The callees are done here with the same arithmetic, the same interrupt
   polls (r1 as 0x8CA64's frame has it while its loop polls), and at the end the registers the last
   call leaves (r3, f1-f6). */
#include "decomp_rt.h"

static inline __attribute__((always_inline)) uint32_t d8d878_pos(double_t_ param_1, double_t_ kp, double_t_ kb)   /* 0x8F9E8 */
{
    uint32_t uVar1;
    const double_t_ dVar2 = (double_t_)(((double_t_)(((float)((param_1 * kp))))));
    if ((kb <= dVar2))
        uVar1 = (uint32_t)((((int32_t)F2I((dVar2 - kb))) ^ 0x80000000u));
    else
        uVar1 = (uint32_t)(((uint32_t)F2I((param_1 * kp))));
    return (((uVar1 >> 0x18) | ((uVar1 >> 8) & 0xff00)) | ((uVar1 & 0xff00) << 8));
}
static inline __attribute__((always_inline)) uint32_t d8d878_word(double_t_ param_1, double_t_ param_2,
                                                                  double_t_ kn, double_t_ kp, double_t_ kb)   /* 0x8C9E8 */
{
    uint32_t uVar2 = (uint32_t)(((uint32_t)F2I((param_2 * kn))));
    if ((((int32_t)(uVar2)) < (-0x7f)))
        uVar2 = (uint32_t)(0xffffff81u);
    else
        uVar2 = (uint32_t)(((uVar2 & (-((uint32_t)((((int32_t)(uVar2)) < 0x80))))) | ((~(-((uint32_t)((((int32_t)(uVar2)) < 0x80))))) & 0x7f)));
    const uint32_t uVar1 = d8d878_pos(param_1, kp, kb);
    return ((uVar2 << 0x18) | (uVar1 & 0xffffff));
}

void d_0008D878(uint32_t param_1)
    {
#undef DUNW_RET
#define DUNW_RET return
    enum { DFUNC_ = 0x8D878, DRET_ = 0x8D87A };
    GBASE(param_1, 0, 4);
    GFRAME(32);   /* the original stack frame (prologue: back chain, saved registers) */
    GSAVE_FRAME(32u, 1, 0x1C040010u, 0x00000000u);
    int32_t iVar2 = 0;
    uint32_t piVar1 = param_1 + 4u;
    if (!(0 < BRD32S(bp_param_1, 0, param_1)))
        return;
    const double_t_ kn = (double_t_)(RDF32(0x138D0Cu));
    const double_t_ kp = (double_t_)(RDF32(0x138DF8u));
    const double_t_ kb = RDF64(0x138E00u);
    uint32_t pfVar3 = param_1 + 0x30u;
    double_t_ x = 0, y = 0, z = 0, nx = 0, ny = 0, nz = 0;
    uint32_t w2 = 0;
    /* the points (0x58 bytes each, after the count) through one host pointer when the array lies
       in one allocated page or block; the vertex slots each through their own */
    const uint8_t *const arr_ = gbase_ptr(param_1, 0, 4 + BRD32S(bp_param_1, 0, param_1) * 0x58);
#define D8D878_F(a) (arr_ ? BITS2F(RW(arr_ + ((a) - param_1))->w) : RDF32(a))
#define D8D878_W(a) (arr_ ? RW(arr_ + ((a) - param_1))->w : RD32(a))
    do
    {
        DPOLL();
        x = (double_t_)((fpr_t)(((double_t_)(D8D878_F(pfVar3 - 32u)))));
        y = (double_t_)((fpr_t)(((double_t_)(D8D878_F(pfVar3 - 28u)))));
        z = (double_t_)((fpr_t)(((double_t_)(D8D878_F(pfVar3 - 24u)))));
        nx = (double_t_)((fpr_t)(((double_t_)(D8D878_F(pfVar3 - 8u)))));
        ny = (double_t_)((fpr_t)(((double_t_)(D8D878_F(pfVar3 - 4u)))));
        nz = (double_t_)((fpr_t)(((double_t_)(D8D878_F(pfVar3)))));
        {   /* 0x8CA64 (its frame: 160 bytes) */
            const uint32_t w0 = d8d878_word((double_t_)((fpr_t)(x)), (double_t_)((fpr_t)(nx)), kn, kp, kb);
            const uint32_t w1 = d8d878_word((double_t_)((fpr_t)(y)), (double_t_)((fpr_t)(ny)), kn, kp, kb);
            w2 = d8d878_word((double_t_)((fpr_t)(z)), (double_t_)((fpr_t)(nz)), kn, kp, kb);
            const uint32_t sp_ = g_cpu->r[1];
            g_cpu->r[1] = sp_ - 160u;
            uint32_t slot = piVar1 + 0x34u;
            enum { DFUNC_ = 0x8CA64 };   /* its polls (an unwind returns through GFRAME's cleanup) */
            for (int32_t iVar1 = 0;;) {
                DPOLL();
                if ((8 < iVar1))
                    break;
                const uint32_t puVar5 = D8D878_W(slot);
                slot += 4u;
                if ((puVar5 == (uint32_t)(0x0)))
                    break;
                iVar1++;
                uint8_t *const vp_ = gbase_ptr(puVar5, 0, 12);
                if (vp_) {
                    RW(vp_)->w = w0; RW(vp_ + 4)->w = w1; RW(vp_ + 8)->w = w2;
                } else {
                    WR32(puVar5, w0);
                    WR32(puVar5 + 4u, w1);
                    WR32(puVar5 + 8u, w2);
                }
            }
            g_cpu->r[1] = sp_;
        }
        iVar2++;
        pfVar3 += 0x58u;
        piVar1 += 0x58u;
    } while ((iVar2 < BRD32S(bp_param_1, 0, param_1)));
#undef D8D878_F
#undef D8D878_W
    /* as the last 0x8CA64 call leaves them */
    g_cpu->r[3] = w2;
    g_cpu->f[1] = (fpr_t)(z);
    g_cpu->f[2] = (fpr_t)(nz);
    g_cpu->f[3] = (fpr_t)(z);
    g_cpu->f[4] = (fpr_t)(nx);
    g_cpu->f[5] = (fpr_t)(ny);
    g_cpu->f[6] = (fpr_t)(nz);
    return;
    }

void DECOMP_BRIDGE(f_0008D878)(cpu_t *c)
{
    TRACE_ENTER(c, 0x8D878u);
    d_0008D878((uint32_t)c->r[3]);
}
