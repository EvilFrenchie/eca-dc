/* sndrender: the Model 3 sound board offline (Supermodel's 68000 core and SCSP emulation, built
 * from a local Supermodel source tree; see Makefile). Feeds the bytes the game sends to the sound
 * board's MIDI port, frame by frame, and writes what the board plays as a WAV file.
 *
 *   sndrender <gamedata dir> <midi log> <out.wav> [first frame] [last frame]
 *   sndrender <gamedata dir> --batch <prefix log> <command list> <out dir> <seconds>
 *
 * The MIDI log is the host runner's ECA_MIDI_TXT output: one "<frame> <hex byte>" per line. A frame
 * is 1/57.524 s (766.6 samples at 44.1 kHz). Bytes of frames before <first frame> are fed with
 * the board running but no audio written (so the driver's state is right when recording starts).
 * Lines "R <frames>" in the log mean: run that many frames with no bytes (for scripted tests).
 *
 * --batch: runs the prefix log (the driver's start-up and the game's set-up commands), then for each
 * line of the command list ("<name> <hex bytes>[ R<frames> <hex bytes>...]") a forked copy of the
 * board receives the bytes and plays <seconds> seconds into <out dir>/<name>.wav, and a line of
 * statistics goes to stdout: name, peak, the last 0.1 s block above -50 dB (the sound's length),
 * the level of the last second (non-zero: still playing, a loop). Up to 8 copies run at once. */
#include "Supermodel.h"
#include "Sound/SCSP.h"
#include "CPU/68K/68K.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include <cmath>
#include <utility>
#include <sys/wait.h>
#include <unistd.h>

void DebugLog(const char *, ...) {}
void InfoLog(const char *, ...) {}
Result ErrorLog(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap); fputc('\n', stderr); return Result::FAIL; }

static UINT8 *ram1, *ram2, *prog, *samples, *bank;
static UINT8 ctrlReg;
static long g_midi_reads, g_scsp_w[2], g_keyon;
/* SNDR_TRACE=<file>: a trace of the driver's work. "M <frame> <hex message>" when the driver takes a
   whole message from the MIDI FIFO; "ON <frame> <chip> <slot> <SA> <LSA> <LEA> <LPCTL> <PCM8B> <OCT>
   <FNS> <TL> <DISDL> <DIPAN> <EFSDL>" when a slot is keyed on, "OFF <frame> <chip> <slot>" when keyed
   off; "P <frame> <chip> <slot> <OCT> <FNS> <TL>" when a keyed slot's pitch or level changes. */
static FILE *g_trace;
static long g_frame;
static UINT16 g_slot[2][32][16];
static bool g_on[2][32];
static std::vector<UINT8> g_fifo, g_msg;   /* bytes fed, not yet taken; the message being taken */
static void midi_taken(void)
{
    if (g_fifo.empty()) return;
    UINT8 b = g_fifo.front();
    g_fifo.erase(g_fifo.begin());
    if (!g_trace) return;
    if (b & 0x80 && !g_msg.empty()) g_msg.clear();
    g_msg.push_back(b);
    unsigned need = (g_msg[0] & 0xF0) == 0xC0 || (g_msg[0] & 0xF0) == 0xD0 ? 2 : g_msg[0] >= 0xF0 ? 1 : 3;
    if (g_msg.size() == need) {
        fprintf(g_trace, "M %ld", g_frame);
        for (UINT8 x : g_msg) fprintf(g_trace, " %02X", x);
        fputc('\n', g_trace);
        g_msg.clear();
    }
}
static void slot_w(int chip, UINT32 a, UINT16 d, int sz)
{
    UINT32 off = a & 0xFFFF;
    if (off >= 0x400) return;
    int sl = off >> 5, w = (off & 0x1F) >> 1;
    if (w >= 16) return;
    UINT16 &r = g_slot[chip][sl][w];
    UINT16 old = r;
    if (sz == 2) r = d;
    else if (off & 1) r = (r & 0xFF00) | (d & 0xFF);
    else r = (r & 0x00FF) | (UINT16)(d << 8);
    if (!g_trace) return;
    if (w == 0 && (r & 0x1000)) {   /* KYONEX: every slot takes its KYONB */
        for (int k = 0; k < 32; k++) {
            UINT16 *q = g_slot[chip][k];
            bool on = (q[0] >> 11) & 1;
            if (on && !g_on[chip][k])
                fprintf(g_trace, "ON %ld %d %d %05X %04X %04X %d %d %d %d %d %d %d %d\n", g_frame, chip, k,
                        ((q[0] & 0xF) << 16) | q[1], q[2], q[3], (q[0] >> 5) & 3, (q[0] >> 4) & 1,
                        (int)((q[8] >> 11) & 0xF) - (((q[8] >> 11) & 8) ? 16 : 0), q[8] & 0x3FF, q[6] & 0xFF,
                        (q[11] >> 13) & 7, (q[11] >> 8) & 0x1F, (q[11] >> 5) & 7);
            else if (!on && g_on[chip][k])
                fprintf(g_trace, "OFF %ld %d %d\n", g_frame, chip, k);
            g_on[chip][k] = on;
        }
        r &= ~0x1000;
    } else if ((w == 8 || w == 6) && g_on[chip][sl] && r != old) {
        UINT16 *q = g_slot[chip][sl];
        fprintf(g_trace, "P %ld %d %d %d %d %d\n", g_frame, chip, sl,
                (int)((q[8] >> 11) & 0xF) - (((q[8] >> 11) & 8) ? 16 : 0), q[8] & 0x3FF, q[6] & 0xFF);
    }
}
static void scsp_w(int n, UINT32 a, UINT32 d, int sz) { g_scsp_w[n]++; slot_w(n, a, (UINT16)d, sz); if ((a & 0xFFFF) < 0x400 && (a & 0x1F) == 0 && sz != 1 && (d & 0x1000)) g_keyon++; if (getenv("SNDR_WLOG")) fprintf(stderr, "w%d %d %06X %X\n", sz, n, a, d); }

