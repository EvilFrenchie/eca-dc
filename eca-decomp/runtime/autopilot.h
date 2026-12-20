/* The driving bot (ECA_AUTOPILOT), shared by the Mac runner (host/host_main.c, from the environment)
   and ports without an environment (ECA_NO_ENV: the Dreamcast's dc_main.c, -DECA_AUTOPILOT, for headless test drives along the route: settings
   are the defaults, -DECA_AP_KEEPHP=<frames> keeps health up, logs go to the serial port).
   Needs mem_r32 / mem_r8 / mem_w32 (cpu.h), g_adc and the input bytes (hw.h), rt_rom_block (rt.h). */
#pragma once
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#ifdef ECA_NO_ENV   /* platform.h: settings from -D, logs to stdout (the Dreamcast's serial port) */
#define AP_STR2(x) #x
#define AP_STR(x) AP_STR2(x)
static const char *ap_getenv(const char *n)
{
#ifdef ECA_AUTOPILOT
    if (!strcmp(n, "ECA_AUTOPILOT")) return "1";
#endif
#ifdef ECA_AP_KEEPHP
    if (!strcmp(n, "ECA_AP_KEEPHP")) return AP_STR(ECA_AP_KEEPHP);
#endif
#ifdef ECA_AUTOPILOT_LOG
    if (!strcmp(n, "ECA_AUTOPILOT_LOG")) return AP_STR(ECA_AUTOPILOT_LOG);
#endif
    (void)n;
    return NULL;
}
#define AP_PRINTF(...) printf(__VA_ARGS__)
#else
#define ap_getenv getenv
#define AP_PRINTF(...) fprintf(stderr, __VA_ARGS__)
#endif
static float ap_f32(uint32_t a) { union { uint32_t u; float f; } x = { mem_r32(a) }; return x.f; }
static int ap_driving, ap_selecting, ap_no_start;   /* the autopilot's controls, kept over script updates */
static uint8_t ap_adc[3], ap_game_clear;
/* ---- ECA_AUTOPILOT=1: a driver for coverage runs (host only, off by default; docs/DECOMP.md "Autopilot").
   Each Real3D frame of a stage it reads the player car and the game's course line from guest RAM / ROM
   and sets steering, accelerator and brake (g_adc) over the ECA_INPUT script, which still gives coin
   and start (tools/coverage_scenarios.py autopilot). Gains: ECA_AP_<name>[_S<stage>] overrides.
   ECA_AUTOPILOT_LOG=<n>: an AUTO line every n frames and a HIT line per collision.
   ECA_AP_MT=1: pick the manual transmission and shift (no faster). ECA_AP_KEEPHP=<frames>: a test aid
   that keeps health from running out, so a run reaches the ending. A stuck car backs out.
   Game state used:
     0x1F036C            6 in a game (5 in attract);  0x2AD0E8: 6 while a stage is driven
     0x1F0208            stage 0-3;  0x1F0214 player number;  car = *(0x2A328C + 4 * player)
     car+0x60/0x64/0x68  position x, y, z (0.1 m);  car+0x6C/0x74 world velocity x, z (per frame)
     car+0x5DC           heading (signed 16-bit angle): direction atan2(z, x) = (0x4000 - a) * 2pi / 65536
     0x1F0368            the PlayerPosTask (LineTracer): +0x28 node index, +0x3C course header in
                         ROM bank 7 = { nodes, count }, nodes 0x14 bytes (x, y, z, ...), 10 m apart
     0x2AD140            health (frames; the stage's time from the table at 0x117DFC by difficulty)
   ECA_PROBE=<n> (above) prints the car and tracer every n frames, ECA_PROBE_CAR=1 the car's words. */