class Board : public IBus {
public:
    UINT8 Read8(UINT32 a) override {
        switch ((a >> 20) & 0xF) {
        case 0x0: return ram1[a ^ 1];
        case 0x1: if ((a & 0xFFFE) == 0x404) g_midi_reads++; if ((a & 0xFFFF) == 0x405) midi_taken(); return SCSP_Master_r8(a);
        case 0x2: return ram2[(a & 0xFFFFF) ^ 1];
        case 0x3: return SCSP_Slave_r8(a);
        case 0x6: return prog[(a & 0x7FFFF) ^ 1];
        case 0x8: case 0x9: case 0xA: case 0xB: case 0xC: case 0xD: case 0xE: case 0xF:
            return bank[(a & 0x7FFFFF) ^ 1];
        }
        return 0;
    }
    UINT16 Read16(UINT32 a) override {
        switch ((a >> 20) & 0xF) {
        case 0x0: return *(UINT16 *)&ram1[a];
        case 0x1: if ((a & 0xFFFE) == 0x404) { g_midi_reads++; midi_taken(); } return SCSP_Master_r16(a);
        case 0x2: return *(UINT16 *)&ram2[a & 0xFFFFF];
        case 0x3: return SCSP_Slave_r16(a);
        case 0x6: return *(UINT16 *)&prog[a & 0x7FFFF];
        case 0x8: case 0x9: case 0xA: case 0xB: case 0xC: case 0xD: case 0xE: case 0xF:
            return *(UINT16 *)&bank[a & 0x7FFFFF];
        }
        return 0;
    }
    UINT32 Read32(UINT32 a) override { return ((UINT32)Read16(a) << 16) | Read16(a + 2); }
    void Write8(UINT32 a, UINT8 d) override {
        switch ((a >> 20) & 0xF) {
        case 0x0: ram1[a ^ 1] = d; break;
        case 0x1: scsp_w(0, a, d, 1); SCSP_Master_w8(a, d); break;
        case 0x2: ram2[(a & 0xFFFFF) ^ 1] = d; break;
        case 0x3: scsp_w(1, a, d, 1); SCSP_Slave_w8(a, d); break;
        default:
            if (a == 0x400001) { ctrlReg = d; bank = samples + ((d & 0x10) ? 0x800000 : 0); }
        }
    }
    void Write16(UINT32 a, UINT16 d) override {
        switch ((a >> 20) & 0xF) {
        case 0x0: *(UINT16 *)&ram1[a] = d; break;
        case 0x1: scsp_w(0, a, d, 2); SCSP_Master_w16(a, d); break;
        case 0x2: *(UINT16 *)&ram2[a & 0xFFFFF] = d; break;
        case 0x3: scsp_w(1, a, d, 2); SCSP_Slave_w16(a, d); break;
        }
    }
    void Write32(UINT32 a, UINT32 d) override {
        switch ((a >> 20) & 0xF) {
        case 0x0: case 0x2: Write16(a, d >> 16); Write16(a + 2, d & 0xFFFF); break;
        case 0x1: scsp_w(0, a, d >> 16, 2); scsp_w(0, a + 2, d & 0xFFFF, 2); SCSP_Master_w32(a, d); break;
        case 0x3: scsp_w(1, a, d >> 16, 2); scsp_w(1, a + 2, d & 0xFFFF, 2); SCSP_Slave_w32(a, d); break;
        }
    }
};

static void midi_in(UINT8 b) { g_fifo.push_back(b); SCSP_MidiIn(b); }
static int IRQAck(int) { return M68K_IRQ_AUTOVECTOR; }
static void IrqCb(int level) { M68KSetIRQ(level); }
static int RunCb(int cycles) { return M68KRun(cycles) - cycles; }

static UINT8 *load(const std::string &path, size_t size)
{
    UINT8 *p = (UINT8 *)calloc(1, size);
    FILE *f = fopen(path.c_str(), "rb");
    if (!f || fread(p, 1, size, f) != size) { fprintf(stderr, "sndrender: cannot read %s\n", path.c_str()); exit(1); }
    fclose(f);
    for (size_t i = 0; i < size; i += 2) std::swap(p[i], p[i + 1]);   /* gamedata is big-endian; Supermodel keeps 16-bit words native */
    return p;
}

static void put32(FILE *f, UINT32 v) { fwrite(&v, 4, 1, f); }
static void put16(FILE *f, UINT16 v) { fwrite(&v, 2, 1, f); }

static float fl[1024], fr_[1024], rl[1024], rr[1024];
static double rem;
static float g_peak, g_rpeak;

static void board_init(Board *board)
{
    memcpy(ram1, prog, 16);   /* 68K vectors */
    M68KInit();
    M68KAttachBus(board);
    M68KSetIRQCallback(IRQAck);
    SCSP_SetBuffers(fl, fr_, rl, rr, 1024);
    SCSP_SetCB(RunCb, IrqCb);
    static Util::Config::Node config("Global");
    config.Set("MultiThreaded", false);
    config.Set("Balance", 0.0f);
    if (SCSP_Init(config, 2) != Result::OKAY) exit(1);
    SCSP_SetRAM(0, ram1);
    SCSP_SetRAM(1, ram2);
    M68KReset();
}

/* one frame of the board: returns the number of stereo samples appended to out (if out) */
static int board_frame(std::vector<INT16> *out)
{
    double want = 44100.0 / 57.524 + rem;
    int n = (int)want;
    rem = want - n;
    SCSP_Update(n);
    g_frame++;
    if (!out) return n;
    for (int i = 0; i < n; i++) {
        g_rpeak = std::max(g_rpeak, std::max(std::fabs(rl[i]), std::fabs(rr[i])));
        float l = fl[i] + rl[i], r = fr_[i] + rr[i];   /* stereo cabinet: both SCSPs to the two speakers */
        g_peak = std::max(g_peak, std::max(std::fabs(l), std::fabs(r)));
        int li = (int)std::lrint(l), ri = (int)std::lrint(r);
        out->push_back((INT16)(li > 32767 ? 32767 : li < -32768 ? -32768 : li));
        out->push_back((INT16)(ri > 32767 ? 32767 : ri < -32768 ? -32768 : ri));
    }
    return n;
}

static void write_wav(const char *path, const std::vector<INT16> &s)
{
    FILE *out = fopen(path, "wb");
    if (!out) { fprintf(stderr, "sndrender: cannot write %s\n", path); exit(1); }
    UINT32 bytes = (UINT32)(s.size() * 2);
    fwrite("RIFF", 1, 4, out); put32(out, 36 + bytes); fwrite("WAVEfmt ", 1, 8, out);
    put32(out, 16); put16(out, 1); put16(out, 2); put32(out, 44100); put32(out, 44100 * 4); put16(out, 4); put16(out, 16);
    fwrite("data", 1, 4, out); put32(out, bytes);
    fwrite(s.data(), 2, s.size(), out);
    fclose(out);
}

/* (frame, byte) pairs of a log, in order */
static std::vector<std::pair<long, int>> read_log(const char *path, long *maxf_out)
{
    std::vector<std::pair<long, int>> ev;
    FILE *in = fopen(path, "r");
    if (!in) { fprintf(stderr, "sndrender: cannot read %s\n", path); exit(1); }
    char line[128];
    long base = 0, maxf = 0;
    while (fgets(line, sizeof line, in)) {
        long fr; unsigned b;
        if (line[0] == 'R') { base = maxf + atol(line + 1); maxf = base; continue; }
        if (sscanf(line, "%ld %x", &fr, &b) == 2) { fr += base; ev.push_back({fr, (int)b}); if (fr > maxf) maxf = fr; }
    }
    fclose(in);
    *maxf_out = maxf;
    return ev;
}