static uint32_t rom7_r32(uint32_t a)   /* banked CROM as the game reads it after f_000D35B8(7) */
{
    if (a >= 0xFF800000u) { uint32_t o = a - 0xFF800000u; return rt_rom_block(0, o >> 12)[(o & 0xFFF) >> 2]; }
    if (a < 0xFF000000u) return mem_r32(a);
    uint32_t shift = (mem_r8(0x1E0061) >> 4) & 7, bank = ((3u << shift) + 1) & 0xF;
    uint32_t o = bank * 0x800000u + (a - 0xFF000000u);
    if (o >= 0x4000000u) return 0;
    return rt_rom_block(1, o >> 12)[(o & 0xFFF) >> 2];
}
static float rom7_f32(uint32_t a) { union { uint32_t u; float f; } x = { rom7_r32(a) }; return x.f; }
static float wrap_pi(float a) { while (a > (float)M_PI) a -= 2 * (float)M_PI; while (a < -(float)M_PI) a += 2 * (float)M_PI; return a; }
static int ap_stage;
static float ap_param(const char *name, float def)   /* tuning overrides: ECA_AP_<name>_S<stage>, then ECA_AP_<name> */
{
    char key[64];
    snprintf(key, sizeof key, "ECA_AP_%s_S%d", name, ap_stage);
    if (ap_getenv(key)) return (float)atof(ap_getenv(key));
    snprintf(key, sizeof key, "ECA_AP_%s", name);
    return ap_getenv(key) ? (float)atof(ap_getenv(key)) : def;
}
/* obstacles: traffic cars (heap objects: the words 0x000B8804 at -0x4C and 0x00143400 at -0x40 from
   the position) and placed articles (a table of 0x28-byte entries tagged 0x0001883C, flag 1, then the
   position; parked cars, the accident scenes' police cars and the like). Rescanned every 30 frames. */
#define AP_MAXOBS 2048
static uint32_t ap_obs[AP_MAXOBS];
static float ap_obs_px[AP_MAXOBS], ap_obs_pz[AP_MAXOBS];
static int ap_nobs, ap_ntraffic;
/* the scans read RAM a 64 KB page at a time (unallocated pages skipped): a word-by-word mem_r32 scan
   of 5 MB every 30 frames was ~14% of the Dreamcast's CPU in an autopilot drive */