static int batch(const char *prefix, const char *list, const char *outdir, double seconds)
{
    long maxf;
    auto ev = read_log(prefix, &maxf);
    FILE *keep = g_trace;
    g_trace = nullptr;   /* no trace of the prefix */
    size_t k = 0;
    for (long frame = 0; frame <= maxf + 120; frame++) {
        while (k < ev.size() && ev[k].first <= frame) midi_in((UINT8)ev[k++].second);
        board_frame(nullptr);
    }
    g_trace = keep;
    FILE *in = fopen(list, "r");
    if (!in) { fprintf(stderr, "sndrender: cannot read %s\n", list); return 1; }
    char line[4096];
    int running = 0;
    fflush(stdout);
    while (fgets(line, sizeof line, in)) {
        char name[256];
        int off;
        if (sscanf(line, "%255s%n", name, &off) != 1 || name[0] == '#') continue;
        if (running == 8) { wait(nullptr); running--; }
        pid_t pid = fork();
        if (pid < 0) { perror("fork"); return 1; }
        if (pid) { running++; continue; }
        /* the child: the command's bytes (R<n>: n frames pass), then the recording */
        if (g_trace) {   /* its own trace: <SNDR_TRACE>.<name> */
            std::string tp = std::string(getenv("SNDR_TRACE")) + "." + name;
            g_trace = fopen(tp.c_str(), "w");
        }
        std::vector<INT16> s;
        const char *p = line + off;
        long frames = (long)(seconds * 57.524);
        for (;;) {
            while (*p == ' ' || *p == '\t') p++;
            if (!*p || *p == '\n') break;
            if (*p == 'R') { long n = strtol(p + 1, (char **)&p, 10); for (long i = 0; i < n; i++, frames--) board_frame(&s); continue; }
            midi_in((UINT8)strtol(p, (char **)&p, 16));
        }
        for (long i = 0; i < frames; i++) board_frame(&s);
        char path[1024];
        snprintf(path, sizeof path, "%s/%s.wav", outdir, name);
        if (strcmp(outdir, "-")) write_wav(path, s);   /* out dir "-": statistics only */
        /* length: the last 0.1 s block whose peak is above -50 dB (100 of 32768); tail: the last second's RMS */
        size_t blk = 4410 * 2, last = 0;
        for (size_t b = 0; b * blk < s.size(); b++) {
            int pk = 0;
            for (size_t i = b * blk; i < std::min(s.size(), (b + 1) * blk); i++) pk = std::max(pk, std::abs((int)s[i]));
            if (pk > 100) last = b + 1;
        }
        double tail = 0;
        size_t t0 = s.size() > 88200 ? s.size() - 88200 : 0;
        for (size_t i = t0; i < s.size(); i++) tail += (double)s[i] * s[i];
        tail = std::sqrt(tail / std::max<size_t>(1, s.size() - t0));
        printf("%s peak %.0f len %.1f tail %.0f\n", name, g_peak, last / 10.0, tail);
        if (g_trace) fclose(g_trace);
        fflush(stdout);
        _exit(0);
    }
    while (running--) wait(nullptr);
    fclose(in);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: sndrender <gamedata dir> <midi log> <out.wav> [first frame] [last frame]\n"
                        "       sndrender <gamedata dir> --batch <prefix log> <command list> <out dir> <seconds>\n");
        return 2;
    }
    std::string dir = argv[1];
    prog = load(dir + "/sound_program.bin", 0x80000);
    samples = load(dir + "/sound_samples.bin", 0x1000000);
    bank = samples;
    ram1 = (UINT8 *)calloc(1, 0x100000);
    ram2 = (UINT8 *)calloc(1, 0x100000);
    Board board;
    board_init(&board);
    if (getenv("SNDR_TRACE")) g_trace = fopen(getenv("SNDR_TRACE"), "w");
    if (!strcmp(argv[2], "--batch")) {
        if (argc < 7) return 2;
        return batch(argv[3], argv[4], argv[5], atof(argv[6]));
    }

    long first = argc > 4 ? atol(argv[4]) : 0, last = argc > 5 ? atol(argv[5]) : -1, maxf;
    auto ev = read_log(argv[2], &maxf);
    if (last < 0) last = maxf + 60;
    std::vector<INT16> s;
    size_t k = 0;
    for (long frame = 0; frame <= last; frame++) {
        while (k < ev.size() && ev[k].first <= frame) midi_in((UINT8)ev[k++].second);
        board_frame(frame >= first ? &s : nullptr);
        if (getenv("SNDR_DEBUG") && frame % 57 == 0)
            fprintf(stderr, "frame %ld: fed %zu, MIDI reads %ld, SCSP writes %ld/%ld keyon %ld, PC %06X\n", frame, k, g_midi_reads,
                    g_scsp_w[0], g_scsp_w[1], g_keyon, M68KGetPC());
    }
    write_wav(argv[3], s);
    fprintf(stderr, "sndrender: %zu samples (%.1f s), peak %.0f (rear SCSP %.0f)\n", s.size() / 2, s.size() / 88200.0, g_peak, g_rpeak);
    return 0;
}