static const uint32_t *ap_page(uint32_t a)
{
#ifdef ECA_PAGED
    if (g_ram_pages[a >> 16] == g_zero_page) return 0;
#endif
    return (const uint32_t *)RAM_RPTR(a);
}
static void ap_scan(void)
{
    int n = 0;
    for (uint32_t pg = 0x300000; pg < 0x7F0000 && n < 256; pg += 0x10000) {
        const uint32_t *w = ap_page(pg);
        if (!w) continue;
        for (uint32_t o = 0; o < 0x4000 && n < 256; o++)
            if (w[o] == 0xB8804u && mem_r32(pg + 4 * o + 0xC) == 0x143400u) ap_obs[n++] = pg + 4 * o + 0x4C;
    }
    ap_ntraffic = n;
    for (uint32_t pg = 0xD0000; pg < 0x100000 && n < AP_MAXOBS; pg += 0x10000) {
        const uint32_t *w = ap_page(pg);
        if (!w) continue;
        for (uint32_t o = 0; o < 0x4000 && n < AP_MAXOBS; o++)
            if (w[o] == 0x1883Cu && mem_r32(pg + 4 * o + 4) == 1) ap_obs[n++] = pg + 4 * o + 8;
    }
    ap_nobs = n;
    for (int k = 0; k < n; k++) { ap_obs_px[k] = ap_f32(ap_obs[k]); ap_obs_pz[k] = ap_f32(ap_obs[k] + 8); }
}
#define AP_WIN 64
static int ap_nwin;
static float ap_wx[AP_WIN], ap_wz[AP_WIN], ap_ws[AP_WIN];   /* the course line near the car, s = distance along */
static int ap_project(float x, float z, float *s, float *l)   /* nearest point on the window polyline */
{
    float best = 1e30f;
    for (int k = 0; k + 1 < ap_nwin; k++) {
        float sx = ap_wx[k + 1] - ap_wx[k], sz = ap_wz[k + 1] - ap_wz[k], len = ap_ws[k + 1] - ap_ws[k];
        if (len < 1e-3f) continue;
        float t = ((x - ap_wx[k]) * sx + (z - ap_wz[k]) * sz) / len;
        if (t < 0) t = 0;
        if (t > len) t = len;
        float qx = ap_wx[k] + sx / len * t, qz = ap_wz[k] + sz / len * t, d = (x - qx) * (x - qx) + (z - qz) * (z - qz);
        if (d < best) { best = d; *s = ap_ws[k] + t; *l = (sx * (z - ap_wz[k]) - sz * (x - ap_wx[k])) / len; }
    }
    return best < 1e30f;
}
static void ap_point(float s, float l, float *x, float *z)   /* the point at s along the line, l to its left */
{
    int k = 0;
    while (k + 2 < ap_nwin && ap_ws[k + 1] < s) k++;
    float sx = ap_wx[k + 1] - ap_wx[k], sz = ap_wz[k + 1] - ap_wz[k], len = ap_ws[k + 1] - ap_ws[k];
    if (len < 1e-3f) { *x = ap_wx[k]; *z = ap_wz[k]; return; }
    float t = s - ap_ws[k];
    *x = ap_wx[k] + sx / len * t - sz / len * l;
    *z = ap_wz[k] + sz / len * t + sx / len * l;
}
static void autopilot(uint32_t frame)
{
    static int on = -1, log_every, avoid, loaded_stage = -1;
    static float look0, lookv, kst, vmax, kturn, kdist, vmin, horizon, lmax, width, kfollow, ttc, vblock, stanley, kct, prev, kcurve;
    static int mt;
    static float uprpm, dnrpm;
    if (on < 0) {
        on = ap_getenv("ECA_AUTOPILOT") != NULL;
        log_every = ap_getenv("ECA_AUTOPILOT_LOG") ? atoi(ap_getenv("ECA_AUTOPILOT_LOG")) : 0;
    }
    if (!on) return;
    ap_stage = (int)mem_r32(0x1F0208);
    if (ap_stage != loaded_stage) {   /* the gains (tuned on the host, 2026-12-12) */
        loaded_stage = ap_stage;
        /* per stage (index 0-3; stage 4 uses stage 3's): tuned for robustness over start timings */
#define AP_ST(a, b, c) (ap_stage == 1 ? (b) : ap_stage == 2 ? (c) : (a))
        look0 = ap_param("LOOK0", AP_ST(59.0533f, 83.1634f, 69.7098f));
        lookv = ap_param("LOOKV", AP_ST(49.4289f, 49.4289f, 43.0205f)); kst = ap_param("KST", 223.5468f);
        vmax = ap_param("VMAX", 20); kturn = ap_param("KTURN", 4.0078f);
        kdist = ap_param("KDIST", AP_ST(0.0049f, 0.0038f, 0.0049f)); vmin = ap_param("VMIN", 3.4765f);
        horizon = ap_param("HORIZON", AP_ST(733.7939f, 647.4191f, 733.7939f));
        avoid = (int)ap_param("AVOID", 1); lmax = ap_param("LMAX", AP_ST(24.1828f, 19.6884f, 24.1828f));
        width = ap_param("WIDTH", AP_ST(14.7456f, 22.6125f, 14.7456f)); kfollow = ap_param("KFOLLOW", 0.015f);
        ttc = ap_param("TTC", AP_ST(31.2385f, 31.2385f, 32.4754f)); vblock = ap_param("VBLOCK", AP_ST(6.9822f, 8.236f, 6.9822f));
#undef AP_ST
        stanley = ap_param("STANLEY", 0); kct = ap_param("KCT", 0.3f); prev = ap_param("PREV", 30); kcurve = ap_param("KCURVE", 0);
        mt = (int)ap_param("MT", 0); uprpm = ap_param("UPRPM", 5700); dnrpm = ap_param("DNRPM", 3000);
    }
    if (!on) return;
    ap_driving = 0; ap_selecting = 0; ap_no_start = 0; ap_game_clear = 0;
    /* drive only in a game (0x1F036C: 6, attract 5) while the stage runs (0x2AD0E8: 6). Otherwise,
       with MT, hold the wheel right: the transmission selection (0x8498C) toggles its choice
       (0x1F03F0: 1 automatic, 0 manual) after the wheel is past 0xF1 for 10 frames, once the screen
       has run 61 frames (0x1F040C: 1); start is held back while the automatic is highlighted. */
    if (mem_r32(0x1F036C) != 6 || mem_r32(0x2AD0E8) != 6) {
        if (mt) {
            ap_selecting = 1; g_adc[0] = 255;
            if (mem_r32(0x1F040C) == 1 && mem_r32(0x1F03F0) == 1) { ap_no_start = 1; g_input_buttons |= 1 << 4; }
        }
        return;
    }
    uint32_t pl = mem_r32(0x1F0214) & 7, car = mem_r32(0x2A328C + 4 * pl), tr = mem_r32(0x1F0368);
    if (!car || car >= 0x800000 || !tr || tr >= 0x800000) return;
    uint32_t hdr = mem_r32(tr + 0x3C);
    if (hdr < 0xFF000000u) return;
#ifdef ECA_AP_UNTIL_COURSE   /* a playtest aid: drive until course N (0 = the first) starts, then hand the controls over */
    {
        static uint32_t last_hdr;
        static int course = -1;
        if (hdr != last_hdr) { last_hdr = hdr; course++; }
        if (course >= ECA_AP_UNTIL_COURSE) {
            on = 0;
            AP_PRINTF("autopilot: course %d, the controls are yours\n", course);
            return;
        }
    }
#endif
    uint32_t nodes = rom7_r32(hdr), count = rom7_r32(hdr + 4);
    if (!count || count > 4096) return;
    int idx = (int)mem_r32(tr + 0x28);
    if (idx < 0 || (uint32_t)idx >= count) return;
    float x = ap_f32(car + 0x60), y = ap_f32(car + 0x64), z = ap_f32(car + 0x68);
    float vx = ap_f32(car + 0x6C), vz = ap_f32(car + 0x74), speed = sqrtf(vx * vx + vz * vz);
    float hdg = (float)(0x4000 - (int16_t)mem_r32(car + 0x5DC)) * 2 * (float)M_PI / 65536;
    /* the course line from one node back, up to the horizon */
    ap_nwin = 0;
    for (int k = idx > 0 ? idx - 1 : 0; (uint32_t)k < count && ap_nwin < AP_WIN; k++) {
        ap_wx[ap_nwin] = rom7_f32(nodes + k * 0x14); ap_wz[ap_nwin] = rom7_f32(nodes + k * 0x14 + 8);
        ap_ws[ap_nwin] = ap_nwin ? ap_ws[ap_nwin - 1] + hypotf(ap_wx[ap_nwin] - ap_wx[ap_nwin - 1], ap_wz[ap_nwin] - ap_wz[ap_nwin - 1]) : 0;
        if (ap_nwin && ap_ws[ap_nwin] > ap_ws[ap_nwin > 2 ? 2 : ap_nwin] + horizon + 400) { ap_nwin++; break; }
        ap_nwin++;
    }
    if (ap_nwin < 2) return;
    float s0 = 0, l0 = 0;
    ap_project(x, z, &s0, &l0);
    /* speed limit from the turns ahead: each segment's direction against the heading */
    float vlim = vmax;
    for (int k = 0; k + 1 < ap_nwin; k++) {
        float dist = ap_ws[k] - s0;
        if (ap_ws[k + 1] < s0) continue;
        if (dist > horizon) break;
        if (dist < 0) dist = 0;
        float turn = fabsf(wrap_pi(atan2f(ap_wz[k + 1] - ap_wz[k], ap_wx[k + 1] - ap_wx[k]) - hdg)) * 57.3f;
        float v = vmax - kturn * turn * 0.1f;
        if (v < vmin) v = vmin;
        v += kdist * dist * (vmax - v) * 0.1f;
        if (v < vlim) vlim = v;
    }
    /* obstacles: pick the lateral offset from the line that clears those we would reach soon */
    static float lane;
    static uint32_t scan_frame;
    float block_ds = 1e30f, block_v = 0;
    if (avoid) {
        if (frame - scan_frame >= 30 || frame < scan_frame || !ap_nobs) { ap_scan(); scan_frame = frame; }
        enum { NC = 13 };
        float cost[NC], cand[NC], cds[NC], cv[NC];
        for (int c = 0; c < NC; c++) {
            cand[c] = -lmax + 2 * lmax * c / (NC - 1);
            cost[c] = fabsf(cand[c]) * 0.02f + fabsf(cand[c] - lane) * 0.01f;
            cds[c] = 1e30f; cv[c] = 0;
        }
        for (int k = 0; k < ap_nobs; k++) {
            uint32_t a = ap_obs[k];
            float ox = ap_f32(a), oy = ap_f32(a + 4), oz = ap_f32(a + 8);
            float ovx = ox - ap_obs_px[k], ovz = oz - ap_obs_pz[k];
            ap_obs_px[k] = ox; ap_obs_pz[k] = oz;
            if (fabsf(ovx) + fabsf(ovz) > 40) ovx = ovz = 0;   /* respawned */
            if ((ox == 0 && oz == 0) || fabsf(oy - y) > 40) continue;
            float dx = ox - x, dz = oz - z;
            if (dx * dx + dz * dz > (horizon + 200) * (horizon + 200)) continue;
            float os, ol;
            if (!ap_project(ox, oz, &os, &ol)) continue;
            float ds = os - s0;
            if (ds < -20 || ds > horizon) continue;
            if (fabsf(ol) > lmax + width + 40) continue;   /* off the road */
            /* closing speed along the line (the obstacle's own speed projected on our heading) */
            float ov = ovx * cosf(hdg) + ovz * sinf(hdg);
            float close = speed - ov;
            if (ds > 0 && (close <= 0.05f || ds / close > ttc)) continue;
            for (int c = 0; c < NC; c++)
                if (fabsf(cand[c] - ol) < width) {
                    cost[c] += 1000.0f / (1 + (ds > 0 ? ds : 0) / 100);
                    if (ds < cds[c]) { cds[c] = ds; cv[c] = ov; }
                }
        }
        int best = 0;
        for (int c = 1; c < NC; c++) if (cost[c] < cost[best]) best = c;
        lane += (cand[best] - lane) * 0.2f;
        block_ds = cds[best]; block_v = cv[best];
        if (block_ds < 1e29f) {
            float f = kfollow * (block_ds > 0 ? block_ds : 0);
            float v = (block_v > 0 ? block_v : 0) + (f > vblock ? f : vblock);
            if (v < vlim) vlim = v;
        }
    }
    float look = look0 + lookv * speed, tx, tz;
    if (kcurve > 0) {   /* shorter lookahead where the line bends within it (less corner cutting) */
        float ax, az, bx, bz, cx, cz;
        ap_point(s0, 0, &ax, &az); ap_point(s0 + look * 0.5f, 0, &bx, &bz); ap_point(s0 + look, 0, &cx, &cz);
        float bend = fabsf(wrap_pi(atan2f(cz - bz, cx - bx) - atan2f(bz - az, bx - ax)));
        look /= 1 + kcurve * bend;
    }
    ap_point(s0 + look, lane, &tx, &tz);
    float err = wrap_pi(atan2f(tz - z, tx - x) - hdg);
    if (stanley > 0) {   /* blend in line tracking: the line's direction a little ahead plus a cross-track term */
        float ax, az, bx, bz;
        ap_point(s0 + prev, 0, &ax, &az);
        ap_point(s0 + prev + 20, 0, &bx, &bz);
        float e2 = wrap_pi(atan2f(bz - az, bx - ax) - hdg) + atanf(kct * (lane - l0) / (speed + 1));
        err = (1 - stanley) * err + stanley * wrap_pi(e2);
    }
    int steer = 128 + (int)(err * kst);
    if (steer < 0) steer = 0;
    if (steer > 255) steer = 255;
    int accel = 255, brake = 0;
    if (speed > vlim + 0.5f) { accel = 0; brake = 255; }
    else if (speed > vlim) accel = 0;
    /* stuck (against a wall, nose in): back out with the wheel the other way, then drive on */
    static int stuck, recover, recover_dir, driven;
    static uint32_t last_frame;
    if (frame - last_frame > 10) stuck = recover = driven = 0;   /* a new stage or a pause */
    last_frame = frame;
    driven++;
    if (recover > 0) {   /* reverse: a shift down (below) with the accelerator */
        recover--;
        steer = recover_dir; accel = 255; brake = 0;
    } else if (speed < 0.3f && driven > 300) {   /* (not at the start: the car waits through READY) */
        if (++stuck > 45) { stuck = 0; recover = (int)ap_param("RECOVER", 90); recover_dir = steer < 128 ? 255 : 0; }
    } else stuck = 0;
    {   /* ECA_AP_KEEPHP=<frames>: not a driver but a test aid (a cheat): health (the stage's time)
           never drops below this, so a run gets through every stage to the ending */
        static int keep = -1;
        if (keep < 0) keep = ap_getenv("ECA_AP_KEEPHP") ? atoi(ap_getenv("ECA_AP_KEEPHP")) : 0;
        /* not once the car has stood still for 10 s: after the last stage the results screen turns
           the health left into points, and a floor there counted the score up forever (the run
           never left it); a stuck car is moved again within ~3 s (the recovery above) */
        static int still;
        still = speed > 0.5f ? 0 : still + 1;
        if (keep && still < 600 && (int)mem_r32(0x2AD140) < keep) mem_w32(0x2AD140, (uint32_t)keep);
    }
    g_adc[0] = ap_adc[0] = (uint8_t)steer; g_adc[1] = ap_adc[1] = (uint8_t)accel; g_adc[2] = ap_adc[2] = (uint8_t)brake;
    ap_driving = 1;
    /* manual transmission: the sequential shifter (game buttons bit 4 up, bit 5 down; gear at
       car+0x610, engine rpm (float) at car+0x608, redline about 6000) */
    int gear = (int)mem_r32(car + 0x610);
    float rpm = ap_f32(car + 0x608);
    {
        static int hold, cool;
        static uint8_t mask;
        if (hold > 0) hold--; else mask = 0;
        if (cool > 0) cool--;
        if (recover > 0 && !cool && gear >= 1) { mask = 1 << 5; hold = 6; cool = 30; }
        else if (mt && !cool && speed > 0.3f) {   /* (standing at the start the engine revs: no shifts) */
            if (rpm > uprpm && gear < 4) { mask = 1 << 4; hold = 6; cool = 30; }
            else if (rpm < dnrpm && gear > 1 && gear <= 4) {   /* if the lower gear stays under the upshift rpm */
                static const float ratio[5] = { 0, 3.26e-4f, 7.44e-4f, 1.078e-3f, 1.32e-3f };   /* speed / rpm, measured */
                if (rpm * ratio[gear] / ratio[gear - 1] < uprpm - 200) { mask = 1 << 5; hold = 6; cool = 30; }
            }
        }
        ap_game_clear = mask;
        g_input_game &= ~mask;
    }
    {   /* collision log: a health drop beyond the per-frame tick */
        static int php, hurt;
        int hp = (int)mem_r32(0x2AD140), was = hurt;
        hurt = php - hp > 1 && php - hp < 3000;
        if (log_every && hurt && !was) {
            float nd = 1e9f; int nk = -1;
            for (int k = 0; k < ap_nobs; k++) {
                float ox = ap_f32(ap_obs[k]), oz = ap_f32(ap_obs[k] + 8), d = hypotf(ox - x, oz - z);
                if (fabsf(ap_f32(ap_obs[k] + 4) - y) < 40 && d < nd) { nd = d; nk = k; }
            }
            float os = 0, ol = 0, ovx = 0, ovz = 0;
            if (nk >= 0) {
                ap_project(ap_f32(ap_obs[nk]), ap_f32(ap_obs[nk] + 8), &os, &ol);
                ovx = ap_f32(ap_obs[nk]) - ap_obs_px[nk]; ovz = ap_f32(ap_obs[nk] + 8) - ap_obs_pz[nk];
            }
            AP_PRINTF("HIT f=%u crs=%u node=%d dmg=%d pos=%.0f,%.0f l=%.0f lane=%.0f v=%.2f hdg=%.0f nearest=%.0f %s ds=%.0f ol=%.0f ov=%.2f,%.2f\n", frame,
                    mem_r32(0x1F0208), idx, php - hp - 1, x, z, l0, lane, speed, hdg * 57.3f, nd, nk < 0 ? "-" : nk < ap_ntraffic ? "traffic" : "article",
                    os - s0, ol, ovx, ovz);
        }
        php = hp;
    }
    if (log_every && frame % log_every == 0)
        AP_PRINTF("AUTO f=%u mode=%u/%u crs=%u node=%d/%u pos=%.0f,%.0f l=%.0f lane=%.0f v=%.2f lim=%.2f hdg=%.0f err=%.0f steer=%d acc=%d brk=%d gear=%d rpm=%.0f hp=%d obs=%d/%d blk=%.0f\n",
                frame, mem_r32(0x1F036C), mem_r32(0x2AD0E8), mem_r32(0x1F0208), idx, count, x, z, l0, lane, speed, vlim, hdg * 57.3f, err * 57.3f, steer, accel,
                brake, gear, rpm, (int)mem_r32(0x2AD140), ap_ntraffic, ap_nobs, block_ds < 1e29f ? block_ds : -1);
}

