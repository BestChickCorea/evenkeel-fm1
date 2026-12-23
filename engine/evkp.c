/* Evenkeel FM1 - the engine. See evkp.h; the comments that say why a number is what it is are in Evenkeel's
 * core/FmEngine.cpp and core/Modulation.cpp, which this follows line for line where it can. */
#include "evkp.h"
#ifdef EVKP_PROF
volatile uint32_t evkp_prof[EVKP_P_N];
volatile uint32_t evkp_prof_fm[2][EVKP_PF_N];
#endif

#include "evkp_waves.inc"          /* static const int16_t evkp_waves[16][512]: the SY77's operator waves */

#define WAVE_LEN 512
#define CTRL 32                     /* control-rate block (samples), as ElementMod::controlBlock */
#define HEADROOM 0.125f
#define ATTACK_JUMP 60.6f
#define PI_F 3.14159265358979f

/* ------------------------------------------------------------------ small maths (no libm on the device) */
typedef union { float f; uint32_t u; int32_t i; } fbits;

static inline __attribute__((always_inline)) float ex2(float x)                       /* 2^x, within about 2e-5 */
{
    if (x < -126.f) return 0.f;
    if (x > 127.f) x = 127.f;
    int i = (int)x; if ((float)i > x) --i;
    const float f = x - (float)i;
    const float p = 1.f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * (0.0013333f + f * 0.0001540f)))));
    fbits b; b.f = p; b.i += i << 23; return b.f;
}
static float lg2(float x)                       /* log2(x) for x > 0, about 1e-5 */
{
    fbits b; b.f = x;
    const int e = (int)((b.u >> 23) & 255) - 127;
    b.u = (b.u & 0x007fffffu) | 0x3f800000u;     /* 1..2 */
    const float m = b.f, t = (m - 1.f) / (m + 1.f), t2 = t * t;
    return (float)e + 2.885390082f * t * (1.f + t2 * (0.333333333f + t2 * (0.2f + t2 * (0.142857143f + t2 * 0.111111111f))));
}
static float db2amp(float db) { return ex2(db * 0.166096405f); }
static inline __attribute__((always_inline)) float fabsf_(float x) { return x < 0 ? -x : x; }
static inline __attribute__((always_inline)) float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline __attribute__((always_inline)) int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
EVKP_HOT static float minf(float a, float b) { return a < b ? a : b; }
static inline __attribute__((always_inline)) float maxf(float a, float b) { return a > b ? a : b; }
static inline __attribute__((always_inline)) float floorf_(float x) { int i = (int)x; return (float)(i - ((float)i > x)); }
EVKP_HOT static float sin2pi(float p)                    /* sin(2 pi p), p any */
{
    p -= floorf_(p);
    float x = p < 0.5f ? p : p - 1.f;           /* -0.5..0.5 */
    const float s = x < 0 ? -1.f : 1.f;
    x = fabsf_(x); if (x > 0.25f) x = 0.5f - x; /* 0..0.25 */
    const float r = 2.f * PI_F * x, r2 = r * r;
    return s * r * (1.f - r2 * (0.16666667f - r2 * (0.0083333333f - r2 * (0.000198412698f - r2 * 0.0000027557319f))));
}
EVKP_HOT static float tan_(float x)                      /* 0 <= x < 1.45 */
{
    const float x2 = x * x;
    const float s = x * (1.f - x2 * (0.16666667f - x2 * (0.0083333333f - x2 * (0.000198412698f - x2 * 0.0000027557319f))));
    const float c = 1.f - x2 * (0.5f - x2 * (0.041666667f - x2 * (0.0013888889f - x2 * (0.0000248015873f - x2 * 0.000000275573192f))));
    return s / c;
}
/* a float to 32 bits modulo 2^32 (a phase), without a 64-bit conversion (a library call on the FM-1) */
static inline __attribute__((always_inline)) uint32_t u32f(float x)
{
    x -= floorf_(x * 2.3283064e-10f) * 4294967296.f;              /* into 0 .. 2^32 */
    if (x >= 2147483648.f) return (uint32_t)(int32_t)(x - 2147483648.f) + 0x80000000u;
    return (uint32_t)(int32_t)x;
}
static inline __attribute__((always_inline)) uint32_t lcg(uint32_t* r) { *r = *r * 1664525u + 1013904223u; return *r; }
static inline __attribute__((always_inline)) float rnd11(uint32_t* r) { return (float)(lcg(r) >> 8) / 8388608.f - 1.f; }

/* ------------------------------------------------------------------ the curves (measured on the hardware; see the C++) */
static const int8_t kEgs[100] = {0,1,1,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,12,12,13,14,15,15,16,17,18,18,19,20,21,22,23,24,25,26,27,
    28,29,30,31,32,33,34,35,36,37,38,39,40,40,41,42,42,43,43,43,44,45,45,46,47,47,48,48,49,49,50,50,51,52,52,53,53,54,54,55,
    55,56,56,56,57,57,58,58,59,59,60,60,61,61,61,62,62,62,63,63};
static float egLevelTable[64];
static float ampTable[128 * 8 + 2];             /* 2^((lv - 127) / 8) at eighths of a unit */
static int tablesReady = 0;
#ifdef EVKP_RAM_WAVES
/* the operator waves in RAM (EVKP_RAM_WAVES: a platform whose constants sit in slow memory, the FM-1's flash: every
 * operator reads its wave every sample) */
static int16_t ramWaves[16][WAVE_LEN];
#define OP_WAVES ramWaves
#else
#define OP_WAVES evkp_waves
#endif

static void makeTables(void)
{
    float sy2dx[64], dxlev[100];
    static const int first[20] = {0,5,9,13,17,20,23,25,27,29,31,33,35,37,39,41,42,43,45,46};
    for (int i = 0; i < 100; ++i) dxlev[i] = i < 20 ? (float)first[i] : (float)(i + 28);
    for (int y = 0; y < 64; ++y) {
        float sum = 0; int n = 0;
        for (int x = 0; x < 100; ++x) if (kEgs[x] == y) { sum += (float)x; ++n; }
        sy2dx[y] = n ? sum / (float)n : (y ? sy2dx[y - 1] : 0.f);
    }
    for (int L = 0; L < 64; ++L) {
        const float d = sy2dx[L]; const int i = (int)d; const float f = d - (float)i;
        egLevelTable[L] = dxlev[i] * (1 - f) + dxlev[i + 1 > 99 ? 99 : i + 1] * f;
    }
    for (int i = 0; i < 128 * 8 + 2; ++i) ampTable[i] = ex2(((float)i / 8.f - 127.f) / 8.f);
#ifdef EVKP_RAM_WAVES
    for (int w = 0; w < 16; ++w) for (int i = 0; i < WAVE_LEN; ++i) ramWaves[w][i] = evkp_waves[w][i];
#endif
    tablesReady = 1;
}
static float egLevel127(int L) { return egLevelTable[clampi(L, 0, 63)]; }
static inline __attribute__((always_inline)) float db127ToAmp(float lv)
{
    const float x = clampf(lv, 0.f, 127.f) * 8.f; const int i = (int)x; const float f = x - (float)i;
    return ampTable[i] + (ampTable[i + 1] - ampTable[i]) * f;
}
/* an operator's amplitude at its EG level now (0 below half a step: silent) */
static inline __attribute__((always_inline)) float opAmp(const evkp_opstate* o) { return o->lv > 0.5f ? db127ToAmp(o->lv) * o->outAmp * o->am * o->cor : 0.f; }
static float levelToAmp(int v) { return db2amp(-0.42f * (127.f - (float)clampi(v, 0, 127))); }
static float drumLevelToAmp(int v) { const float x = (float)clampi(v, 0, 127) / 127.f; return x * x; }
static float voiceVolumeGain(int v) { const float x = (float)clampi(v, 0, 127) / 127.f; return x * x; }
static float corGain(int cor)
{
    static const float db[8] = {0.f, -2.98f, -6.0f, -8.3f, -9.8f, -12.1f, -14.3f, -15.8f};
    return db2amp(db[clampi(cor, 0, 7)]);
}
static float velocityDb(int sens, int vel)
{
    static const float v[9] = {1, 16, 32, 48, 64, 80, 96, 112, 127};
    static const float d[9] = {-58.7f, -34.8f, -23.4f, -16.3f, -10.2f, -4.6f, -0.5f, 2.9f, 4.4f};
    if (sens == 0) return 0.f;
    const float x = sens > 0 ? (float)clampi(vel, 1, 127) : 127.f;
    int i = 0; while (i < 7 && x > v[i + 1]) ++i;
    const float f = (x - v[i]) / (v[i + 1] - v[i]);
    const int a = sens < 0 ? -sens : sens;
    return (d[i] + (d[i + 1] - d[i]) * f) * (float)(a > 7 ? 7 : a) / 7.f;
}
static float levelScaleOffset(const evkp_op* o, int n)
{
    if (n <= o->bp[0]) return (float)o->egos[0];
    if (n >= o->bp[3]) return (float)o->egos[3];
    for (int i = 0; i < 3; ++i)
        if (o->bp[i] <= n && n <= o->bp[i + 1]) {
            const int w = o->bp[i + 1] - o->bp[i];
            return (float)o->egos[i] + (float)(o->egos[i + 1] - o->egos[i]) * (float)(n - o->bp[i]) / (float)(w > 1 ? w : 1);
        }
    return 0.f;
}
static float operatorOutAmp(const evkp_op* o, int note, int vel)
{
    const float out = clampf((float)o->tl + levelScaleOffset(o, note), 0.f, 127.f);
    if (out <= 0) return 0.f;
    return db2amp((out - 127.f) * 0.6f + velocityDb(o->VSON, vel));
}
static inline __attribute__((always_inline)) float egSpeed(int r, float rsd)          /* EG units (0.75 dB) a second */
{
    const float q = clampf((float)clampi(r, 0, 63) + rsd, 0.f, 70.f);
    return 0.2763f * ex2(q / 4.f) / 0.75f;
}
static float operatorFrequency(const evkp_op* o, float keyHz)
{
    float f;
    if (o->fpm) {
        static const float base[5] = {0, 1, 10, 100, 1000};
        f = base[clampi(o->fpc, 0, 4)] * ex2((float)o->fpf / 100.f * 3.321928095f);
    } else f = keyHz * (o->fpc == 0 ? 0.5f : (float)o->fpc) * (1.f + (float)o->fpf / 100.f);
    return f * ex2((float)o->fpd * 1.171875f / 1200.f);
}
static float elementDetuneCents(int n) { const int a = n < 0 ? -n : n; return a == 0 ? 0.f : (float)((n > 0 ? 1 : -1) * (3 * a - 2)); }

typedef struct { int16_t s; float hz; } pt;
static float interpLog(const pt* t, int n, int s)
{
    if (s <= t[0].s) return t[0].hz;
    for (int i = 0; i + 1 < n; ++i)
        if (s <= t[i + 1].s) {
            const float f = (float)(s - t[i].s) / (float)(t[i + 1].s - t[i].s);
            return ex2(lg2(t[i].hz) + f * (lg2(t[i + 1].hz) - lg2(t[i].hz)));
        }
    return t[n - 1].hz;
}
static const pt kMainLfo[] = {
    {0, 1 / 32.5f}, {1, 1 / 16.5f}, {2, 1 / 6.5f}, {3, 1 / 4.65f}, {4, 1 / 3.25f}, {5, 1 / 2.7f}, {6, 1 / 2.15f}, {7, 1 / 1.8f},
    {8, 1 / 1.6f}, {9, 1 / 1.4f}, {10, 1 / 1.3f}, {11, 1 / 1.15f}, {12, 0.93f}, {13, 1.0f}, {25, 2}, {37, 3}, {51, 4}, {63, 5},
    {66, 6}, {70, 8}, {75, 10}, {78, 12}, {84, 15}, {92, 20}, {96, 22}, {97, 23}, {98, 23.7f}, {99, 24.4f}};
static const pt kSubLfo[] = {
    {0, 1 / 348.0f}, {1, 1 / 174.0f}, {2, 1 / 87.0f}, {3, 1 / 57.0f}, {4, 1 / 43.5f}, {5, 1 / 34.5f}, {6, 1 / 29.0f}, {7, 1 / 24.5f},
    {8, 1 / 21.5f}, {9, 1 / 19.5f}, {10, 1 / 17.5f}, {11, 1 / 15.5f}, {12, 1 / 14.5f}, {13, 1 / 13.5f}, {14, 1 / 12.0f},
    {43, 1}, {54, 2}, {64, 3}, {70, 4}, {75, 5}, {80, 6}, {86, 8}, {91, 10}, {96, 12}, {98, 15}, {99, 16.5f},
    {100, 18}, {101, 19}, {102, 20}, {103, 22}, {104, 23.5f}, {105, 25}, {106, 30}, {107, 32}, {108, 35}, {109, 38},
    {110, 41}, {111, 44}, {112, 47}, {113, 53}, {114, 59}, {115, 65}, {116, 70}, {117, 75}, {118, 80}, {119, 88},
    {120, 94}, {121, 105}, {122, 116}, {123, 130}, {124, 140}, {125, 153}, {126, 164}, {127, 175}};
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
static float lfoHz(int speed) { return 1.035f * interpLog(kMainLfo, COUNT(kMainLfo), clampi(speed, 0, 99)); }
static float subLfoHz(int speed) { return interpLog(kSubLfo, COUNT(kSubLfo), clampi(speed, 0, 127)); }
static float lfoDelaySeconds(int d)
{
    static const pt half[] = {{0, 0.02f}, {20, 0.1025f}, {40, 0.3025f}, {60, 0.7275f}, {80, 2.1475f}, {99, 4.7875f}};
    return d <= 0 ? 0.f : interpLog(half, COUNT(half), clampi(d, 0, 99)) / 1.4f;
}
static float subTimeSeconds(int d)
{
    static const pt half[] = {{0, 0.02f}, {30, 0.19f}, {60, 0.76f}, {99, 4.08f}};
    return d <= 0 ? 0.f : interpLog(half, COUNT(half), clampi(d, 0, 99)) / 1.5f;
}
static float filterCutoffHz(float v)
{
    static const float at[13] = {0, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120, 127};
    static const float hz[13] = {18.4f, 155, 248, 378, 576, 872, 1319, 2014, 3161, 5376, 13556, 20000, 22430};
    const float x = clampf(v, 0.f, 127.f);
    int i = 0; while (i < 11 && x > at[i + 1]) ++i;
    const float f = (x - at[i]) / (at[i + 1] - at[i]);
    return ex2(lg2(hz[i]) + f * (lg2(hz[i + 1]) - lg2(hz[i])));
}
static float highPassCutoffHz(float v)
{
    static const float at[9] = {0, 16, 32, 48, 64, 80, 96, 112, 127};
    static const float hz[9] = {20, 118, 177, 391, 864, 2121, 5000, 9500, 14000};
    const float x = clampf(v, 0.f, 127.f);
    int i = 0; while (i < 7 && x > at[i + 1]) ++i;
    const float f = (x - at[i]) / (at[i + 1] - at[i]);
    return ex2(lg2(hz[i]) + f * (lg2(hz[i + 1]) - lg2(hz[i])));
}
/* for the panel: what the settings above mean, in their units */
float evkp_info_lfo_hz(int speed) { return lfoHz(speed); }
float evkp_info_sublfo_hz(int speed) { return subLfoHz(speed); }
float evkp_info_lfo_delay(int d) { return lfoDelaySeconds(d); }
float evkp_info_sub_time(int d) { return subTimeSeconds(d); }
float evkp_info_cutoff(int v, int highPass) { return highPass ? highPassCutoffHz((float)v) : filterCutoffHz((float)v); }
const uint8_t* evkp_info_rom_entry(const uint8_t* rom, uint32_t romBytes, int number)
{
    if (!rom || romBytes < 12) return 0;
    const unsigned n = (unsigned)rom[6] | (unsigned)rom[7] << 8;
    for (unsigned k = 0; k < n && (uint32_t)(12 + 24 * (k + 1)) <= romBytes; ++k)
        if (rom[12 + 24 * k] + 1 == number) return rom + 12 + 24 * k;
    return 0;
}
static float pegRangeOctaves(int r) { static const float o[4] = {8, 2, 1, 0.5f}; return o[clampi(r, 0, 3)]; }
static const float kPitchSens[8] = {0.f, 10.f, 20.f, 33.f, 55.f, 92.f, 153.f, 255.f};
static const float kAmpSens[8] = {0.f, 0.08f, 0.16f, 0.27f, 0.40f, 0.55f, 0.75f, 1.0f};
static float keyScale(const uint8_t* bpIn, const int8_t* osIn, int n)
{
    int bp[4], os[4], idx[4] = {0, 1, 2, 3};
    for (int i = 1; i < 4; ++i) {                /* stable insertion sort by break point */
        const int v = idx[i]; int j = i - 1;
        while (j >= 0 && bpIn[idx[j]] > bpIn[v]) { idx[j + 1] = idx[j]; --j; }
        idx[j + 1] = v;
    }
    for (int i = 0; i < 4; ++i) { bp[i] = bpIn[idx[i]]; os[i] = osIn[idx[i]]; }
    if (n <= bp[0]) return (float)os[0];
    if (n >= bp[3]) return (float)os[3];
    for (int i = 0; i < 3; ++i)
        if (bp[i] <= n && n <= bp[i + 1]) {
            const int w = bp[i + 1] - bp[i];
            return (float)os[i] + (float)(os[i + 1] - os[i]) * (float)(n - bp[i]) / (float)(w > 1 ? w : 1);
        }
    return (float)os[3];
}

/* ------------------------------------------------------------------ LFO */
static void lfoStart(evkp_lfo* l, int wave, float hz, float ph0, float delaySec, int decay, float sr, uint32_t seed)
{
    l->wave = (int8_t)wave; l->phase = ph0 - floorf_(ph0); l->inc = hz / sr; l->decay = (int8_t)decay;
    l->delayLeft = delaySec * sr;
    l->fadeLen = (decay ? maxf(0.05f, delaySec) : maxf(0.02f, delaySec)) * sr;
    l->fade = decay ? 1.f : (delaySec > 0 ? 0.f : 1.f);
    l->rng = seed ? seed : 1;
    l->held = rnd11(&l->rng);
}
EVKP_HOT static float lfoAdvance(evkp_lfo* l, float n)
{
    l->phase += l->inc * n;
    if (l->phase >= 1.f) { l->phase -= floorf_(l->phase); if (l->wave == 5) l->held = rnd11(&l->rng); }
    if (l->delayLeft > 0) l->delayLeft -= n;
    else if (l->decay) l->fade = maxf(0.f, l->fade - n / l->fadeLen);
    else l->fade = minf(1.f, l->fade + n / l->fadeLen);
    const float p = l->phase;
    float v;
    switch (l->wave) {
        case 0: v = p < 0.5f ? 4 * p - 1 : 3 - 4 * p; break;
        case 1: v = 1 - 2 * p; break;
        case 2: v = 2 * p - 1; break;
        case 3: v = p < 0.5f ? 1.f : -1.f; break;
        case 4: v = sin2pi(p); break;
        default: v = l->held; break;
    }
    return v * l->fade;
}

/* ------------------------------------------------------------------ segment EG (law 0 amplitude, 1 pitch, 2 pan) */
static inline __attribute__((always_inline)) void segTarget(evkp_seg* g, float sr)
{
    int r;
    (void) sr;
    if (!g->released) {
        if (g->seg >= g->numKeyOn && g->loopSeg >= 0 && g->loopSeg < g->numKeyOn - 1) g->seg = g->loopSeg;
        if (g->seg >= g->numKeyOn) { g->done = 1; return; }
        g->target = (float)g->levels[g->seg + 1]; r = g->rates[g->seg];
    } else {
        if (g->seg >= g->numRel) { g->done = 1; return; }
        g->target = (float)g->rLevels[g->seg]; r = g->rRates[g->seg];
    }
    g->done = 0;
    if (g->law == 2) {
        const int rc = clampi(r, 0, 63);
        g->speed = rc >= 63 ? 1e6f : rc <= 0 ? 0.f : 17.5f * ex2(((float)rc + g->rsd - 26.f) / 4.4f) * g->speedScale;
    } else if (g->law == 1)
        g->speed = 33.2f * ex2(((float)clampi(r, 0, 63) + g->rsd - 10.f) / 12.4f) * g->speedScale;
    else g->speed = egSpeed(r, g->rsd) * g->speedScale;
}
static void segStart(evkp_seg* g, int law, float speedScale, int loopSeg, const int8_t* lv, int nLevels, const int8_t* r,
                     const int8_t* rr, const int8_t* rl, int nRel, float rsd, float sr)
{
    g->law = (int8_t)law; g->speedScale = speedScale; g->loopSeg = (int8_t)loopSeg; g->rsd = rsd;
    g->numKeyOn = (int8_t)(nLevels - 1 > 5 ? 5 : nLevels - 1);
    for (int i = 0; i <= g->numKeyOn; ++i) g->levels[i] = lv[i];
    for (int i = 0; i < g->numKeyOn; ++i) g->rates[i] = r[i];
    g->numRel = (int8_t)(nRel > 2 ? 2 : nRel);
    for (int i = 0; i < g->numRel; ++i) { g->rRates[i] = rr[i]; g->rLevels[i] = rl[i]; }
    g->lv = (float)g->levels[0]; g->seg = 0; g->released = 0; g->done = 0;
    segTarget(g, sr);
}
static inline __attribute__((always_inline)) void segRelease(evkp_seg* g, float sr) { g->released = 1; g->seg = 0; segTarget(g, sr); }
EVKP_HOT static float segAdvance(evkp_seg* g, int n, float sr)
{
    int guard = 0;
    float left = (float)n / sr;
    while (!g->done && left > 0 && guard++ < 8) {
        const float d = g->target - g->lv;
        const float need = fabsf_(d) / maxf(1e-6f, g->speed);
        if (need <= left) { g->lv = g->target; left -= need; ++g->seg; segTarget(g, sr); }
        else { g->lv += (d > 0 ? 1.f : -1.f) * g->speed * left; left = 0; }
    }
    return g->lv;
}
EVKP_HOT static void segClamp(evkp_seg* g, float lo, float hi, float sr)
{
    if (g->lv > hi) g->lv = hi;
    if (g->lv < lo) g->lv = lo;
    if (g->done) return;
    int guard = 0;
    while (!g->done && guard++ < 8 && ((g->target > hi && g->lv >= hi) || (g->target < lo && g->lv <= lo))) { ++g->seg; segTarget(g, sr); }
}

/* ------------------------------------------------------------------ filter (12 dB/octave state variable) */
EVKP_HOT static void svfSet(evkp_svf* f, float hz, float sr, float k)
{
    const float fc = clampf(hz, 10.f, 0.45f * sr);
    const float g = tan_(PI_F * fc / sr);
    f->k = k;
    f->a1 = 1.f / (1.f + g * (g + k)); f->a2 = g * f->a1; f->a3 = g * f->a2;
}
EVKP_HOT static float svfLow(evkp_svf* f, float x)
{
    const float v3 = x - f->ic2, v1 = f->a1 * f->ic1 + f->a2 * v3, v2 = f->ic2 + f->a2 * f->ic1 + f->a3 * v3;
    f->ic1 = 2 * v1 - f->ic1; f->ic2 = 2 * v2 - f->ic2;
    return v2;
}
EVKP_HOT static float svfHigh(evkp_svf* f, float x)
{
    const float v3 = x - f->ic2, v1 = f->a1 * f->ic1 + f->a2 * v3, v2 = f->ic2 + f->a2 * f->ic1 + f->a3 * v3;
    f->ic1 = 2 * v1 - f->ic1; f->ic2 = 2 * v2 - f->ic2;
    return x - f->k * v1 - v2;
}

/* ------------------------------------------------------------------ the pocket wave ROM, decoded as it plays */
static const int16_t kStep[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
    27086, 29794, 32767 };
static const int8_t kIndexAdj[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static unsigned rd16(const uint8_t* p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }

typedef struct { const uint8_t* e; float rate, root; } romwave;
/* number 1-124. A wave may have several recordings (entries in order of their notes): a key plays the one whose
 * note is nearest, split halfway between them (the lower one on the halfway key), as Evenkeel's zones do. */
static int romFind(const evkp_synth* s, int number, int key, romwave* w)
{
    const uint8_t* const tab = s->romSwap ? s->romSwap : s->rom;
    const uint32_t bytes = s->romSwap ? s->romSwapBytes : s->romBytes;
    if (!tab || bytes < 12) return 0;
    const unsigned n = rd16(tab + 6);
    const uint8_t* found = 0;
    for (unsigned k = 0; k < n; ++k) {
        const uint8_t* e = tab + 12 + 24 * k;
        if ((uint32_t)(12 + 24 * (k + 1)) > bytes) break;
        if (e[0] + 1 != number) continue;
        if (found && key <= ((int)found[4] + (int)e[4]) / 2) break;     /* this key belongs to the one before */
        found = e;
    }
    if (!found) return 0;
    if (!s->romSwap && !(found[1] & 4) && rd32(found + 18) >= s->romSplit && !s->romTail) return 0;   /* its data hasn't come yet */
    w->e = found; w->rate = (float)rd16(found + 2); w->root = (float)found[4];
    return 1;
}
static inline __attribute__((always_inline)) float cycleNext(evkp_stream* st)          /* the cycles after an attack: one stored sample's worth */
{
    const int N = st->cycN, K = st->cycK;
    const int c0 = (int)st->cycPos, c1 = c0 + 1 < K ? c0 + 1 : c0;
    const float cf = st->cycPos - (float)c0;
    const int i = (int)st->cycPhase; const float f = st->cycPhase - (float)i;
    const int8_t* a = st->cyc + c0 * N; const int8_t* b = st->cyc + c1 * N;
    const int j = i + 1 < N ? i + 1 : 0;
    const float va = (float)a[i] + ((float)a[j] - (float)a[i]) * f, vb = (float)b[i] + ((float)b[j] - (float)b[i]) * f;
    st->cycPhase += st->cycInc; if (st->cycPhase >= (float)N) st->cycPhase -= (float)N;
    st->cycPos += st->cycPosInc; if (st->cycPos > (float)(K - 1)) st->cycPos = (float)(K - 1);
    return (va + (vb - va) * cf) * st->cycGain;
}
static inline __attribute__((always_inline)) float streamNext(evkp_stream* st)
{
    if (st->next >= st->samples) {
        if (st->cyc) return cycleNext(st);
        if (!st->looped) return 0.f;
        st->next = st->loopStart;
    }
    if (st->looped && st->next == st->loopStart) { st->pred = st->loopPred; st->index = st->loopIndex; }
    const uint8_t b = st->data[st->next >> 1];
    const unsigned code = (st->next & 1) ? (unsigned)(b >> 4) : (unsigned)(b & 15);
    ++st->next;
    const int step = kStep[st->index];
    int delta = step >> 3;
    if (code & 4) delta += step;
    if (code & 2) delta += step >> 1;
    if (code & 1) delta += step >> 2;
    st->pred = clampi(st->pred + ((code & 8) ? -delta : delta), -32768, 32767);
    st->index = (int8_t)clampi(st->index + kIndexAdj[code & 7], 0, 88);
    return (float)st->pred * (1.f / 32768.f);
}
static void streamStart(evkp_stream* st, const evkp_synth* s, const romwave* w)
{
    const uint8_t* e = w->e;
    { const uint32_t at = rd32(e + 18);
      st->data = s->romSwap ? ((at & 0x80000000u) ? s->rom + (at & 0x7FFFFFFFu) : s->romSwap + at)
               : at >= s->romSplit ? s->romTail + (at - s->romSplit) : s->rom + at; }
    st->samples = rd32(e + 10); st->loopStart = rd32(e + 14);
    st->looped = (int8_t)(e[1] & 1);
    st->loopPred = (int16_t)rd16(e + 6); st->loopIndex = (int8_t)(e[8] > 88 ? 88 : e[8]);
    st->pred = 0; st->index = (int8_t)(e[9] > 88 ? 88 : e[9]);
    st->gain = ex2((float)(int8_t)e[5] / 40.f * 3.321928095f);       /* half dB steps */
    st->next = 0; st->base = 0; st->frac = 0; st->ended = 0;
    /* the swell (bytes 22-23): where the ROM had to cut a long attack short, the level it had from the cut on, as
       a curve from the loop's start: level 1 - d, d starting at 1 - (the level at the cut) and shrinking by the time
       constant (byte 22, in 128-sample steps) until it's gone; byte 23 is the level at the cut in half dB */
    st->swellG = 1.f; st->swellLeft = 0; st->swellG0 = 0.f; st->swellMul = 1.f; st->aaOn = 0;
    if (st->looped && e[22]) {
        const float tau = (float)e[22] * 128.f, d0 = 1.f - ex2((float)(int8_t)e[23] * 0.5f / 6.0206f);
        const float ad = d0 < 0 ? -d0 : d0;
        st->swellG0 = d0;
        st->swellMul = ex2(-1.442695f / tau);                               /* e^(-1/tau) */
        st->swellLeft = ad > 1e-3f ? (uint32_t)(tau * lg2(ad * 1000.f) * 0.693147f) + 1u : 0u;
    }
    st->cyc = 0;
    if (e[1] & 2) {                              /* the cycles' block: K, log2 N, 0, period, time, gain (16.16), then K x N */
        const uint8_t* h = st->data + (st->samples + 1) / 2;
        st->cycK = h[0]; st->cycN = (int16_t)(1 << h[1]);
        const float period = (float)rd32(h + 4) / 65536.f, T = (float)rd32(h + 8) / 65536.f;
        st->cycGain = (float)rd32(h + 12) / 65536.f / 256.f;      /* (the attack ends at the first cycle's level) */
        st->cyc = (const int8_t*)(h + 16);
        st->cycPhase = 0.f; st->cycInc = (float)st->cycN / (period > 1.f ? period : 1.f);
        st->cycPos = 0.f; st->cycPosInc = T > 0.f ? (float)(st->cycK - 1) / (T * (float)rd16(e + 2)) : 0.f;
    }
    st->hist[0] = 0.f;
    st->hist[1] = streamNext(st); st->hist[2] = streamNext(st); st->hist[3] = streamNext(st);
}

/* ------------------------------------------------------------------ operators */
static inline __attribute__((always_inline)) void setStage(const evkp_synth* s, evkp_opstate* o, int st)
{
    int r;
    o->stage = (int8_t)st;
    if (st < 4) { o->target = o->kl[st]; r = o->o->R[st]; }
    else if (st == 5) { o->target = o->rl[0]; r = o->o->RR[0]; }
    else if (st == 6) { o->target = o->rl[1]; r = o->o->RR[1]; }
    else return;
    const int wm = o->o->wmEg;
    const float sp = egSpeed(r, o->rsd + (st == 0 ? o->rvd : 0.f) + (wm ? 4.f : 0.f));
    o->up = sp * (wm ? 0.79f * 1.64f / 2.f : 0.79f) / s->sr;
    o->dn = sp / s->sr;
}
EVKP_HOT static void nextStage(const evkp_synth* s, evkp_opstate* o)
{
    const int st = o->stage;
    if (st < 3) setStage(s, o, st + 1);
    else if (st == 3) { if (o->o->SLP < 3) setStage(s, o, o->o->SLP); else o->stage = 4; }
    else if (st == 5) setStage(s, o, 6);
    else if (st == 6) o->stage = 7;
}
/* n steps of an operator's EG at once (0.8.5's stepEg n times: the same arithmetic in the same order): the level kept in a register through a stretch
   of attack or decay, not loaded and stored each step (a load is about 7 of the FM-1's cycles; 0.8.5's chip test) */
EVKP_HOT static void stepEgN(const evkp_synth* s, evkp_opstate* o, int n)
{
    while (n > 0) {
        if (o->hold > 0) {
            if (o->stage < 4) { const int k = n < o->hold ? n : o->hold; o->hold -= k; n -= k; }
            else { o->hold = 0; --n; }
            continue;
        }
        if (o->stage == 4 || o->stage == 7) return;
        float lv = o->lv;
        const float tg = o->target;
        if (tg - lv > 0) {
            const float up = o->up;
            while (n > 0) {
                if (lv < ATTACK_JUMP) lv = minf(ATTACK_JUMP, tg);
                lv += up * (2.f + (127.f - lv) * 0.125f);
                --n;
                if (lv >= tg) { o->lv = tg; nextStage(s, o); goto again; }
                if (!(tg - lv > 0)) break;       /* (as stepEg: the next step looks again) */
            }
            o->lv = lv;
        } else if (tg - lv < 0) {
            const float dn = o->dn;
            while (n > 0) {
                lv -= dn; --n;
                if (lv <= tg) { o->lv = tg; nextStage(s, o); goto again; }
            }
            o->lv = lv;
        } else { --n; nextStage(s, o); }
    again:;
    }
}
static uint32_t hzToInc(float hz, float sr)
{
    const float c = hz / sr;                    /* cycles a sample; never more than a few */
    const float fr = c - floorf_(c);
    return u32f(fr * 4294967296.f);
}
static void initOp(evkp_synth* s, evkp_opstate* o, const evkp_op* op, int note, int vel, float keyHz)
{
    o->o = op;
    o->rsd = (float)(op->RS * clampi(note / 3 - 7, 0, 31)) / 8.f;
    o->outAmp = operatorOutAmp(op, note, vel);
    o->baseInc = o->inc = hzToInc(operatorFrequency(op, keyHz), s->sr);
    o->am = 1;
    o->phase = op->koe ? (uint32_t)op->phase << 25 : lcg(&s->rng);
    o->lv = egLevel127(op->L0);
    const int h = 63 - clampi(op->HT, 0, 63);
    o->hold = h > 0 ? (int32_t)(0.099f * ex2((float)(h - 32) / 4.f) * s->sr) : 0;
    if (op->rvsw && op->VSON != 0) {
        const float sv = (float)clampi(op->VSON, -7, 7) / 7.f;
        const float x = (float)(127 - clampi(vel, 1, 127)) / 126.f;
        const float p = x > 0 ? ex2(1.4f * lg2(x)) : 0.f;
        o->rvd = -sv * (sv > 0 ? 16.f : 19.5f) * p - 2.4f * fabsf_(sv);
    } else o->rvd = 0.f;
    for (int i = 0; i < 4; ++i) o->kl[i] = egLevel127(op->L[i]);
    for (int i = 0; i < 2; ++i) o->rl[i] = egLevel127(op->RL[i]);
    o->g0 = op->shift0 ? ex2((float)(op->shift0 - 7)) : 0.f;
    o->g1 = op->shift1 ? ex2((float)(op->shift1 - 7)) : 0.f;
    o->wave = OP_WAVES[clampi(op->pwave, 0, 15)];
    o->cor = corGain(op->cor);
    o->aNow = opAmp(o);
    setStage(s, o, 0);
}

/* ------------------------------------------------------------------ (0.9.27) the mod matrix */
static float mxHash(uint32_t x)                         /* -1..1 */
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (float)(x >> 8) / 8388608.f - 1.f;
}
/* the divisions as beats num / den (4 bars 16/1 .. 1/32 1/8): positions in whole numbers and a float, no doubles */
static const uint8_t kMxNum[EVKP_MX_DIVS] = {16, 8, 4, 2, 3, 1, 2, 3, 1, 1, 3, 1, 1, 1};
static const uint8_t kMxDen[EVKP_MX_DIVS] = {1, 1, 1, 1, 2, 1, 3, 4, 2, 3, 8, 4, 6, 8};
/* where a beat (whole + frac) falls in a division's cycles: the cycle (whole number) and the phase in it (0..1) */
static float mxPos(uint32_t whole, float frac, int div, uint32_t* cycle)
{
    const uint32_t num = kMxNum[div], den = kMxDen[div], wd = whole * den;
    const float x = ((float)(wd % num) + frac * (float)den) / (float)num;
    const uint32_t xi = (uint32_t)x;
    *cycle = wd / num + xi;
    return x - (float)xi;
}
static const float kMxSmoothSec[16] = {0.f, 0.01f, 0.02f, 0.035f, 0.05f, 0.075f, 0.1f, 0.15f, 0.2f, 0.3f, 0.45f, 0.6f, 0.8f, 1.f, 1.5f, 2.f};
static float mxShape(int shape, float p, uint32_t cycle)
{
    switch (shape) {
        case 0: return sin2pi(p);
        case 1: return p < 0.25f ? 4.f * p : p < 0.75f ? 2.f - 4.f * p : 4.f * p - 4.f;
        case 2: return 2.f * p - 1.f;
        case 3: return 1.f - 2.f * p;
        case 4: return p < 0.5f ? 1.f : -1.f;
        default: return mxHash(cycle * 2654435761u + 0x9e3779b9u);
    }
}
/* a tempo LFO (which 0, 1) or a step lane (2, 3) at a beat (the shared ones worked out once a chunk a part: mxShared) */
static float mxMover(const evkp_matrix* m, int which, uint32_t whole, float frac)
{
    uint32_t c;
    if (which < 2) {
        const evkp_mxlfo* l = &m->lfo[which];
        const float p = mxPos(whole, frac, l->div < EVKP_MX_DIVS ? l->div : 5, &c);
        return mxShape(l->shape, p, c + (uint32_t)which * 104729u);
    }
    const evkp_mxlane* l = &m->lane[which - 2];
    const uint32_t len = l->len >= 1 && l->len <= EVKP_MX_STEPS ? l->len : EVKP_MX_STEPS;
    const float p = mxPos(whole, frac, l->div < EVKP_MX_DIVS ? l->div : 11, &c);
    const uint32_t i = c % len;
    float v = (float)l->step[i] / 100.f;
    if (l->glide) v += ((float)l->step[(i + 1u) % len] / 100.f - v) * p;
    return v;
}
static float mxShared(evkp_synth* s, int part, const evkp_matrix* m, int which)
{
    if (s->mxMvAt[part] != s->clock + 1u) {
        for (int w = 0; w < 4; ++w) s->mxMv[part][w] = mxMover(m, w, s->beatW, s->beatF);
        s->mxMvAt[part] = s->clock + 1u;
    }
    return s->mxMv[part][which];
}
static float mxCurve(int curve, float v)
{
    const float sgn = v < 0.f ? -1.f : 1.f, x = minf(1.f, fabsf_(v));
    float y = x;
    switch (curve) {
        case 1: y = x * x * x; break;
        case 2: { const float u = 1.f - x; y = 1.f - u * u * u; break; }
        case 3: y = x * x * (3.f - 2.f * x); break;
        case 4: y = floorf_(x * 8.f + 1e-4f) / 8.f; break;
        default: break;
    }
    return sgn * y;
}
typedef struct { float cents[6], db[6], cutoff, reso, pmd, amd; } mxOut;
/* the routes for one element of one note this control step: what each source is now, through its curve and lag, onto
   its destination (desktop Evenkeel's FmSynth::matrixFor, its ranges: pitch 12 semitones, levels 24 dB, the cutoff 64
   steps, the resonance its whole range, pan full left or right, the LFO 4 times faster or slower, the depths 127) */
static void mxRun(evkp_synth* s, evkp_elemstate* es, const evkp_part* P, const evkp_matrix* m, float lfoMain, float lfoSub, float pegLv, mxOut* o)
{
    float levelDb = 0.f, pan = 0.f, rate = 0.f;
    for (int k = 0; k < EVKP_MX_ROUTES; ++k) {
        const evkp_mxroute* r = &m->r[k];
        if (!r->src || !r->dest || !r->amount) continue;
        if (r->el && r->el != (int)(es->d - P->voice->elements) + 1) continue;
        float v;
        switch (r->src) {
            case EVKP_MXS_LFO: v = lfoMain; break;
            case EVKP_MXS_SUB: v = lfoSub; break;
            case EVKP_MXS_PEG: v = pegLv / 64.f; break;
            case EVKP_MXS_FEG: v = es->feg[0].lv / 64.f; break;
            case EVKP_MXS_VEL: v = (float)es->velocity / 127.f; break;
            case EVKP_MXS_KEY: v = clampf((float)(es->note - 60) / 36.f, -1.f, 1.f); break;
            case EVKP_MXS_WHEEL: v = (float)P->cc[1] / 127.f; break;
            case EVKP_MXS_WHEEL2: v = (float)P->cc[13] / 127.f; break;
            case EVKP_MXS_AFTER: v = P->pressure; break;
            case EVKP_MXS_BREATH: v = (float)P->cc[2] / 127.f; break;
            case EVKP_MXS_FOOT: v = (float)P->cc[4] / 127.f; break;
            case EVKP_MXS_EXPR: v = (float)P->cc[11] / 127.f; break;
            case EVKP_MXS_BEND: v = P->bend; break;
            case EVKP_MXS_RANDOM: v = es->mxRand; break;
            case EVKP_MXS_TLFO1: case EVKP_MXS_TLFO2: {
                const int w = r->src - EVKP_MXS_TLFO1;
                if (m->lfo[w].retrig) {         /* (beats since the note started) */
                    uint32_t W = s->beatW - es->mxStartW; float F = s->beatF - es->mxStartF;
                    if (F < 0.f) { F += 1.f; --W; }
                    v = mxMover(m, w, W, F);
                } else v = mxShared(s, es->part, m, w);
                break;
            }
            case EVKP_MXS_LANEA: case EVKP_MXS_LANEB: v = mxShared(s, es->part, m, 2 + r->src - EVKP_MXS_LANEA); break;
            default: v = 0.f; break;
        }
        v = mxCurve(r->curve, v);
        if (r->smooth) {
            if (!es->mxInit) es->mxSm[k] = v;
            else es->mxSm[k] += (v - es->mxSm[k]) * s->mxCoef[r->smooth & 15];
            v = es->mxSm[k];
        }
        const float a = (float)(r->amount < -100 ? -100 : r->amount > 100 ? 100 : r->amount) / 100.f * v;
        switch (r->dest) {
            case EVKP_MXD_PITCH: for (int i = 0; i < 6; ++i) if (es->wm || !r->op || 6 - i == r->op) o->cents[i] += a * 1200.f; break;
            case EVKP_MXD_OPLEVEL: if (es->wm) levelDb += a * 24.f; else for (int i = 0; i < 6; ++i) if (!r->op || 6 - i == r->op) o->db[i] += a * 24.f; break;
            case EVKP_MXD_CUTOFF: o->cutoff += a * 64.f; break;
            case EVKP_MXD_RESO: o->reso += a; break;
            case EVKP_MXD_LEVEL: levelDb += a * 24.f; break;
            case EVKP_MXD_PAN: pan += a; break;
            case EVKP_MXD_LFOSPEED: rate += 2.f * a; break;
            case EVKP_MXD_VIBRATO: o->pmd += a * 127.f; break;
            case EVKP_MXD_TREMOLO: o->amd += a * 127.f; break;
            default: break;
        }
    }
    es->mxInit = 1;
    es->mxLevel = levelDb == 0.f ? 1.f : db2amp(levelDb);
    es->mxPan = pan;
    es->mxRate = rate == 0.f ? 1.f : ex2(rate);
}

/* ------------------------------------------------------------------ an element's modulation */
static void modStart(evkp_synth* s, evkp_elemstate* es, int n, int vel, float randomCents, int filterNote)
{
    const evkp_element* e = es->d;
    const float sr = s->sr;
    es->note = n; es->velocity = vel;
    /* (0.9.27) the mod matrix: nothing yet (a gain of 1, no pan, the LFO as set); the note's random value from where and
       when it starts (not the synth's random numbers, which the voices without a matrix go on using as before) */
    es->mxLevel = 1.f; es->mxPan = 0.f; es->mxRate = 1.f; es->mxInit = 0; es->mxStartW = s->beatW; es->mxStartF = s->beatF;
    es->mxRand = mxHash(s->clock * 2654435761u + (uint32_t)n * 7919u + (uint32_t)(es - s->elems) * 104729u);
    es->keyOnCutoff = s->parts[(int)es->part].cutoffAdd;
    es->randCents = randomCents;
#define RSD(rs) ((float)((rs) * clampi(n / 3 - 7, 0, 31)) / 8.f)
    lfoStart(&es->lfo, clampi(e->lfoWave, 0, 5), lfoHz(e->lfoSpeed), (float)e->lfoPhase / 99.f * 0.999f,
             lfoDelaySeconds(e->lfoDelay), 0, sr, lcg(&s->rng));
    static const int subToMain[4] = {0, 1, 3, 5};
    lfoStart(&es->sub, subToMain[clampi(e->subWave, 0, 3)], subLfoHz(e->subSpeed), 0.f, subTimeSeconds(e->subTime),
             e->subMode == 1, sr, lcg(&s->rng));
    {
        const int8_t rr[1] = {e->pegRR}, rl[1] = {e->pegRL};
        segStart(&es->peg, 1, 2.f / pegRangeOctaves(e->pegRange), -1, e->pegL, 4, e->pegR, rr, rl, 1, RSD(e->pegRateScale), sr);
    }
    es->pegScaleOct = pegRangeOctaves(e->pegRange) / 2.f;
    if (e->pegVelSw) es->pegScaleOct *= (float)vel / 127.f;
    es->velShift = (float)e->filterVelSens / 7.f * (float)(vel - 64) / 63.f * 48.f;
    for (int f = 0; f < 2; ++f) {
        const evkp_filter* p = &e->filter[f];
        es->svf[f].ic1 = es->svf[f].ic2 = 0;
        es->fBypass[f] = 0; es->fLastIn[f] = 0;
        es->keyScaleOff[f] = keyScale(p->bp, p->os, filterNote >= 0 ? filterNote : n) * 0.85f;
        int8_t R[4];
        for (int i = 0; i < 4; ++i) R[i] = p->R[i];
        es->egDepth[f] = 1.f;
        if (p->control == 2) R[0] = (int8_t)clampi(R[0] + (int)((float)e->filterVelSens * (float)(vel - 64) / 63.f * 4.f), 0, 63);
        segStart(&es->feg[f], 0, 3.5f, -1, p->L, 5, R, p->RR, p->RL, 2, RSD(p->rateScale), sr);
    }
#undef RSD
}
EVKP_HOT static void modUpdate(evkp_synth* s, evkp_elemstate* es)
{
    /* (a high-pass first filter is never skipped) */
    const evkp_element* e = es->d;
    const evkp_part* P = &s->parts[(int)es->part];
    const float sr = s->sr;
    const float lfoMain = lfoAdvance(&es->lfo, (float)CTRL * es->mxRate), lfoSub = lfoAdvance(&es->sub, CTRL);
    es->lastLfo = lfoMain;
    const float pegLv = segAdvance(&es->peg, CTRL, sr);
    /* (0.9.27) the mod matrix, when the voice has one */
    const evkp_voice* const v = P->voice;
    const int mx = v && v->mx.on && !v->isDrumSet;
    mxOut M;
    M.cutoff = M.reso = M.pmd = M.amd = 0.f;
    if (mx) { for (int i = 0; i < 6; ++i) M.cents[i] = M.db[i] = 0.f; mxRun(s, es, P, &v->mx, lfoMain, lfoSub, pegLv, &M); }
    const float pegOct = pegLv * es->pegScaleOct / (pegLv > 0 ? 63.f : 64.f);
    const float subCents = (float)e->subPmd / 127.f * 1174.f * lfoSub;
    const float pmd = clampf((float)e->lfoPmd + P->pmdAdd + (mx ? M.pmd : 0.f), 0.f, 127.f), amd = clampf((float)e->lfoAmd + P->amdAdd + (mx ? M.amd : 0.f), 0.f, 127.f) / 127.f;
    const float uni = 0.5f * (lfoMain + 1.f);
    const float common = subCents + P->bendCents + es->randCents + es->portaCents;
    const int nOps = es->wm ? 1 : 6;
    for (int i = 0; i < nOps; ++i) {
        const evkp_op* o = &e->ops[i];
        const float pmCents = pmd / 127.f * kPitchSens[o->fmlpms & 7] / 255.f * 1200.f * lfoMain;
        const float cents = pmCents + common + (o->pes ? pegOct * 1200.f : 0.f) + (mx ? M.cents[i] : 0.f);
        es->pitchRatio[i] = cents == 0.f ? 1.f : ex2(cents / 1200.f);
        const float sens = kAmpSens[o->FAMS & 7];
        const float am = 1.f - clampf(amd * sens * uni, 0.f, 1.f);
        es->amGain[i] = am * am * (1.f - P->egBias * sens);
        if (mx && M.db[i] != 0.f) es->amGain[i] *= db2amp(M.db[i]);
    }
    es->portaCents *= es->portaDecay;
    const float fmd = minf(127.f, (float)e->lfoFmd + P->fmdAdd);
    es->highpass1 = e->filter[0].mode == 2;
    {
        static const float lnA[10] = {0.f, 0.3098f, 0.3755f, 0.4404f, 0.5057f, 0.5872f, 0.6847f, 0.7503f, 0.8480f, 0.9618f};
        static const float kk[10] = {1.833f, 1.256f, 1.165f, 1.053f, 0.953f, 0.840f, 0.741f, 0.637f, 0.534f, 0.426f};
        const float r = clampf((float)e->resonance / 99.f + (mx ? M.reso : 0.f), 0.f, 1.f) * 9.f;
        const int i = r >= 8.f ? 8 : (int)r;
        const float f = r - (float)i;
        es->resRatio = ex2((lnA[i] + (lnA[i + 1] - lnA[i]) * f) * 1.442695041f);
        es->k = kk[i] + (kk[i + 1] - kk[i]) * f;
        es->resGain = 1.f / (es->resRatio * es->resRatio);
    }
    for (int f = 0; f < 2; ++f) {
        float egLv = segAdvance(&es->feg[f], CTRL, sr);
        const evkp_filter* p = &e->filter[f];
        es->fActive[f] = p->mode != 0;
        if (!es->fActive[f]) continue;
        float c = (float)p->cutoff + es->keyScaleOff[f] + (mx ? M.cutoff : 0.f);
        if (p->control == 1) {
            const float sgn = e->filterLfoSens < 0 ? -1.f : 1.f;
            c += es->velShift + lfoMain * fmd / 127.f * (float)e->filterLfoSens / 7.f * 64.f
               + P->cutoffAdd * fabsf_((float)e->filterLfoSens) / 7.f * sgn;
        } else {
            const float base = c + (p->control == 0 ? es->velShift : 0.f) + es->keyOnCutoff;
            const float d = 1.9f * es->egDepth[f];
            if (d > 0.f) {
                const float hiL = (127.f - base) / d, loL = (0.f - base) / d;
                if (egLv > hiL || egLv < loL) { segClamp(&es->feg[f], minf(loL, hiL), maxf(loL, hiL), sr); egLv = es->feg[f].lv; }
            }
            c = base + 1.9f * egLv * es->egDepth[f];
        }
        if (p->mode == 2) { svfSet(&es->svf[f], highPassCutoffHz(c), sr, 1.667f); es->fGain[f] = 1.f; continue; }
        const int resonant = !es->highpass1 && (f == 0 || !es->fActive[0]);
        const float fn = filterCutoffHz(c) / 0.7275f;
        float hz, kk = 1.833f;
        if (resonant) { hz = fn * es->resRatio; kk = es->k; es->fGain[f] = es->resGain; }
        else { hz = fn; es->fGain[f] = 1.f; }
        /* wide open and not resonant: it passes everything it would, so it's skipped; when it closes again its state
           starts where an open low-pass sits (output = input) */
        const int open = s->savings && hz >= 0.45f * sr && kk >= 1.8f && es->fGain[f] == 1.f;
        if (!open && es->fBypass[f]) { es->svf[f].ic1 = 0; es->svf[f].ic2 = es->fLastIn[f]; }
        es->fBypass[f] = (int8_t)open;
        if (!open) svfSet(&es->svf[f], hz, sr, kk);
    }
}
EVKP_HOT static float modFilter(evkp_synth* s, evkp_elemstate* es, float x)
{
    if (es->fActive[0]) {
        es->fLastIn[0] = x;
        if (es->highpass1) { x = svfHigh(&es->svf[0], x); ++s->stats.filterSamples; }
        else if (!es->fBypass[0]) { x = svfLow(&es->svf[0], x) * es->fGain[0]; ++s->stats.filterSamples; }
    }
    if (es->fActive[1]) {
        es->fLastIn[1] = x;
        if (!es->fBypass[1]) { x = svfLow(&es->svf[1], x) * es->fGain[1]; ++s->stats.filterSamples; }
    }
    return x;
}

/* modFilter over a run of samples in place, then into L and R through the pan's ramp (gainOut, gL += dL, as each
   sample did): the filters' state and the gains held in registers through the run. The same arithmetic in the same
   order; the filters' coefficients must not change within the run (control() runs between runs). */
EVKP_HOT __attribute__((noinline)) static void filterRun(evkp_synth* s, evkp_elemstate* es, float* restrict x, int n)
{
    if (es->fActive[0]) {
        es->fLastIn[0] = x[n - 1];      /* (the last input: what a bypass switch takes up from) */
        if (es->highpass1 || !es->fBypass[0]) {
            const float a1 = es->svf[0].a1, a2 = es->svf[0].a2, a3 = es->svf[0].a3, kk = es->svf[0].k, g = es->fGain[0];
            float ic1 = es->svf[0].ic1, ic2 = es->svf[0].ic2;
            if (es->highpass1) for (int t = 0; t < n; ++t) {
                const float in = x[t], v3 = in - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
                x[t] = in - kk * v1 - v2;
            } else for (int t = 0; t < n; ++t) {
                const float in = x[t], v3 = in - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
                x[t] = v2 * g;
            }
            es->svf[0].ic1 = ic1; es->svf[0].ic2 = ic2;
            s->stats.filterSamples += (uint32_t)n;
        }
    }
    if (es->fActive[1]) {
        es->fLastIn[1] = x[n - 1];
        if (!es->fBypass[1]) {
            const float a1 = es->svf[1].a1, a2 = es->svf[1].a2, a3 = es->svf[1].a3, g = es->fGain[1];
            float ic1 = es->svf[1].ic1, ic2 = es->svf[1].ic2;
            for (int t = 0; t < n; ++t) {
                const float in = x[t], v3 = in - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
                x[t] = v2 * g;
            }
            es->svf[1].ic1 = ic1; es->svf[1].ic2 = ic2;
            s->stats.filterSamples += (uint32_t)n;
        }
    }
}
#if EVKP_REP
/* (0.9.4-0.9.6) the chip's hardware loop (pi32v2 rep: no branch back; its body at most 32 bytes, its count register
   counted down, a count of 16 at most). Tried on the pan (panRun) too, as two passes: bit for bit, but slower (33
   cycles a sample against C's 30): its float chain waits on each result, which the C loop hides by doing left and
   right together. Kept where the loop is whole numbers and loads: the operators' sum (accAdd). On only after the
   start's check (evkp_rep_check) found it bit for bit the C loop's. */
int evkp_rep_on;
#endif
EVKP_HOT __attribute__((noinline)) static void panRun(evkp_elemstate* es, const float* restrict x, int n, float gainOut,
                                                       float* restrict L, float* restrict R)
{
    float gL = es->gL, gR = es->gR;
    const float dL = es->dL, dR = es->dR;
    for (int t = 0; t < n; ++t) {
        const float yv = x[t] * gainOut;
        gL += dL; gR += dR;
        L[t] += yv * gL; R[t] += yv * gR;
    }
    es->gL = gL; es->gR = gR;
}
EVKP_HOT static void filterPanRun(evkp_synth* s, evkp_elemstate* es, float* restrict x, int n, float gainOut,
                                  float* restrict L, float* restrict R)
{
    if (n <= 0) return;
    filterRun(s, es, x, n);
    panRun(es, x, n, gainOut, L, R);
}

/* ------------------------------------------------------------------ pan: the near side stays full, the far side falls */
static inline __attribute__((always_inline)) float panPos(const evkp_synth* s, const evkp_elemstate* es)
{
    const evkp_part* P = &s->parts[(int)es->part];
    if (P->staticPan <= 1.f) return P->staticPan;          /* a multi's static pan replaces all of the voice's pan */
    const float lv = es->pan.lv;
    float pos = (lv >= 0 ? lv / 31.f : lv / 32.f) + es->panSrc;
    if (es->d->panSource == 2) pos += es->lastLfo * (float)es->d->panDepth / 127.f;
    pos += es->lastLfo * P->panLfo + P->panBias + es->mxPan;
    return clampf(pos, -1.f, 1.f);
}
static inline __attribute__((always_inline)) void panGains(float pos, float* l, float* r)
{
    *l = pos <= 0.f ? 1.f : 1.f - pos;
    *r = pos >= 0.f ? 1.f : 1.f + pos;
}

/* ------------------------------------------------------------------ the drum keys' and sample elements' EG */
static evkp_op drumOp, drumOpLooping;
static evkp_element drumElement;
static void makeDrumShadow(void)
{
    evkp_op o;
    for (unsigned i = 0; i < sizeof o; ++i) ((uint8_t*)&o)[i] = 0;
    o.L0 = 0; o.HT = 63;
    o.R[0] = 63; o.R[1] = 63; o.R[2] = 63; o.R[3] = 0;
    o.L[0] = 63; o.L[1] = 63; o.L[2] = 63; o.L[3] = 0;
    o.RR[0] = o.RR[1] = 63;
    o.SLP = 3; o.VSON = 3; o.pes = 1; o.tl = 127; o.wmEg = 1;
    o.bp[0] = 24; o.bp[1] = 43; o.bp[2] = 64; o.bp[3] = 96;
    drumOp = o;
    o.RR[0] = o.RR[1] = 30;
    drumOpLooping = o;
    for (unsigned i = 0; i < sizeof drumElement; ++i) ((uint8_t*)&drumElement)[i] = 0;
    drumElement.type = EVKP_WM; drumElement.level = 127; drumElement.out = 1;
    drumElement.pegR[0] = drumElement.pegR[1] = drumElement.pegR[2] = 63; drumElement.pegRR = 63; drumElement.pegRange = 1;
    for (int f = 0; f < 2; ++f) {
        drumElement.filter[f].cutoff = 127;
        drumElement.filter[f].bp[1] = 42; drumElement.filter[f].bp[2] = 84; drumElement.filter[f].bp[3] = 127;
    }
    drumElement.panHold = 63; drumElement.panLoop = 3;
    drumElement.ops[0] = drumOp;
}

/* ------------------------------------------------------------------ the synth */
static void partReset(evkp_part* P)
{
    const evkp_voice* v = P->voice;
    for (unsigned i = 0; i < sizeof *P; ++i) ((uint8_t*)P)[i] = 0;
    P->voice = v;
    P->portamentoOn = 1; P->lastPitch = -1; P->on = 1;
    P->volume = P->channelVolume = P->expression = 1.f;
    P->gain = 1.f; P->staticPan = 9.f;
}
void evkp_set_rom_tail(evkp_synth* s, const uint8_t* tail, uint32_t split) { s->romTail = tail; s->romSplit = split; }
void evkp_set_rom_swap(evkp_synth* s, const uint8_t* swap, uint32_t bytes)
{
    if (swap && (bytes < 12 || swap[0] != 'E' || swap[1] != 'K' || swap[2] != 'P' || swap[3] != 'R')) swap = 0;
    s->romSwap = swap; s->romSwapBytes = swap ? bytes : 0;
    for (int i = 0; i < EVKP_CYC_SLOTS; ++i) s->cycWave[i] = 0;      /* (the single cycles decoded again from it) */
}
void evkp_init(evkp_synth* s, float sr, const uint8_t* rom, uint32_t romBytes)
{
    if (!tablesReady) { makeTables(); makeDrumShadow(); }
    for (unsigned i = 0; i < sizeof *s; ++i) ((uint8_t*)s)[i] = 0;
    s->sr = sr > 0 ? sr : 44100.f;
    s->rom = rom; s->romBytes = romBytes; s->romTail = 0; s->romSplit = 0xFFFFFFFFu; s->romSwap = 0; s->romSwapBytes = 0;
    if (rom && (romBytes < 12 || rom[0] != 'E' || rom[1] != 'K' || rom[2] != 'P' || rom[3] != 'R')) { s->rom = 0; s->romBytes = 0; }
    s->limitFm = EVKP_FM_VOICES; s->limitWm = EVKP_WM_VOICES;
    for (int p = 0; p < EVKP_PARTS; ++p) partReset(&s->parts[p]);
    s->savings = 1;
    s->fmBlock = 1;
    s->rng = 22222;
    s->bps = 2.f; s->beatW = 0; s->beatF = 0.f;  /* (0.9.27) 120 beats a minute until told */
    for (int i = 1; i < 16; ++i) s->mxCoef[i] = 1.f - ex2(-3.f * ((float)CTRL / s->sr) / kMxSmoothSec[i] * 1.442695041f);   /* (95% there in the time set) */
    s->dcR = ex2(-2.f * PI_F * 5.f / s->sr * 1.442695041f);
}

void evkp_set_tempo(evkp_synth* s, float bpm) { s->bps = clampf(bpm, 20.f, 300.f) / 60.f; }
void evkp_set_beat(evkp_synth* s, uint32_t whole, float frac) { s->beatW = whole; s->beatF = frac; }
void evkp_beat_add(evkp_synth* s, float beats)
{
    float f = s->beatF + beats;
    while (f >= 1.f) { f -= 1.f; ++s->beatW; }
    while (f < 0.f) { if (!s->beatW) { f = 0.f; break; } f += 1.f; --s->beatW; }
    s->beatF = f;
}

static float ctrlValue(const evkp_part* P, int assign)
{
    if (assign == 121) return P->pressure;
    if (assign <= 0 || assign > 120) return 0.f;
    return (float)P->cc[assign] / 127.f;
}
static int ccSeen(const evkp_part* P, int n) { return (P->ccSeen[n >> 3] >> (n & 7)) & 1; }
static void updateInputs(evkp_part* P)
{
    const evkp_voice* v = P->voice;
    P->bendCents = P->pmdAdd = P->amdAdd = P->fmdAdd = P->cutoffAdd = P->egBias = P->panLfo = P->panBias = 0;
    P->volume = 1.f;
    if (!v) return;
    P->bendCents = P->bend * (float)v->bendRange * 100.f + P->pressure * (float)v->aftertouchBend * 100.f;
    P->pmdAdd = ctrlValue(P, v->pitchModAssign) * (float)v->pitchModDepth;
    P->amdAdd = ctrlValue(P, v->ampModAssign) * (float)v->ampModDepth;
    P->fmdAdd = ctrlValue(P, v->filterModAssign) * (float)v->filterModDepth;
    P->cutoffAdd = ctrlValue(P, v->cutoffAssign) * (float)v->cutoffDepth / 127.f * 64.f;
    P->egBias = ctrlValue(P, v->egBiasAssign) * (float)v->egBiasDepth / 127.f;
    P->panLfo = ctrlValue(P, v->panLfoAssign) * (float)v->panLfoDepth / 127.f;
    P->panBias = ctrlValue(P, v->panBiasAssign) * (float)v->panBiasDepth / 127.f;
    if (v->volumeAssign >= 1 && v->volumeAssign <= 120 && ccSeen(P, v->volumeAssign)) {
        const float low = (float)v->volumeLowLimit / 127.f, x = low + (1.f - low) * (float)P->cc[v->volumeAssign] / 127.f;
        P->volume = x * x;
    }
    P->volume *= P->channelVolume * P->expression;
}

/* ---- the element pool ---- */
static inline __attribute__((always_inline)) void endNote(evkp_synth* s, evkp_note* n)
{
    for (int k = 0; k < n->numElems; ++k) s->elems[(int)n->elem[k]].inUse = 0;
    n->active = 0; n->numElems = 0;
}
static void stealNote(evkp_note* n) { if (!n->stealing) { n->stealing = 1; n->fadeLeft = EVKP_STEAL_FADE; } }
static int isFmSlot(int i) { return i < EVKP_FM_SLOTS; }
/* element voices of each kind held by notes that aren't fading out */
static void poolUse(const evkp_synth* s, int* fm, int* wm)
{
    *fm = *wm = 0;
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) {
        const evkp_note* n = &s->notes[i];
        if (!n->active || n->stealing) continue;
        for (int k = 0; k < n->numElems; ++k) { if (isFmSlot(n->elem[k])) ++*fm; else ++*wm; }
    }
}
static int holds(const evkp_note* n, int fmKind)
{
    for (int k = 0; k < n->numElems; ++k) if (isFmSlot(n->elem[k]) == fmKind) return 1;
    return 0;
}
/* Makes room for a note needing needFm and needWm element voices: the oldest released notes holding the kind that's
 * short give theirs up first, then the oldest held ones (as the SY77). */
static void makeRoom(evkp_synth* s, int needFm, int needWm)
{
    for (int guard = 0; guard < EVKP_MAX_NOTES; ++guard) {
        int fm, wm; poolUse(s, &fm, &wm);
        const int shortFm = fm + needFm > s->limitFm, shortWm = wm + needWm > s->limitWm;
        if (!shortFm && !shortWm) return;
        evkp_note* victim = 0;
        for (int pass = 0; pass < 2 && !victim; ++pass)
            for (int i = 0; i < EVKP_MAX_NOTES; ++i) {
                evkp_note* n = &s->notes[i];
                if (!n->active || n->stealing) continue;
                if (pass == 0 && !n->released) continue;
                if (!((shortFm && holds(n, 1)) || (shortWm && holds(n, 0)))) continue;
                if (!victim || n->started < victim->started) victim = n;
            }
        if (!victim) return;
        if (!victim->released) ++s->stats.steals; else ++s->stats.tailsCut;
        stealNote(victim);
    }
}
/* A free slot of a kind; if fading notes fill the spares too, the oldest of them goes at once. */
static int takeSlot(evkp_synth* s, int fmKind)
{
    const int lo = fmKind ? 0 : EVKP_FM_SLOTS, hi = fmKind ? EVKP_FM_SLOTS : EVKP_SLOTS;
    for (int i = lo; i < hi; ++i) if (!s->elems[i].inUse) { s->elems[i].inUse = 1; return i; }
    evkp_note* oldest = 0;
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) {
        evkp_note* n = &s->notes[i];
        if (n->active && holds(n, fmKind) && (!oldest || (n->stealing && !oldest->stealing) ||
                                              (n->stealing == oldest->stealing && n->started < oldest->started))) oldest = n;
    }
    if (oldest) endNote(s, oldest);
    for (int i = lo; i < hi; ++i) if (!s->elems[i].inUse) { s->elems[i].inUse = 1; return i; }
    return -1;
}
static evkp_note* newNote(evkp_synth* s)
{
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) if (!s->notes[i].active) { s->notes[i].numElems = 0; return &s->notes[i]; }
    evkp_note* oldest = &s->notes[0];
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) if (s->notes[i].started < oldest->started) oldest = &s->notes[i];
    endNote(s, oldest);
    return oldest;
}

void evkp_set_voice(evkp_synth* s, const evkp_voice* v)
{
    evkp_all_off(s);
    s->multi = 0;
    for (int p = 0; p < EVKP_PARTS; ++p) { s->parts[p].voice = 0; partReset(&s->parts[p]); }
    s->parts[0].voice = v;
    updateInputs(&s->parts[0]);
}
static float squared(int v) { const float x = (float)clampi(v, 0, 127) / 127.f; return x * x; }
void evkp_part_voice(evkp_synth* s, int part, const evkp_voice* v)
{
    if (part < 0 || part >= EVKP_PARTS) return;
    evkp_part* P = &s->parts[part];
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) if (s->notes[i].active && s->notes[i].part == part) endNote(s, &s->notes[i]);
    P->voice = v;
    updateInputs(P);
}
void evkp_part_settings(evkp_synth* s, int part, int volume, int pan, int tune, int noteShift, int outputs)
{
    if (part < 0 || part >= EVKP_PARTS) return;
    evkp_part* P = &s->parts[part];
    P->gain = 0.5f * squared(volume);                      /* as Evenkeel's multi: half, then the part's level */
    P->staticPan = pan == 0 ? 9.f : (float)clampi(pan - 32, -31, 31) / 31.f;
    P->tuneCents = (float)tune * 1.171875f;
    P->noteShift = noteShift;
    P->on = (int8_t)((outputs & 3) != 0);
    P->groups = (int8_t)(outputs & 3);
}
void evkp_set_multi(evkp_synth* s, const evkp_multi* m, const evkp_voice* voices, int count)
{
    evkp_all_off(s);
    s->multi = 1;
    for (int p = 0; p < EVKP_PARTS; ++p) {
        evkp_part* P = &s->parts[p];
        const evkp_multipart* mp = &m->parts[p];
        P->voice = mp->voice < count && voices ? &voices[mp->voice] : 0;
        partReset(P);
        evkp_part_settings(s, p, mp->volume, mp->pan, mp->tune, mp->noteShift, mp->outputs);
        updateInputs(P);
    }
}
void evkp_set_limits(evkp_synth* s, int fm, int wm)
{
    s->limitFm = clampi(fm, 1, EVKP_FM_VOICES);
    s->limitWm = clampi(wm, 1, EVKP_WM_VOICES);
}
/* the processor fell behind (the platform measured it): two element voices of each kind fewer, at least two, and
 * the notes over the new limits fade out now (released ones first, then the oldest held) */
/* Too much to render: one voice fewer than are sounding, of each kind in use, and the oldest note over it fades out
 * (stealing: EVKP_STEAL_FADE). The limit was the pool's (16) until now, so lowering it from there cut nothing that was
 * playing, and the overload went on until everything stopped. */
void evkp_overload(evkp_synth* s)
{
    int fm, wm; poolUse(s, &fm, &wm);
    if (fm > 1 && s->limitFm > fm - 1) s->limitFm = fm - 1;
    if (wm > 1 && s->limitWm > wm - 1) s->limitWm = wm - 1;
    makeRoom(s, 0, 0);
}
void evkp_set_savings(evkp_synth* s, int on) { s->savings = (int8_t)(on != 0); }
void evkp_all_off(evkp_synth* s)
{
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) { s->notes[i].active = 0; s->notes[i].numElems = 0; }
    for (int i = 0; i < EVKP_SLOTS; ++i) s->elems[i].inUse = 0;
}

/* Character, a sample element's (an FM1 addition): a drive (a soft saturation, up to x8 into it, its level kept for
 * quiet signals) and a crush (the wave to fewer bits), before the filters; the FM element can hear the wave before
 * them, after them, or after the filters as well, so the grit can go into an operator. */
EVKP_HOT static float satf(float u) { return u / (1.f + fabsf_(u)); }
static void characterStart(evkp_elemstate* es, const evkp_element* e)
{
    es->tap = 0; es->driveG = 0.f; es->crushQ = 0.f;
    if (!e) return;
    es->tap = (int8_t)(e->tap > 2 ? 2 : e->tap);
    if (e->drive) { es->driveG = 1.f + 7.f * (float)clampi(e->drive, 0, 127) / 127.f; es->driveNorm = ex2(-0.5f * lg2(es->driveG)); }   /* 1/sqrt(gain): quiet waves up a little, loud ones down */
    static const int8_t kBits[8] = { 0, 12, 10, 8, 6, 5, 4, 3 };
    const int bits = kBits[e->crush & 7];
    if (bits) { es->crushQ = (float)(1 << (bits - 1)); es->crushInv = 1.f / es->crushQ; }
}
EVKP_HOT static float character(const evkp_elemstate* es, float x)
{
    if (es->driveG > 0.f) x = satf(es->driveG * x) * es->driveNorm;
    if (es->crushQ > 0.f) { const float q = x * es->crushQ; x = (float)(int)(q + (q < 0.f ? -0.5f : 0.5f)) * es->crushInv; }
    return x;
}

/* the ROM's wave number: preset waves 1-112, the card's 113-124, the single cycles 125-156 (source 3), the model
   engines 157 on (source 4) */
static int waveNumber(int source, int wave)
{
    if (source == 1) return 113 + wave;
    if (source == 3) return 125 + clampi(wave, 0, 31);
    if (source == 4) return 157 + clampi(wave, 0, 98);
    return clampi(wave, 0, 111) + 1;
}
/* A sample element's wave and rate for the note (or a drum key's: e == 0). */
/* ---- the single cycles' cache */
/* (63 taps, Kaiser 7: flat to 0.22 of the rate, -6 dB at 0.25, -43 dB from 0.28: the copies keep 88 % of their band) */
static const float kCycHalfband[16] = {0.317242444f, -0.102927298f, 0.058487990f, -0.038473990f, 0.026770241f, -0.019006314f,
    0.013509385f, -0.009494724f, 0.006534473f, -0.004363623f, 0.002798913f, -0.001702119f, 0.000962829f, -0.000490343f,
    0.000209909f, -0.000060905f};
static inline __attribute__((always_inline)) int cycOffset(int level) { int o = 0; for (int l = 0; l < level; ++l) o += EVKP_CYC_N >> l; return o; }
/* the slot holding wave `number` (512 samples a cycle), decoded and its copies made now if it isn't there; -1 if the
 * wave isn't a 512-sample cycle or every slot is playing another */
static int cycTake(evkp_synth* s, const romwave* w, int number)
{
    const uint8_t* e = w->e;
    if (!(e[1] & 1) || rd32(e + 10) != EVKP_CYC_N || rd32(e + 14) != 0) return -1;   /* (a whole looped cycle only) */
    int slot = -1;
    for (int i = 0; i < EVKP_CYC_SLOTS; ++i) if (s->cycWave[i] == number) { slot = i; break; }
    if (slot >= 0) { s->cycUsed[slot] = s->clock; return slot; }
    /* a slot no sounding element uses, the longest unasked */
    for (int i = 0; i < EVKP_CYC_SLOTS; ++i) {
        int busy = 0;
        for (int k = EVKP_FM_SLOTS; k < EVKP_SLOTS && !busy; ++k) busy = s->elems[k].inUse && (s->elems[k].cycSlot == i || s->elems[k].cycSlot2 == i);
        if (busy) continue;
        if (slot < 0 || s->cycWave[i] == 0 || (s->cycWave[slot] != 0 && s->cycUsed[i] < s->cycUsed[slot])) slot = i;
    }
    if (slot < 0) return -1;
    int16_t* c = s->cyc[slot];
    evkp_stream st;
    streamStart(&st, s, w);
    for (int i = 0; i < EVKP_CYC_N; ++i) c[i] = (int16_t)(streamNext(&st) * 32767.f);
    for (int l = 1; l < EVKP_CYC_LEVELS; ++l) {         /* each copy from the one before: half-band, every other sample */
        const int16_t* x = c + cycOffset(l - 1);
        int16_t* y = c + cycOffset(l);
        const int n = EVKP_CYC_N >> (l - 1), m = n >> 1;
        for (int i = 0; i < m; ++i) {
            float v = 0.5f * (float)x[2 * i];
            for (int k = 0; k < 16; ++k) v += kCycHalfband[k] * ((float)x[(2 * i - (2 * k + 1) + 32 * n) % n] + (float)x[(2 * i + 2 * k + 1) % n]);
            y[i] = (int16_t)clampf(v, -32767.f, 32767.f);
        }
    }
    s->cycWave[slot] = (int16_t)number; s->cycUsed[slot] = s->clock;
    return slot;
}
/* the copy and step for a pitch: the longest copy whose partials all fit under the output's top (step <= 1) */
static inline __attribute__((always_inline)) void cycPitch(evkp_elemstate* es, float step)
{
    int l = 0;
    /* a copy holds its partials to 0.88 of its top. Read at up to 1.5 samples a sample, the top ones fold back no lower
       than 0.34 of the rate (15 kHz), and the next copy down is used only from there: the band then runs from 15 kHz
       up to the top, where 1.13 (no folding at all) would drop it to 11 kHz for half of each octave */
    while (l < EVKP_CYC_LEVELS - 1 && step > 1.5f) { step *= 0.5f; ++l; }
    if (l != es->cycLevel) { es->cycPhase = es->cycPhase * (float)(EVKP_CYC_N >> l) / (float)(EVKP_CYC_N >> es->cycLevel); es->cycLevel = (int8_t)l; }
    es->cycStep = step;
}

static void setupSample(evkp_synth* s, evkp_elemstate* es, const evkp_element* e, const evkp_drumkey* dk, float keyPitch, int vel)
{
    const int source = e ? e->wmSource : dk->source, wave = e ? e->wmWave : dk->wave;
    float pitch, cents;
    if (e) {
        pitch = e->wmFixedPitch ? (float)e->wmFixedNote : keyPitch + (float)e->noteShift;
        cents = (float)e->wmFine * 1.171875f + elementDetuneCents(e->detune);
        es->amsNeg = (int8_t)(e->wmAms < 0 ? -e->wmAms : 0);
    } else {
        int up = 0;
        if (dk->source == 0) { if (dk->wave + 1 == 26) up = 9; else if (dk->wave + 1 == 56) up = 12; }
        pitch = (float)(60 + up + dk->noteShift);
        cents = (float)dk->fine * 1.171875f;
        es->amsNeg = 0;
    }
    cents += s->parts[(int)es->part].tuneCents;               /* the multi's part tuning */
    romwave w;
    es->hasWave = 0; es->model = 0; es->cycSlot = -1; es->cycSlot2 = -1;
    const int number = waveNumber(source, wave);
    if (!romFind(s, number, (int)(pitch + 0.5f), &w)) return;
    es->hasWave = 1;
    if ((w.e[1] & 4) && ((e && e->modelOwn) ? e->modelType : w.e[6]) == EVKP_MODEL_MORPH) {
        /* Morph: two single cycles from the RAM copies, blended (A at 0, B at 1); if the copies can't be had, A alone */
        const uint8_t* set = (e && e->modelOwn) ? e->modelSet : w.e + 7;
        const int na = waveNumber(3, set[0] & 31), nb = waveNumber(3, set[1] & 31);
        romwave wa, wb;
        if (!romFind(s, na, (int)(pitch + 0.5f), &wa) || !romFind(s, nb, (int)(pitch + 0.5f), &wb)) { es->hasWave = 0; return; }
        streamStart(&es->st, s, &wa);
        es->st.gain *= ex2((float)(int8_t)w.e[5] / 40.f * 3.321928095f);
        es->sBase = wa.rate / s->sr * ex2((pitch - wa.root) / 12.f + cents / 1200.f);
        const int sa = cycTake(s, &wa, na);
        es->cycSlot = (int8_t)sa;                    /* (held, so taking B can't give A's slot away) */
        const int sb = sa >= 0 ? cycTake(s, &wb, nb) : -1;
        if (sa >= 0) { es->cycLevel = 0; es->cycPhase = 0.f; es->st.aaOn = 0; cycPitch(es, es->sBase); }
        if (sb >= 0) {
            es->cycSlot2 = (int8_t)sb;
            const float vel01 = (float)vel / 127.f;
            es->mBase = (float)set[2] / 255.f + (float)set[7] / 255.f * vel01;
            es->mSweepAmt = ((float)set[3] - 128.f) / 127.f;
            const float T = 0.05f * (float)(set[4] ? set[4] : 1);
            es->mSweep = 0.f; es->mSweepInc = (float)CTRL / (T * s->sr);
            es->mLfoDepth = 0.5f * (float)set[5] / 255.f;
            es->mLfoInc = 0.05f * ex2(8.f * (float)set[6] / 255.f) * (float)CTRL / s->sr;
            es->mLfoPh = 0.f;
            es->mPos = clampf(es->mBase, 0.f, 1.f); es->mStep = 0.f;
        }
        return;
    }
    if (w.e[1] & 4) {                            /* a model engine: its own pitch, in Hz; the entry's settings or the element's */
        const int own = e && e->modelOwn;
        evkp_model* m = &s->models[(es - s->elems) - EVKP_FM_SLOTS];
        const float hz = 440.f * ex2((pitch - 69.f) / 12.f + cents / 1200.f);
        evkp_model_start(m, own ? e->modelType : w.e[6], own ? e->modelSet : w.e + 7, s->sr, hz, vel, s->clock);
        es->model = 1;
        evkp_stream* st = &es->st;
        st->gain = ex2((float)(int8_t)w.e[5] / 40.f * 3.321928095f);
        st->ended = 0; st->looped = 1; st->aaOn = 0; st->swellG = 1.f;
        es->sBase = hz;
        es->cycSlot = -1;
        return;
    }
    streamStart(&es->st, s, &w);
    es->sBase = w.rate / s->sr * ex2((pitch - w.root) / 12.f + cents / 1200.f);
    es->cycSlot = -1;
    if (source == 3 && e) {
        const int slot = cycTake(s, &w, number);
        if (slot >= 0) { es->cycSlot = (int8_t)slot; es->cycLevel = 0; es->cycPhase = 0.f; es->st.aaOn = 0; cycPitch(es, es->sBase); }
    }
}
static int hasWave(const evkp_synth* s, int source, int wave)
{
    romwave w;
    return romFind(s, waveNumber(source, wave), 60, &w);
}

static void startPan(evkp_synth* s, evkp_elemstate* es, int vel, int note)
{
    const evkp_element* e = es->d;
    segStart(&es->pan, 2, 1.f, e->panLoop < 3 ? e->panLoop : -1, e->panL, 5, e->panR, e->panRR, e->panRL, 2, 0.f, s->sr);
    const int steps = 63 - clampi(e->panHold, 0, 63);
    es->panHold = steps > 0 ? (int32_t)(0.003f * ex2((float)steps / 6.3f) * s->sr / CTRL) : 0;
    const float depth = (float)e->panDepth / 127.f;
    es->panSrc = e->panSource == 0 ? ((float)(vel - 1) / 63.f - 1.f) * depth
               : e->panSource == 1 ? clampf((float)(note - 66) / 32.f, -1.f, 1.f) * depth : 0.f;
    es->lastLfo = 0;
    panGains(panPos(s, es), &es->gL, &es->gR); es->dL = es->dR = 0;
}

static void startNote(evkp_synth* s, evkp_note* n, int note, int drum)
{
    n->active = 1; n->released = 0; n->sustained = 0; n->stealing = 0; n->fadeLeft = 0;
    n->drum = (int8_t)drum; n->alternate = 0; n->drumLoops = 0; n->drumLeft = 0;
    n->note = note; n->started = ++s->counter;
}

static void drumNoteOn(evkp_synth* s, int part, int note, int vel)
{
    const evkp_voice* v = s->parts[part].voice;
    const int key = note - 36;
    if (key < 0 || key >= EVKP_DRUMKEYS || !s->rom) return;
    const evkp_drumkey* dk = &v->keys[key];
    if (!(dk->flags & 3) || !hasWave(s, dk->source, dk->wave)) return;
    const int alt = (dk->flags & 4) != 0;
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) {            /* the same key again, or the choke group: the old one goes */
        evkp_note* n = &s->notes[i];
        if (n->active && n->drum && n->part == part && (n->note == note || (alt && n->alternate))) stealNote(n);
    }
    makeRoom(s, 0, 1);
    evkp_note* nt = newNote(s);
    const int slot = takeSlot(s, 0);
    if (slot < 0) return;
    evkp_elemstate* es = &s->elems[slot];
    nt->elem[0] = (int8_t)slot; nt->numElems = 1;
    es->d = &drumElement; es->wm = 1; es->xm = 0; es->model = 0; es->portaCents = 0; es->portaDecay = 1;
    es->part = (int8_t)part;
    es->dest = (int8_t)(s->multi ? s->parts[part].groups : (dk->flags & 3));
    setupSample(s, es, 0, dk, (float)note, vel);
    characterStart(es, 0);
    const int loops = es->st.looped;
    initOp(s, &es->ops[0], loops ? &drumOpLooping : &drumOp, note, vel, 261.63f);
    for (int i = 1; i < 6; ++i) es->ops[i].outAmp = 0;
    es->level = drumLevelToAmp(dk->level) * voiceVolumeGain(v->volume);
    es->drumFade = 1.f; es->drumFadeMul = 1.f; es->wmEnd = -1.f; es->wmRun = 0;
    if (loops && dk->source == 0) {
        float dbs = 0.f;
        switch (dk->wave + 1) {
            case 102: dbs = 31.f; break; case 105: dbs = 36.f; break; case 106: dbs = 28.f; break;
            case 107: dbs = 26.f; break; case 109: dbs = 150.f; break; case 110: dbs = 78.f; break;
            default: break;
        }
        if (dbs > 0.f) es->drumFadeMul = db2amp(-dbs / s->sr);
    }
    modStart(s, es, note, vel, 0.f, -1);
    es->ctrl = 0; es->startDelay = 0;
    es->amGainWm = 1.f; es->sRatio = 1.f;
    es->pan.lv = 0; es->pan.done = 1; es->panHold = 0;
    es->panSrc = clampf((float)dk->pan / 31.f, -1.f, 1.f);
    es->lastLfo = 0;
    panGains(panPos(s, es), &es->gL, &es->gR); es->dL = es->dR = 0;
    startNote(s, nt, note, 1);
    nt->part = (int8_t)part;
    nt->alternate = (int8_t)alt; nt->drumLoops = (int8_t)loops;
    nt->drumLeft = loops ? (int32_t)(2.75f * s->sr) : 0;
}

static int partOf(const evkp_synth* s, int channel) { return s->multi ? (channel & 15) : 0; }
void evkp_midi_note_on(evkp_synth* s, int channel, int note, int vel)
{
    const int part = partOf(s, channel);
    evkp_part* P = &s->parts[part];
    const evkp_voice* v = P->voice;
    if (vel <= 0) { evkp_midi_note_off(s, channel, note); return; }
    if (!v || !P->on) return;
    note = clampi(note + P->noteShift, 0, 127);
    if (v->isDrumSet) { drumNoteOn(s, part, note, vel); return; }
    /* portamento: poly voices glide from the last note; mono voices always, or only when played legato (fingered) */
    int legato = 0;
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) if (s->notes[i].active && s->notes[i].part == part && !s->notes[i].released && !s->notes[i].stealing) legato = 1;
    if (v->mono) for (int i = 0; i < EVKP_MAX_NOTES; ++i) if (s->notes[i].active && s->notes[i].part == part) stealNote(&s->notes[i]);
    const int glide = P->portamentoOn && v->portamentoTime > 0 && P->lastPitch >= 0 && (!v->mono || v->portamentoMode == 1 || legato);
    const float glideCents = glide ? (float)(P->lastPitch - note) * 100.f : 0.f;
    const float glideSec = 0.0157f * ex2((float)v->portamentoTime / 16.f);       /* measured: 0.13 s at 16, 0.5 at 48, 2 at 80 */
    const float glideDecay = ex2(-(float)CTRL / (glideSec * s->sr) * 1.442695041f);
    P->lastPitch = note;
    /* the elements whose key and velocity ranges take the note: all of them, as the SY77 */
    int pick[EVKP_MAX_ELEMENTS], n = 0, needFm = 0, needWm = 0;
    for (int i = 0; i < v->numElements && i < EVKP_MAX_ELEMENTS; ++i) {
        const evkp_element* e = &v->elements[i];
        if (note < e->noteLo || note > e->noteHi || vel < e->velLo || vel > e->velHi) continue;
        if (e->type == EVKP_WM && e->wmSource != 2 && (!s->rom || !hasWave(s, e->wmSource, e->wmWave))) continue;
        pick[n++] = i;
        if (e->type == EVKP_WM) ++needWm; else ++needFm;
    }
    if (!n) return;
    makeRoom(s, needFm, needWm);
    int voiced = 0;
    for (int i = 0; i < v->numElements; ++i) voiced += v->elements[i].level > 0;
    const float fourGain = voiced >= 4 ? 0.832f : 1.f;
    evkp_note* nt = newNote(s);
    nt->xmLast = 0;
    for (int k = 0; k < n; ++k) {
        const int ei = pick[k];
        const evkp_element* e = &v->elements[ei];
        const int slot = takeSlot(s, e->type != EVKP_WM);
        if (slot < 0) continue;
        evkp_elemstate* es = &s->elems[slot];
        nt->elem[nt->numElems++] = (int8_t)slot;
        es->d = e; es->wm = e->type == EVKP_WM;
        if (!es->wm) es->fmc.gen = 0;                 /* (its inputs worked out afresh at its first block) */
        es->part = (int8_t)part;
        /* a multi sends the whole voice to the part's groups (an element the voice switches off stays off) */
        es->dest = (int8_t)(s->multi ? P->groups : (e->out & 3));
        if (!es->dest) es->dest = 1;
        es->xm = (int8_t)(es->wm && e->wmSource == 2); es->model = 0;
        /* micro tuning: the note's pitch from the voice's table, for the elements that use it */
        const float keyPitch = (float)note + (e->microTuning && v->hasMicro ? (float)v->micro[note & 127] / 1000.f : 0.f);
        if (es->wm && !es->xm) setupSample(s, es, e, 0, keyPitch, vel);
        characterStart(es, es->wm ? e : 0);
        if (es->xm) es->hasWave = 1;
        const float keyHz = 440.f * ex2((keyPitch + (float)(e->noteShift - 69) + (elementDetuneCents(e->detune) + P->tuneCents) / 100.f) / 12.f);
        const int scaleNote = clampi(note + e->noteShift, 0, 127);
        for (int i = 0; i < 6; ++i) initOp(s, &es->ops[i], &e->ops[i], scaleNote, vel, keyHz);
        es->level = levelToAmp(e->level) * voiceVolumeGain(v->volume) * fourGain;
        es->drumFade = 1.f; es->drumFadeMul = 1.f; es->wmEnd = -1.f; es->wmRun = 0;
        es->portaCents = glideCents; es->portaDecay = glideDecay;
        const float rnd = rnd11(&s->rng) * (float)v->randomPitch * 5.3f;
        modStart(s, es, note, vel, rnd, scaleNote);
        es->ctrl = 0;
        es->startDelay = (int32_t)((float)(es->wm ? ei : v->numElements - 1 - ei) * 0.001365f * s->sr);
        es->amGainWm = 1.f; es->sRatio = 1.f;
        startPan(s, es, vel, note);
    }
    if (!nt->numElems) { nt->active = 0; return; }
    startNote(s, nt, note, 0);
    nt->part = (int8_t)part;
}

static void releaseNote(evkp_synth* s, evkp_note* n)
{
    n->released = 1; n->sustained = 0;
    for (int k = 0; k < n->numElems; ++k) {
        evkp_elemstate* es = &s->elems[(int)n->elem[k]];
        for (int i = 0; i < (es->wm ? 1 : 6); ++i) setStage(s, &es->ops[i], 5);   /* (a sample element has only its EG) */
        segRelease(&es->peg, s->sr); segRelease(&es->feg[0], s->sr); segRelease(&es->feg[1], s->sr);
        if (!n->drum) segRelease(&es->pan, s->sr);
        es->panHold = 0;
    }
}
void evkp_midi_note_off(evkp_synth* s, int channel, int note)
{
    const int part = partOf(s, channel);
    const evkp_part* P = &s->parts[part];
    note = clampi(note + P->noteShift, 0, 127);
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) {
        evkp_note* n = &s->notes[i];
        if (n->active && n->part == part && !n->released && !n->drum && !n->stealing && n->note == note) { if (P->sustain) n->sustained = 1; else releaseNote(s, n); }
    }
}
void evkp_midi_controller(evkp_synth* s, int channel, int number, int value)
{
    if (number < 0 || number > 127) return;
    const int part = partOf(s, channel);
    evkp_part* P = &s->parts[part];
    value = clampi(value, 0, 127);
    P->cc[number] = (uint8_t)value;
    P->ccSeen[number >> 3] |= (uint8_t)(1 << (number & 7));
    if (number == 7) P->channelVolume = squared(value);
    if (number == 11 && s->multi) P->expression = squared(value);     /* (expression: as Evenkeel's multi parts) */
    if (number == 65) P->portamentoOn = value >= 64;
    if (number == 64) {
        P->sustain = value >= 64;
        if (!P->sustain) for (int i = 0; i < EVKP_MAX_NOTES; ++i) if (s->notes[i].active && s->notes[i].part == part && s->notes[i].sustained) releaseNote(s, &s->notes[i]);
    } else if (number == 120) {                                        /* all sound off: at once */
        for (int i = 0; i < EVKP_MAX_NOTES; ++i) if (s->notes[i].active && s->notes[i].part == part) endNote(s, &s->notes[i]);
    } else if (number == 123) {                                        /* all notes off: let go, as the keys would be */
        for (int i = 0; i < EVKP_MAX_NOTES; ++i) {
            evkp_note* n = &s->notes[i];
            if (n->active && n->part == part && !n->released && !n->drum && !n->stealing) releaseNote(s, n);
        }
    } else if (number == 121) {
        for (int i = 0; i < 128; ++i) P->cc[i] = 0;
        for (int i = 0; i < 16; ++i) P->ccSeen[i] = 0;
        P->pressure = 0; P->bend = 0; P->channelVolume = 1; P->expression = 1; P->portamentoOn = 1;
    }
    updateInputs(P);
}
void evkp_midi_pitch_bend(evkp_synth* s, int channel, int v) { evkp_part* P = &s->parts[partOf(s, channel)]; P->bend = clampf((float)(v - 8192) / 8192.f, -1.f, 1.f); updateInputs(P); }
void evkp_midi_pressure(evkp_synth* s, int channel, int v) { evkp_part* P = &s->parts[partOf(s, channel)]; P->pressure = (float)clampi(v, 0, 127) / 127.f; updateInputs(P); }
void evkp_note_on(evkp_synth* s, int note, int vel) { evkp_midi_note_on(s, 0, note, vel); }
void evkp_note_off(evkp_synth* s, int note) { evkp_midi_note_off(s, 0, note); }
void evkp_controller(evkp_synth* s, int number, int value) { evkp_midi_controller(s, 0, number, value); }
void evkp_pitch_bend(evkp_synth* s, int v) { evkp_midi_pitch_bend(s, 0, v); }
void evkp_pressure(evkp_synth* s, int v) { evkp_midi_pressure(s, 0, v); }

/* the per-element control step shared by FM and sample elements: modulation, then the pan's target */
EVKP_HOT static void control(evkp_synth* s, evkp_elemstate* es)
{
    modUpdate(s, es);
    es->ctrl = CTRL;
    if (es->panHold > 0) --es->panHold; else segAdvance(&es->pan, CTRL, s->sr);
    float l, r;
    panGains(panPos(s, es), &l, &r);
    es->dL = (l - es->gL) / CTRL; es->dR = (r - es->gR) / CTRL;
}

#define K_FM 15.0731f       /* 1.15 * pi * 2^(33/16): the modulation index at full level and input level 7 */
#define K_FB 3.67696f       /* 1.3 * 2^1.5: operator feedback */
#define INV_2PI 0.159154943f

/* The FM element. Sample by sample (the operators feed each other within a sample and back across samples), in runs
 * of up to SUB samples: each operator's EG steps every sample as always, but its amplitude (the EG level through the
 * dB curve, the AM and the levels) is worked out once a run and ramped across it, and the control step falls on a
 * run's first sample. */
#define SUB 16
/* (renderFm is in the flash: what it calls in the RAM it reaches through pointers) */
static void (*volatile p_control)(evkp_synth*, evkp_elemstate*) = control;
static void (*volatile p_stepEgN)(const evkp_synth*, evkp_opstate*, int) = stepEgN;
static float (*volatile p_modFilter)(evkp_synth*, evkp_elemstate*, float) = modFilter;
#define control(a, b) p_control(a, b)
#define stepEgN(a, b, c) p_stepEgN(a, b, c)
#define modFilter(a, b, c) p_modFilter(a, b, c)
/* (in the flash, reached through a pointer: the operator-at-a-time loops (1, 2) are what play; this one only for an
   element whose operator takes feedback from one after it, rare, and the load test) */
__attribute__((noinline)) static void renderFm(evkp_synth* s, evkp_elemstate* es, float* restrict L, float* restrict R, int m, const float* restrict wmIn, float* restrict fmOut)
{
    const evkp_part* P = &s->parts[(int)es->part];
    const float gainOut = es->level * es->mxLevel * P->volume * P->gain * HEADROOM;
    const int heard = (es->d->out & 3) != 0, skip = s->savings;
    s->stats.fmElementSamples += (uint32_t)m;
    float a0[6], da[6];
    /* each operator's routing, once a call: its two inputs (codes into sig) with their gains, where it writes */
    int c0[6], c1[6], dst[6], accOn[6], noisy = 0;
    float G0[6], G1[6], A0[6], A1[6], sig[11];
    for (int i = 0; i < 6; ++i) {
        const evkp_op* op = es->ops[i].o;
        const int s0 = op->src0, s1 = op->src1;
        c0[i] = (s0 >= 1 && s0 <= 10 && es->ops[i].g0 != 0.f) ? s0 : 0;
        c1[i] = (s1 >= 1 && s1 <= 10 && es->ops[i].g1 != 0.f) ? s1 : 0;
        G0[i] = es->ops[i].g0 * ((c0[i] >= 6 && c0[i] <= 8) ? K_FB : K_FM);
        G1[i] = es->ops[i].g1 * ((c1[i] >= 6 && c1[i] <= 8) ? K_FB : K_FM);
        if (c0[i] == 10 || c1[i] == 10) noisy = 1;
        dst[i] = op->dst >= 1 && op->dst <= 3 ? op->dst : 0;
        accOn[i] = op->oac0 <= 1; A0[i] = (float)op->oac0; A1[i] = (float)op->oac1;
    }
    sig[0] = 0; sig[10] = 0;
    sig[6] = es->fb[1]; sig[7] = es->fb[2]; sig[8] = es->fb[3];
    for (int k = 0; k < m;) {
        if (es->ctrl <= 1) {
            control(s, es);
            for (int i = 0; i < 6; ++i) {
                es->ops[i].inc = u32f((float)es->ops[i].baseInc * es->pitchRatio[i]);
                es->ops[i].am = es->amGain[i];
            }
            es->ctrl = CTRL + 1;
        }
        int n = m - k; if (n > SUB) n = SUB; if (n > es->ctrl - 1) n = es->ctrl - 1;
        es->ctrl -= n;
        int live = 0, nLive = 0;
        for (int i = 0; i < 6; ++i) {
            evkp_opstate* o = &es->ops[i];
            stepEgN(s, o, n);
            const float a1 = opAmp(o);
            a0[i] = o->aNow * (1.f / 32767.f); da[i] = (a1 - o->aNow) * (1.f / 32767.f) / (float)n; o->aNow = a1;
            if (a1 != 0.f || a0[i] != 0.f || !skip) { live |= 1 << i; nLive++; }
        }
        for (int j = 0; j < n; ++j, ++k) {
            /* the signals an operator can take in, by its input code: 0 none, 1 the operator before, 2 the sample
               element, 3-5 the registers this sample, 6-8 last sample's, 9 the sum so far, 10 noise */
            sig[1] = 0; sig[2] = wmIn[k]; sig[3] = sig[4] = sig[5] = 0; sig[9] = 0;
            if (noisy) sig[10] = rnd11(&s->rng);
            for (int i = 0; i < 6; ++i) {
                evkp_opstate* o = &es->ops[i];
                float cur = 0.f;
                if (!(live >> i & 1)) o->phase += o->inc;   /* silent: its output is 0 whatever comes in; its phase runs on */
                else {
                    const float a = a0[i] + da[i] * (float)(j + 1);       /* (with the wave's 1 / 32767 in it) */
                    /* the modulation as a phase: 2^24 a cycle, whole cycles dropped by the shift (no floor) */
                    float q = (sig[c0[i]] * G0[i] + sig[c1[i]] * G1[i]) * (INV_2PI * 16777216.f);
                    q = q > 2.0e9f ? 2.0e9f : (q < -2.0e9f ? -2.0e9f : q);
                    o->phase += o->inc;
                    const uint32_t p = o->phase + ((uint32_t)(int32_t)q << 8);
                    const uint32_t i0 = p >> 23;
                    const float fr = (float)((p >> 7) & 0xffff) * (1.f / 65536.f);
                    const float w0 = (float)o->wave[i0], w1 = (float)o->wave[(i0 + 1) & (WAVE_LEN - 1)];
                    cur = (w0 + fr * (w1 - w0)) * a;
                }
                if (dst[i]) sig[2 + dst[i]] = cur;
                if (accOn[i]) sig[9] = A0[i] * cur + A1[i] * sig[9];
                sig[1] = cur;
            }
            s->stats.operatorSamples += (uint32_t)nLive;
            sig[6] = sig[3]; sig[7] = sig[4]; sig[8] = sig[5];
            const float acc = sig[9];
            fmOut[k] += acc;                        /* before the filters: a "waveform = FM" element takes it from here */
            if (!heard) continue;
            const float y = modFilter(s, es, acc) * gainOut;
            es->gL += es->dL; es->gR += es->dR;
            L[k] += y * es->gL; R[k] += y * es->gR;
        }
    }
    es->reg[1] = sig[3]; es->reg[2] = sig[4]; es->reg[3] = sig[5];
    es->fb[1] = sig[6]; es->fb[2] = sig[7]; es->fb[3] = sig[8];
}
#undef control
#undef stepEgN
#undef modFilter

/* The FM element again, an operator at a time: each operator runs over the whole stretch between two control steps
 * (up to EVKP_CHUNK samples) in one tight loop, reading what feeds it from the buffers of the operators before it, so
 * the per-sample work is the operator's own and nothing else (no input decoding, no routing, no zeroing of signals).
 * The sound is renderFm's, sample for sample: the same arithmetic in the same order for each operator, the EG and the
 * amplitude ramps on the same runs of SUB samples. It works whenever no operator takes feedback from one computed
 * after it (feedback from itself or from one before it is fine: its last sample is in a buffer one sample behind);
 * fmBlockable() says, and renderFm does the rest. */
#define FMB (EVKP_CHUNK + 1)
EVKP_HOT static int fmWriter(const evkp_elemstate* es, int k, int before)   /* the last operator before `before` writing register k */
{
    int w = -1;
    for (int j = 0; j < before; ++j) { const evkp_op* op = es->ops[j].o; if (op->dst == k) w = j; }
    return w;
}
EVKP_HOT static int fmBlockable(const evkp_elemstate* es)
{
    for (int i = 0; i < 6; ++i) {
        const evkp_opstate* o = &es->ops[i];
        const int c[2] = {o->g0 != 0.f ? o->o->src0 : 0, o->g1 != 0.f ? o->o->src1 : 0};
        for (int q = 0; q < 2; ++q)
            if (c[q] >= 6 && c[q] <= 8 && fmWriter(es, c[q] - 5, 6) > i) return 0;   /* feedback from one after it */
    }
    return 1;
}
EVKP_HOT __attribute__((noinline)) static void renderFmBlock(evkp_synth* s, evkp_elemstate* es, float* restrict L, float* restrict R, int m, const float* restrict wmIn, float* restrict fmOut)
{
    const evkp_part* P = &s->parts[(int)es->part];
    const float gainOut = es->level * es->mxLevel * P->volume * P->gain * HEADROOM;
    const int heard = (es->d->out & 3) != 0, skip = s->savings;
    s->stats.fmElementSamples += (uint32_t)m;
    /* out[i][0]: operator i's last sample before the stretch (only read as feedback); out[i][1 + t]: its sample t */
    float out[6][FMB], acc[FMB], noise[FMB], zero[FMB];
    const float* src[6][2];
    float G[6][2];
    int dst[6], accOn[6], noisy = 0;
    float A0[6], A1[6];
    for (int t = 0; t < FMB; ++t) zero[t] = 0.f;
    for (int k = 1; k <= 3; ++k) { const int w = fmWriter(es, k, 6); if (w >= 0) out[w][0] = es->fb[k]; }
    for (int i = 0; i < 6; ++i) {
        const evkp_opstate* o = &es->ops[i];
        const evkp_op* op = o->o;
        const int code[2] = {op->src0, op->src1};
        const float g[2] = {o->g0, o->g1};
        for (int q = 0; q < 2; ++q) {
            const int c = (code[q] >= 1 && code[q] <= 10 && g[q] != 0.f) ? code[q] : 0;
            const float* p = zero;
            if (c == 1) p = i > 0 ? out[i - 1] + 1 : zero;
            else if (c == 2) p = 0;                                     /* (the sample element: wmIn, set per stretch) */
            else if (c >= 3 && c <= 5) { const int w = fmWriter(es, c - 2, i); p = w >= 0 ? out[w] + 1 : zero; }
            else if (c >= 6 && c <= 8) { const int w = fmWriter(es, c - 5, 6); p = w >= 0 ? out[w] : zero; }
            else if (c == 9) p = acc + 1;
            else if (c == 10) { p = noise + 1; noisy = 1; }
            src[i][q] = p;
            G[i][q] = c ? g[q] * ((c >= 6 && c <= 8) ? K_FB : K_FM) : 0.f;
        }
        dst[i] = op->dst >= 1 && op->dst <= 3 ? op->dst : 0;
        accOn[i] = op->oac0 <= 1; A0[i] = (float)op->oac0; A1[i] = (float)op->oac1;
    }
    for (int k = 0; k < m;) {
        if (es->ctrl <= 1) {
            control(s, es);
            for (int i = 0; i < 6; ++i) {
                es->ops[i].inc = u32f((float)es->ops[i].baseInc * es->pitchRatio[i]);
                es->ops[i].am = es->amGain[i];
            }
            es->ctrl = CTRL + 1;
        }
        int n = m - k; if (n > es->ctrl - 1) n = es->ctrl - 1;
        es->ctrl -= n;
        if (noisy) for (int t = 0; t < n; ++t) noise[1 + t] = rnd11(&s->rng);
        for (int t = 0; t < n; ++t) acc[1 + t] = 0.f;
        for (int i = 0; i < 6; ++i) {
            evkp_opstate* o = &es->ops[i];
            const float* s0 = src[i][0] ? src[i][0] : wmIn + k;       /* (each source's sample t at [t]) */
            const float* s1 = src[i][1] ? src[i][1] : wmIn + k;
            const float g0 = G[i][0], g1 = G[i][1];
            float* y = out[i] + 1;
            const int16_t* wave = o->wave;
            uint32_t phase = o->phase;
            const uint32_t inc = o->inc;
            int live = 0;
            for (int r = 0; r < n;) {                                  /* runs of SUB: the EG, then the amplitude ramp */
                int nr = n - r; if (nr > SUB) nr = SUB;
                stepEgN(s, o, nr);
                const float a1 = opAmp(o);
                const float a0 = o->aNow * (1.f / 32767.f), da = (a1 - o->aNow) * (1.f / 32767.f) / (float)nr;
                o->aNow = a1;
                if (a1 == 0.f && a0 == 0.f && skip) {                 /* silent: 0 out, the phase runs on */
                    for (int j = 0; j < nr; ++j) y[r + j] = 0.f;
                    phase += inc * (uint32_t)nr;
                } else {
                    live = 1;
                    for (int j = 0; j < nr; ++j) {
                        const int t = r + j;
                        const float a = a0 + da * (float)(j + 1);
                        float q = (s0[t] * g0 + s1[t] * g1) * (INV_2PI * 16777216.f);
                        q = q > 2.0e9f ? 2.0e9f : (q < -2.0e9f ? -2.0e9f : q);
                        phase += inc;
                        const uint32_t p = phase + ((uint32_t)(int32_t)q << 8);
                        const uint32_t i0 = p >> 23;
                        const float fr = (float)((p >> 7) & 0xffff) * (1.f / 65536.f);
                        const float w0 = (float)wave[i0], w1 = (float)wave[(i0 + 1) & (WAVE_LEN - 1)];
                        y[t] = (w0 + fr * (w1 - w0)) * a;
                    }
                }
                r += nr;
            }
            o->phase = phase;
            if (live) s->stats.operatorSamples += (uint32_t)n;
            if (accOn[i] && !(A0[i] == 0.f && A1[i] == 1.f)) { const float b0 = A0[i], b1 = A1[i]; for (int t = 1; t <= n; ++t) acc[t] = b0 * out[i][t] + b1 * acc[t]; }
            (void)dst;
        }
        for (int t = 0; t < n; ++t) fmOut[k + t] += acc[1 + t];   /* before the filters: a "waveform = FM" element takes it */
        if (heard) filterPanRun(s, es, acc + 1, n, gainOut, L + k, R + k);
        /* each operator's last sample stands before the next stretch (feedback) */
        for (int i = 0; i < 6; ++i) out[i][0] = out[i][n];
        k += n;
    }
    for (int kk = 1; kk <= 3; ++kk) { const int w = fmWriter(es, kk, 6); es->reg[kk] = es->fb[kk] = w >= 0 ? out[w][0] : 0.f; }
}

/* The same, in whole numbers (s->fmBlock 2, a trial: the load test times it against the others on the device). The
 * signals are Q24 (1.0 = 2^24); the modulation becomes phase in one wrapping multiply (the input's top 16 bits by the
 * gain in phase units: whole cycles fall off the top, so no clamp and no floor); the wave is read between its points
 * in Q15; the amplitude is Q16, ramped across each run as in renderFm. Not bit for bit renderFm's: the rounding is
 * whole-number rounding (about -90 dB under the sound). */
#define Q24 16777216.f
/* one operator's run of nr samples in whole numbers (renderFmInt): nin, a constant where it's called, says which
   inputs it reads; the amplitude ramps from q0 by da, its last sample exactly q1 */
/* the operators' sum, acc[t] += y[t] (whole numbers): under rep (0.9.4) in runs of 16 once the start's check passed */
EVKP_HOT __attribute__((noinline)) static void accAdd(int32_t* restrict acc, const int32_t* restrict y, int n)
{
#if EVKP_REP
    if (evkp_rep_on & 2) {
        for (int t = 0; t < n; t += 16) {
            int c = n - t < 16 ? n - t : 16;
            int32_t* pa = acc + t; const int32_t* py = y + t; int32_t t0, t1;
            __asm__ volatile("rep %[c] {\n\t%[t0] = [%[a]+0]\n\t%[t1] = [%[y]++=4]\n\t%[t0] = %[t0] + %[t1]\n\t[%[a]++=4] = %[t0]\n\t}"
                             : [a] "+r"(pa), [y] "+r"(py), [t0] "=&r"(t0), [t1] "=&r"(t1), [c] "+r"(c) : : "memory");
        }
        return;
    }
#endif
    for (int t = 0; t < n; ++t) acc[t] += y[t];
}
static inline __attribute__((always_inline)) uint32_t opRunInt(int32_t* restrict y, const int32_t* restrict s0,
    const int32_t* restrict s1, uint32_t g0, uint32_t g1, const int16_t* restrict wave, uint32_t phase, uint32_t inc,
    int32_t q0, int32_t da, int32_t q1, int nr, int nin)
{
    int32_t a = q0;
#define OP_SAMPLE(j, amp) do { \
        phase += inc; \
        uint32_t p_ = phase; \
        if (nin >= 1) p_ += (uint32_t)(s0[j] >> 8) * g0; \
        if (nin >= 2) p_ += (uint32_t)(s1[j] >> 8) * g1; \
        const uint32_t i0_ = p_ >> 23; \
        const int32_t w0_ = wave[i0_], w1_ = wave[(i0_ + 1) & (WAVE_LEN - 1)]; \
        const int32_t w_ = w0_ + (((w1_ - w0_) * (int32_t)((p_ >> 8) & 0x7fff)) >> 15); \
        y[j] = ((w_ >> 1) * (amp)) >> 6; } while (0)
    for (int j = 0; j < nr - 1; ++j) { a += da; OP_SAMPLE(j, a); }
    OP_SAMPLE(nr - 1, q1);
#undef OP_SAMPLE
    return phase;
}
/* (0.9.12) an FM element's inputs, as renderFmInt reads them (es->fmc): once a note, and after an edit of its voice. In
   the flash (it runs seldom; the RAM's code room is full): renderFmInt calls it through p_fmInputs. */
static int fmWriterF(const evkp_elemstate* es, int k, int before)   /* (fmWriter's copy in the flash, for fmInputs) */
{
    int w = -1;
    for (int j = 0; j < before; ++j) { const evkp_op* op = es->ops[j].o; if (op->dst == k) w = j; }
    return w;
}
static void fmInputs(const evkp_synth* s, evkp_elemstate* es)
{
    int uw = 0, nz = 0;
    for (int i = 0; i < 6; ++i) {
        const evkp_opstate* o = &es->ops[i];
        const evkp_op* op = o->o;
        const int code[2] = {op->src0, op->src1};
        const float g[2] = {o->g0, o->g1};
        for (int q = 0; q < 2; ++q) {
            const int c = (code[q] >= 1 && code[q] <= 10 && g[q] != 0.f) ? code[q] : 0;
            int kind = 0, w = 0;
            if (c == 1) { if (i > 0) { kind = 1; w = i - 1; } }
            else if (c == 2) { kind = 3; uw = 1; }
            else if (c >= 3 && c <= 5) { w = fmWriterF(es, c - 2, i); kind = w >= 0 ? 1 : 0; if (w < 0) w = 0; }
            else if (c >= 6 && c <= 8) { w = fmWriterF(es, c - 5, 6); kind = w >= 0 ? 2 : 0; if (w < 0) w = 0; }
            else if (c == 9) kind = 4;
            else if (c == 10) { kind = 5; nz = 1; }
            es->fmc.src[i][q] = (uint8_t)(kind << 3 | w);
            /* radians per unit in, as 2^32 a cycle for an input's top 16 bits (Q16) */
            const float G = c ? g[q] * ((c >= 6 && c <= 8) ? K_FB : K_FM) : 0.f;
            es->fmc.Gi[i][q] = (int32_t)(G * INV_2PI * 65536.f + (G >= 0.f ? 0.5f : -0.5f));
        }
        es->fmc.accOn[i] = (int8_t)(op->oac0 <= 1 && !(op->oac0 == 0 && op->oac1 == 1));
        es->fmc.A0[i] = (int8_t)op->oac0; es->fmc.A1[i] = (int8_t)op->oac1;
    }
    es->fmc.usesWm = (int8_t)uw; es->fmc.noisy = (int8_t)nz;
    for (int k = 1; k <= 3; ++k) es->fmc.fbw[k] = (int8_t)fmWriterF(es, k, 6);
    es->fmc.gen = s->voiceGen + 1u;
}
static void (*volatile p_fmInputs)(const evkp_synth*, evkp_elemstate*) = fmInputs;
EVKP_HOT __attribute__((noinline)) static void renderFmInt(evkp_synth* s, evkp_elemstate* es, float* restrict L, float* restrict R, int m, const float* restrict wmIn, float* restrict fmOut, int core)
{
#ifdef EVKP_PROF
    uint32_t pt = EVKP_PNOW();
    volatile uint32_t* const pf = evkp_prof_fm[core == 1];
#define PF(k) do { const uint32_t pn_ = EVKP_PNOW(); pf[k] += pn_ - pt; pt = pn_; } while (0)
#else
#define PF(k) (void)0
    (void)core;
#endif
    const evkp_part* P = &s->parts[(int)es->part];
    const float gainOut = es->level * es->mxLevel * P->volume * P->gain * HEADROOM;
    const int heard = (es->d->out & 3) != 0, skip = s->savings;
    s->stats.fmElementSamples += (uint32_t)m;
    int32_t out[6][FMB], acc[FMB], noise[FMB], wm[FMB];
    static int32_t zero[FMB];                           /* (0.9.12: never written, in RAM; was a local filled each block) */
    /* (0.9.12) which input each operator reads and its gain, worked out at the element's first block and again only
       when its voice is edited (they were worked out every block: about 4 % of each half on the FM-1) */
    if (es->fmc.gen != s->voiceGen + 1u) p_fmInputs(s, es);
    for (int k = 1; k <= 3; ++k) { const int w = es->fmc.fbw[k]; if (w >= 0) out[w][0] = (int32_t)(es->fb[k] * Q24); }
    const int32_t* src[6][2];
    for (int i = 0; i < 6; ++i) for (int q = 0; q < 2; ++q) {
        const int v = es->fmc.src[i][q], w = v & 7;
        switch (v >> 3) {
            case 1: src[i][q] = out[w] + 1; break;
            case 2: src[i][q] = out[w]; break;
            case 3: src[i][q] = wm + 1; break;
            case 4: src[i][q] = acc + 1; break;
            case 5: src[i][q] = noise + 1; break;
            default: src[i][q] = zero; break;
        }
    }
    const int32_t (*const Gi)[2] = es->fmc.Gi;
    const int8_t* const accOn = es->fmc.accOn, * const A0 = es->fmc.A0, * const A1 = es->fmc.A1;
    const int usesWm = es->fmc.usesWm, noisy = es->fmc.noisy;
    PF(EVKP_PF_SETUP);
    for (int k = 0; k < m;) {
        if (es->ctrl <= 1) {
            control(s, es);
            for (int i = 0; i < 6; ++i) {
                es->ops[i].inc = u32f((float)es->ops[i].baseInc * es->pitchRatio[i]);
                es->ops[i].am = es->amGain[i];
            }
            es->ctrl = CTRL + 1;
        }
        int n = m - k; if (n > es->ctrl - 1) n = es->ctrl - 1;
        es->ctrl -= n;
        if (noisy) for (int t = 0; t < n; ++t) noise[1 + t] = (int32_t)(rnd11(&s->rng) * Q24);
        if (usesWm) for (int t = 0; t < n; ++t) wm[1 + t] = (int32_t)(clampf(wmIn[k + t], -100.f, 100.f) * Q24);
        for (int t = 0; t < n; ++t) acc[1 + t] = 0;
        PF(EVKP_PF_CTRL);
        for (int i = 0; i < 6; ++i) {
            evkp_opstate* o = &es->ops[i];
            const int32_t* s0 = src[i][0];
            const int32_t* s1 = src[i][1];
            const uint32_t g0 = (uint32_t)Gi[i][0], g1 = (uint32_t)Gi[i][1];
            int32_t* y = out[i] + 1;
            const int16_t* wave = o->wave;
            uint32_t phase = o->phase;
            const uint32_t inc = o->inc;
            int live = 0;
            for (int r = 0; r < n;) {
                int nr = n - r; if (nr > SUB) nr = SUB;
                stepEgN(s, o, nr);
                const float a1 = opAmp(o);
                const int32_t q0 = (int32_t)(minf(o->aNow, 1.99f) * 65536.f), q1 = (int32_t)(minf(a1, 1.99f) * 65536.f);
                o->aNow = a1;
                PF(EVKP_PF_EG);
                if (q0 == 0 && q1 == 0 && skip) {
                    for (int j = 0; j < nr; ++j) y[r + j] = 0;
                    phase += inc * (uint32_t)nr;
                } else {
                    live = 1;
                    const int32_t da = (q1 - q0) / nr;
                    /* (0.9.2) the loop by how many inputs the operator takes (none, the first, both): no loads of
                       inputs it doesn't have, at about 7 cycles a load on the FM-1; and the run's last sample on its
                       own (it takes q1 exactly), so the loop has no test in it. The same arithmetic as before. */
                    const int nin = g1 ? 2 : g0 ? 1 : 0;
                    if (nin == 0) phase = opRunInt(y + r, 0, 0, 0, 0, wave, phase, inc, q0, da, q1, nr, 0);
                    else if (nin == 1) phase = opRunInt(y + r, s0 + r, 0, g0, 0, wave, phase, inc, q0, da, q1, nr, 1);
                    else phase = opRunInt(y + r, s0 + r, s1 + r, g0, g1, wave, phase, inc, q0, da, q1, nr, 2);
                }
                r += nr;
                PF(EVKP_PF_OPS);
            }
            o->phase = phase;
            if (live) s->stats.operatorSamples += (uint32_t)n;
            if (accOn[i]) {                                            /* acc = oac0 * out + oac1 * acc */
                if (A0[i] && A1[i]) accAdd(acc + 1, out[i] + 1, n);
                else if (A0[i]) for (int t = 1; t <= n; ++t) acc[t] = out[i][t];
                else for (int t = 1; t <= n; ++t) acc[t] = 0;
            }
            PF(EVKP_PF_SUM);
        }
        float af[FMB];
        /* (0.9.12) fmOut: 0 when no element of the note takes the FM element in ("waveform = FM") */
        if (fmOut) for (int t = 0; t < n; ++t) { af[t] = (float)acc[1 + t] * (1.f / Q24); fmOut[k + t] += af[t]; }
        else for (int t = 0; t < n; ++t) af[t] = (float)acc[1 + t] * (1.f / Q24);
        if (heard) filterPanRun(s, es, af, n, gainOut, L + k, R + k);
        for (int i = 0; i < 6; ++i) out[i][0] = out[i][n];
        k += n;
        PF(EVKP_PF_OUT);
    }
    for (int kk = 1; kk <= 3; ++kk) { const int w = es->fmc.fbw[kk]; es->reg[kk] = es->fb[kk] = w >= 0 ? (float)out[w][0] * (1.f / Q24) : 0.f; }
    PF(EVKP_PF_SETUP);
#undef PF
}

/* The anti-alias low-pass for a stream read `step` stored samples a output sample: a 4th-order Butterworth at 0.9 of
 * the output's top (0.45 / step of the stored rate), once step passes 1; it stays on for the rest of the note (no
 * switching back and forth, so no step in the sound). Two sections, Q 0.541 and 1.307. */
EVKP_HOT static void aaSet(evkp_stream* st, float step)
{
    if (!st->aaOn) { if (step <= 1.f) return; st->aaOn = 1; st->aaZ[0] = st->aaZ[1] = st->aaZ[2] = st->aaZ[3] = 0.f; }
    const float fc = 0.45f / maxf(step, 1.f);
    const float K = tan_(PI_F * fc), K2 = K * K;
    static const float invQ[2] = {1.f / 0.5411961f, 1.f / 1.3065630f};
    for (int k = 0; k < 2; ++k) {
        const float n = 1.f / (1.f + K * invQ[k] + K2);
        st->aaC[3 * k] = K2 * n; st->aaC[3 * k + 1] = 2.f * (K2 - 1.f) * n; st->aaC[3 * k + 2] = (1.f - K * invQ[k] + K2) * n;
    }
}
EVKP_HOT static float aaRun(evkp_stream* st, float x)
{
    /* (0.9.23) unrolled even though the FM-1's build turns unrolling off for this file (-fno-unroll-loops): the two
       sections in a row are some 12% faster, for 40 bytes of RAM code (Julius Vitkauskas' measurement) */
#if defined(__clang__)
#pragma clang loop unroll(full)
#endif
    for (int k = 0; k < 2; ++k) {                   /* transposed direct form II; b1 = 2 b0, b2 = b0 */
        const float b0 = st->aaC[3 * k], a1 = st->aaC[3 * k + 1], a2 = st->aaC[3 * k + 2];
        float* z = st->aaZ + 2 * k;
        const float y = b0 * x + z[0];
        z[0] = 2.f * b0 * x - a1 * y + z[1];
        z[1] = b0 * x - a2 * y;
        x = y;
    }
    return x;
}

/* the model engines are in the flash (evkp_models.c): reached through pointers kept in RAM */
static void (*volatile model_pitch)(evkp_model*, float) = evkp_model_pitch;
static float (*volatile model_next)(evkp_model*) = evkp_model_next;
static int (*volatile model_silent)(const evkp_model*) = evkp_model_silent;
/* (0.9.9) a sampled wave's run of r samples into x (before its EG): the stream's state in locals through the run,
   the same arithmetic in the same order as renderWm did sample by sample (it read and wrote them in the element's
   state each sample: some 20 loads and stores a sample, at about 7 cycles each on the FM-1) */
EVKP_HOT __attribute__((noinline)) static void wmStream(evkp_synth* s, evkp_stream* st, float step, float* restrict x, int r)
{
    if (st->ended) { for (int j = 0; j < r; ++j) x[j] = 0.f; return; }
    float frac = st->frac, h0 = st->hist[0], h1 = st->hist[1], h2 = st->hist[2], h3 = st->hist[3], swellG = st->swellG;
    const float gain = st->gain;
    const int aaOn = st->aaOn, looped = st->looped;
    /* the decoder's place and state too (streamNext's arithmetic, on locals) */
    uint32_t nx = st->next, base = st->base;
    int32_t pred = st->pred; int index = st->index;
    const uint32_t samples = st->samples, loopStart = st->loopStart;
    const uint8_t* const data = st->data;
    int j = 0;
    for (; j < r; ++j) {
        const float t = frac;
        const float c1 = 0.5f * (h2 - h0), c2 = h0 - 2.5f * h1 + 2.f * h2 - 0.5f * h3, c3 = 0.5f * (h3 - h0) + 1.5f * (h1 - h2);
        x[j] = (((c3 * t + c2) * t + c1) * t + h1) * gain * swellG;
        frac += step;
        int ended = 0;
        while (frac >= 1.f) {
            frac -= 1.f;
            h0 = h1; h1 = h2; h2 = h3;
            float v;
            if (nx >= samples && st->cyc) v = cycleNext(st);
            else if (nx >= samples && !looped) v = 0.f;
            else {
                if (nx >= samples) nx = loopStart;
                if (looped && nx == loopStart) { pred = st->loopPred; index = st->loopIndex; }
                const uint8_t bt = data[nx >> 1];
                const unsigned code = (nx & 1) ? (unsigned)(bt >> 4) : (unsigned)(bt & 15);
                ++nx;
                const int stp = kStep[index];
                int delta = stp >> 3;
                if (code & 4) delta += stp;
                if (code & 2) delta += stp >> 1;
                if (code & 1) delta += stp >> 2;
                pred = clampi(pred + ((code & 8) ? -delta : delta), -32768, 32767);
                index = clampi(index + kIndexAdj[code & 7], 0, 88);
                v = (float)pred * (1.f / 32768.f);
            }
            h3 = aaOn ? aaRun(st, v) : v;
            if (aaOn) ++s->stats.filterSamples;
            ++base;
            if (st->swellLeft && base >= loopStart) {
                st->swellG0 *= st->swellMul;                        /* (holds d, from the loop's start) */
                swellG = 1.f - st->swellG0;
                if (--st->swellLeft == 0) swellG = 1.f;
            }
            if (!looped && !st->cyc && base + 1 >= samples) { ended = 1; break; }
        }
        if (ended) { st->ended = 1; ++j; break; }
    }
    for (; j < r; ++j) x[j] = 0.f;
    st->next = nx; st->base = base; st->pred = pred; st->index = (int8_t)index;
    st->frac = frac; st->hist[0] = h0; st->hist[1] = h1; st->hist[2] = h2; st->hist[3] = h3; st->swellG = swellG;
}
EVKP_HOT __attribute__((noinline)) static void renderWm(evkp_synth* s, evkp_elemstate* es, float* restrict L, float* restrict R, int m, float* restrict wmOut, const float* restrict fmIn)
{
    evkp_opstate* o = &es->ops[0];
    evkp_stream* st = &es->st;
    const evkp_part* P = &s->parts[(int)es->part];
    const float gainOut = es->level * es->mxLevel * P->volume * P->gain * HEADROOM;
    const int heard = (es->d->out & 3) != 0;
    evkp_model* const mo = es->model ? &s->models[(es - s->elems) - EVKP_FM_SLOTS] : 0;
    s->stats.sampleElementSamples += (uint32_t)m;
    /* the wave through its EG into cb; the filters and the pan over each run between control steps (filterRun,
       panRun: their state in registers), as each sample did them. (0.9.9) In runs: up to the next control step or
       the end of the EG's run, whichever is first: the wave's run first (wmStream for a sampled wave), then its EG */
    const int filt = heard || es->tap >= 2, pan = heard || es->tap >= 3;
    const int tap = es->tap, chr = es->driveG > 0.f || es->crushQ > 0.f;
    float cb[EVKP_CHUNK];
    int seg = 0;
#define WM_FLUSH(end) do { const int n_ = (end) - seg; if (n_ > 0 && filt) { \
        filterRun(s, es, cb + seg, n_); \
        if (tap == 2) for (int t_ = seg; t_ < (end); ++t_) wmOut[t_] += cb[t_]; \
        if (pan) panRun(es, cb + seg, n_, gainOut, L + seg, R + seg); } seg = (end); } while (0)
    for (int k = 0; k < m;) {
        if (--es->ctrl <= 0) {
            WM_FLUSH(k);
            control(s, es);
            es->sRatio = es->pitchRatio[0];
            if (mo) {
                model_pitch(mo, es->sBase * es->sRatio);
                if (model_silent(mo)) st->ended = 1;
            } else if (es->cycSlot >= 0) {
                cycPitch(es, es->sBase * es->sRatio);
                if (es->cycSlot2 >= 0) {                 /* Morph: where the blend heads over the next control step */
                    es->mSweep = minf(1.f, es->mSweep + es->mSweepInc);
                    es->mLfoPh += es->mLfoInc; if (es->mLfoPh >= 1.f) es->mLfoPh -= 1.f;
                    const float tri = es->mLfoPh < 0.5f ? 4.f * es->mLfoPh - 1.f : 3.f - 4.f * es->mLfoPh;
                    const float target = clampf(es->mBase + es->mSweepAmt * es->mSweep + es->mLfoDepth * tri, 0.f, 1.f);
                    es->mStep = (target - es->mPos) / (float)CTRL;
                }
            }
            else if (!es->xm) aaSet(st, es->sBase * es->sRatio);
            es->amGainWm = es->amsNeg ? 1.f - minf(1.f, (float)es->amsNeg / 7.f) * (1.f - P->egBias) : es->amGain[0];
        }
        /* the EG and the amplitude a run of up to SUB samples at a time (as an operator's), ramped across it: the
           run ends before the next control step (es->ctrl samples on) */
        if (es->wmRun <= 0) {
            int nr = m - k; if (nr > SUB) nr = SUB; if (nr > es->ctrl) nr = es->ctrl; if (nr < 1) nr = 1;
            const float a0 = es->wmEnd >= 0.f ? es->wmEnd : (o->lv > 0.5f ? db127ToAmp(o->lv) * o->outAmp * es->amGainWm * es->drumFade : 0.f);
            stepEgN(s, o, nr);
            for (int j = 0; j < nr; ++j) es->drumFade *= es->drumFadeMul;
            const float a1 = o->lv > 0.5f ? db127ToAmp(o->lv) * o->outAmp * es->amGainWm * es->drumFade : 0.f;
            es->wmDa = (a1 - a0) / (float)nr; es->wmA = a0; es->wmEnd = a1; es->wmRun = (int16_t)nr;
        }
        /* the run: samples k .. k + r - 1, none of them a control step (sample k's was counted above) */
        int r = m - k; if (r > es->wmRun) r = es->wmRun; if (r > es->ctrl) r = es->ctrl; if (r < 1) r = 1;
        es->ctrl -= r - 1;
        float* const x = cb + k;
        if (es->xm) for (int j = 0; j < r; ++j) x[j] = fmIn ? fmIn[k + j] : 0.f;  /* waveform = FM: the FM element through this element's EG and filter */
        else if (mo) { for (int j = 0; j < r; ++j) x[j] = !st->ended ? model_next(mo) * st->gain : 0.f; }
        else if (es->cycSlot >= 0) {               /* a single cycle from the cache: one read a sample, at any pitch */
            const int n = EVKP_CYC_N >> es->cycLevel, msk = n - 1;
            const int16_t* c = s->cyc[(int)es->cycSlot] + cycOffset(es->cycLevel);
            const int16_t* d = es->cycSlot2 >= 0 ? s->cyc[(int)es->cycSlot2] + cycOffset(es->cycLevel) : 0;
            float ph = es->cycPhase;
            const float inc = es->cycStep, g = st->gain * (1.f / 32767.f);
            for (int j = 0; j < r; ++j) {
                const int i = (int)ph; const float t = ph - (float)i;
                const float y0 = (float)c[(i - 1) & msk], y1 = (float)c[i & msk], y2 = (float)c[(i + 1) & msk], y3 = (float)c[(i + 2) & msk];
                const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                float v = (((c3 * t + c2) * t + c1) * t + y1);
                if (d) {                                 /* Morph: wave B at the same place, and the blend */
                    const float z0 = (float)d[(i - 1) & msk], z1 = (float)d[i & msk], z2 = (float)d[(i + 1) & msk], z3 = (float)d[(i + 2) & msk];
                    const float e1 = 0.5f * (z2 - z0), e2 = z0 - 2.5f * z1 + 2.f * z2 - 0.5f * z3, e3 = 0.5f * (z3 - z0) + 1.5f * (z1 - z2);
                    const float xb = (((e3 * t + e2) * t + e1) * t + z1);
                    es->mPos += es->mStep;
                    v += (xb - v) * es->mPos;
                }
                x[j] = v * g;
                ph += inc; if (ph >= (float)n) ph -= (float)n;
            }
            es->cycPhase = ph;
        }
        else wmStream(s, st, es->sBase * es->sRatio, x, r);
        /* its EG (and the character on the wave itself, before the EG) */
        {
            int run = es->wmRun; float wa = es->wmA;
            const float wd = es->wmDa, we = es->wmEnd;
            for (int j = 0; j < r; ++j) {
                const float a = --run == 0 ? we : (wa += wd);
                const float raw = x[j] * a;
                const float ch = chr ? character(es, x[j]) * a : raw;
                if (tap < 2) wmOut[k + j] += tap ? ch : raw;    /* (heard by an operator only: no filter run) */
                x[j] = ch;
            }
            es->wmRun = (int16_t)run; es->wmA = wa;
        }
        k += r;
    }
    WM_FLUSH(m);
#undef WM_FLUSH
}

/* Is the element still making sound? A released note is let go once all of it has faded below about -90 dB at the
 * output (with the savings on; otherwise once every EG is at its floor, as Evenkeel). */
EVKP_HOT static int elementAlive(const evkp_synth* s, const evkp_elemstate* es, int released)
{
    const float floorAmp = 3e-5f;
    if (es->wm) {
        const evkp_opstate* o = &es->ops[0];
        if (!es->hasWave || (!es->xm && es->st.ended) || o->outAmp <= 0) return 0;
        if (o->hold > 0) return 1;
        if (o->lv <= 0.6f) return 0;
        if (s->savings && released && db127ToAmp(o->lv) * o->outAmp * es->level * HEADROOM < floorAmp) return 0;
        return 1;
    }
    float loudest = 0.f;
    int any = 0;
    for (int i = 0; i < 6; ++i) {
        const evkp_opstate* o = &es->ops[i];
        if (o->outAmp <= 0) continue;
        if (o->hold > 0) return 1;
        if (o->lv > 0.6f) { any = 1; loudest = maxf(loudest, db127ToAmp(o->lv) * o->outAmp * o->cor); }
    }
    if (!any) return 0;
    if (s->savings && released && loudest * es->level * HEADROOM < floorAmp) return 0;
    return 1;
}

static void (*volatile render_fm0)(evkp_synth*, evkp_elemstate*, float*, float*, int, const float*, float*) = renderFm;
/* one chunk (m <= EVKP_CHUNK samples) of every note (core < 0) or one core's notes into that core's bus. (The element
   loops are not inlined here: their buffers would add up in this frame, past the second core's stack: 0.8.8) */
EVKP_HOT static void renderChunk(evkp_synth* s, int m, int core)
{
    float (*const bus)[2][EVKP_CHUNK] = core == 1 ? s->bus1 : s->bus;
    float (*const noteBuf)[2][EVKP_CHUNK] = core == 1 ? s->noteBuf1 : s->noteBuf;
    if (core <= 0) { s->clock += (uint32_t)m; evkp_beat_add(s, (float)m * s->bps / s->sr); }
    for (int b = 0; b < 3; ++b) for (int i = 0; i < m; ++i) bus[b][0][i] = bus[b][1][i] = 0.f;
    for (int ni = 0; ni < EVKP_MAX_NOTES; ++ni) {
        evkp_note* nt = &s->notes[ni];
        if (!nt->active || (core >= 0 && nt->core != core)) continue;
        if (nt->drumLoops && !nt->released && (nt->drumLeft -= m) <= 0) releaseNote(s, nt);
        int used = 0;                            /* which of the three buffers this note's elements write */
        for (int k = 0; k < nt->numElems; ++k) used |= 1 << (s->elems[(int)nt->elem[k]].dest - 1);
        for (int b = 0; b < 3; ++b) if (used >> b & 1) for (int i = 0; i < m; ++i) noteBuf[b][0][i] = noteBuf[b][1][i] = 0.f;
        int anyXm = 0, fmTakesWm = 0;
        for (int k = 0; k < nt->numElems; ++k) {
            const evkp_elemstate* es = &s->elems[(int)nt->elem[k]];
            anyXm |= es->xm;
            if (!es->wm) for (int i = 0; i < 6; ++i) fmTakesWm |= (es->d->ops[i].src0 == 2 && es->d->ops[i].shift0) || (es->d->ops[i].src1 == 2 && es->d->ops[i].shift1);
        }
        /* a "waveform = FM" element that the FM element also takes back in closes a loop: run it a sample at a
           time, so the loop has one sample of delay, as on the hardware */
        const int step = anyXm && fmTakesWm ? 1 : m;
        for (int o = 0; o < m; o += step) {
            const int sm = m - o < step ? m - o : step;
            for (int i = 0; i < sm; ++i) nt->wmOut[i] = nt->fmOut[i] = 0.f;
            if (anyXm && step == 1) nt->wmOut[0] += nt->xmLast;
            float xmOut[EVKP_CHUNK];
            for (int i = 0; i < sm; ++i) xmOut[i] = 0.f;
            /* sample elements first (an operator can take them as its input), then FM, then "waveform = FM" */
            for (int pass = 0; pass < 3; ++pass)
                for (int k = 0; k < nt->numElems; ++k) {
                    evkp_elemstate* es = &s->elems[(int)nt->elem[k]];
                    const int kind = es->xm ? 2 : es->wm ? 0 : 1;
                    if (kind != pass) continue;
                    int wait = 0;
                    if (es->startDelay > 0) { wait = es->startDelay < sm ? es->startDelay : sm; es->startDelay -= wait; }
                    if (wait >= sm) continue;
                    float* oL = noteBuf[es->dest - 1][0] + o + wait; float* oR = noteBuf[es->dest - 1][1] + o + wait;
                    EVKP_P0(t0);
                    if (kind == 0) renderWm(s, es, oL, oR, sm - wait, nt->wmOut + wait, 0);
                    else if (kind == 1) {
                        if (s->fmBlock == 2 && fmBlockable(es)) renderFmInt(s, es, oL, oR, sm - wait, nt->wmOut + wait, anyXm ? nt->fmOut + wait : 0, core);
                        else if (s->fmBlock && fmBlockable(es)) renderFmBlock(s, es, oL, oR, sm - wait, nt->wmOut + wait, nt->fmOut + wait);
                        else render_fm0(s, es, oL, oR, sm - wait, nt->wmOut + wait, nt->fmOut + wait);
                    }
                    else renderWm(s, es, oL, oR, sm - wait, xmOut + wait, nt->fmOut + wait);
                    EVKP_P1(kind == 1 ? EVKP_P_FM : es->model ? EVKP_P_MODEL : es->cycSlot >= 0 ? EVKP_P_CYC : EVKP_P_WM, t0);
                }
            if (anyXm) nt->xmLast = xmOut[sm - 1];
        }
        if (nt->stealing) {                      /* given up for a new note: out over EVKP_STEAL_FADE samples */
            int left = nt->fadeLeft;
            for (int b = 0; b < 3; ++b) {
                if (!(used >> b & 1)) continue;
                left = nt->fadeLeft;
                for (int i = 0; i < m; ++i) {
                    const float g = left > 0 ? (float)left / EVKP_STEAL_FADE : 0.f;
                    bus[b][0][i] += noteBuf[b][0][i] * g; bus[b][1][i] += noteBuf[b][1][i] * g;
                    if (left > 0) --left;
                }
            }
            nt->fadeLeft = (int16_t)(nt->fadeLeft > m ? nt->fadeLeft - m : 0);
            if (nt->fadeLeft <= 0) { endNote(s, nt); continue; }
        } else for (int b = 0; b < 3; ++b) {
            if (!(used >> b & 1)) continue;
            for (int i = 0; i < m; ++i) { bus[b][0][i] += noteBuf[b][0][i]; bus[b][1][i] += noteBuf[b][1][i]; }
        }
        int alive = 0;
        for (int k = 0; k < nt->numElems && !alive; ++k) alive = elementAlive(s, &s->elems[(int)nt->elem[k]], nt->released || nt->drum);
        if ((nt->released || nt->drum) && !alive) endNote(s, nt);
    }
}

/* the outputs are AC-coupled on the SY77: a 5 Hz high-pass on each */
EVKP_HOT static void dcBlock(evkp_synth* s, int c, float* x, int n)
{
    float x1 = s->dcX[c], y1 = s->dcY[c];
    for (int i = 0; i < n; ++i) { const float y = x[i] - x1 + s->dcR * y1; x1 = x[i]; y1 = y; x[i] = y; }
    if (y1 < 1e-20f && y1 > -1e-20f) y1 = 0.f;      /* (dying away in silence it would go denormal: slow on many chips) */
    s->dcX[c] = x1; s->dcY[c] = y1;
}

void evkp_render(evkp_synth* s, float* left, float* right, int n)
{
    s->stats.samples += (uint32_t)n;
    for (int off = 0; off < n; off += EVKP_CHUNK) {
        const int m = n - off < EVKP_CHUNK ? n - off : EVKP_CHUNK;
        renderChunk(s, m, -1);
        for (int i = 0; i < m; ++i) {
            left[off + i] = s->bus[0][0][i] + s->bus[1][0][i] + s->bus[2][0][i];
            right[off + i] = s->bus[0][1][i] + s->bus[1][1][i] + s->bus[2][1][i];
        }
    }
    dcBlock(s, 0, left, n); dcBlock(s, 1, right, n);
}

EVKP_HOT void evkp_render_groups_core(evkp_synth* s, float* const g[4], int n, int core)
{
    if (core <= 0) s->stats.samples += (uint32_t)n;
    float (*const bus)[2][EVKP_CHUNK] = core == 1 ? s->bus1 : s->bus;
    for (int off = 0; off < n; off += EVKP_CHUNK) {
        const int m = n - off < EVKP_CHUNK ? n - off : EVKP_CHUNK;
        renderChunk(s, m, core);
        for (int i = 0; i < m; ++i) {
            g[0][off + i] = bus[0][0][i] + bus[2][0][i]; g[1][off + i] = bus[0][1][i] + bus[2][1][i];
            g[2][off + i] = bus[1][0][i] + bus[2][0][i]; g[3][off + i] = bus[1][1][i] + bus[2][1][i];
        }
    }
}
EVKP_HOT void evkp_render_groups_finish(evkp_synth* s, float* const g[4], int n)
{
    for (int c = 0; c < 4; ++c) dcBlock(s, c, g[c], n);
}
EVKP_HOT void evkp_render_groups(evkp_synth* s, float* const g[4], int n)
{
    evkp_render_groups_core(s, g, n, -1);
    evkp_render_groups_finish(s, g, n);
}
int evkp_split_assign(evkp_synth* s, int share)
{
    int total = 0, given = 0;
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) {
        evkp_note* nt = &s->notes[i];
        if (!nt->active) { nt->core = 0; continue; }
        int w = 0;
        for (int k = 0; k < nt->numElems; ++k) w += s->elems[(int)nt->elem[k]].wm ? 1 : 2;
        total += w;
        if (given + w <= share) { nt->core = 1; given += w; } else nt->core = 0;
    }
    return total;
}

int evkp_active_elements(const evkp_synth* s, int* fm, int* sampled)
{
    int f = 0, a = 0;
    for (int i = 0; i < EVKP_SLOTS; ++i) if (s->elems[i].inUse) { if (isFmSlot(i)) ++f; else ++a; }
    if (fm) *fm = f;
    if (sampled) *sampled = a;
    return f + a;
}
void evkp_meter(const evkp_synth* s, float out[6])
{
    const evkp_note* best = 0;
    for (int i = 0; i < 6; ++i) out[i] = 0;
    for (int i = 0; i < EVKP_MAX_NOTES; ++i) if (s->notes[i].active && !s->notes[i].stealing && (!best || s->notes[i].started > best->started)) best = &s->notes[i];
    if (!best || !best->numElems) return;
    const evkp_elemstate* es = &s->elems[(int)best->elem[0]];
    for (int i = 0; i < 6; ++i) out[5 - i] = minf(1.f, es->ops[i].lv / 127.f);
}
void evkp_take_stats(evkp_synth* s, evkp_stats* out)
{
    *out = s->stats;
    s->stats.samples = s->stats.fmElementSamples = s->stats.operatorSamples = 0;
    s->stats.sampleElementSamples = s->stats.filterSamples = s->stats.steals = s->stats.tailsCut = 0;
}

/* ---- the load model ----
 * What each piece costs on a desktop computer, in nanoseconds a sample, measured one at a time by tools/pocket_cost,
 * and the one factor that turns desktop time into the FM-1's share. EVKP_DEVICE_FACTOR: a typical FM element (six
 * operators sounding and a filter) measures EVKP_COST_FM_ELEMENT ns here; the FM-1's own DX7 engine is reported at
 * about 30% of the chip for 6 notes, 5% a note; 5% of a sample period (22.7 us) is 1.13 us. So the model assumes one
 * SY77 FM element costs the FM-1 what one of its DX7 notes does. Recalibrate on the device. */
#define EVKP_COST_FM_BASE 14.f        /* an FM element's own work a sample (control, mixing, pan) */
#define EVKP_COST_OPERATOR 21.5f      /* each operator computed */
#define EVKP_COST_SAMPLE_ELEMENT 16.f /* a sample element a sample (decoding, interpolation, its EG) */
#define EVKP_COST_FILTER 6.5f         /* a filter run a sample */
#define EVKP_COST_FM_ELEMENT (EVKP_COST_FM_BASE + 6.f * EVKP_COST_OPERATOR + EVKP_COST_FILTER)
#define EVKP_DEVICE_FACTOR (1133.f / EVKP_COST_FM_ELEMENT)
float evkp_load(const evkp_stats* st, float sr)
{
    if (!st->samples) return 0.f;
    const float ns = EVKP_COST_FM_BASE * (float)st->fmElementSamples + EVKP_COST_OPERATOR * (float)st->operatorSamples
                   + EVKP_COST_SAMPLE_ELEMENT * (float)st->sampleElementSamples + EVKP_COST_FILTER * (float)st->filterSamples;
    const float seconds = (float)st->samples / sr;
    return ns * EVKP_DEVICE_FACTOR * 1e-9f / seconds;
}
float evkp_effects_load(float nsPerSample) { return nsPerSample * EVKP_DEVICE_FACTOR * 1e-9f * 44100.f; }

#if EVKP_REP
/* (0.9.4) the start's check of the rep loops against C: made-up values through accAdd both ways (runs of 1..40),
   bit for bit; with tick() (24 MHz on the FM-1), the cycles an element each way, in tenths (x150: 360 MHz), over 512
   elements in runs of 32. Leaves evkp_rep_on set (2: the operators' sum) only if they matched. */
int evkp_rep_check(void* scratch, uint32_t (*tick)(void), uint32_t* cycC, uint32_t* cycRep)
{
    int32_t* const A0 = (int32_t*)scratch, * const A1 = A0 + 40, * const Y = A0 + 80;
    void (*volatile add)(int32_t* restrict, const int32_t* restrict, int) = accAdd;
    uint32_t r = 12345u; int okAdd = 1;
    for (int trial = 0; trial < 40 && okAdd; ++trial) {
        const int n = 1 + trial;
        for (int t = 0; t < 40; ++t) {
            r = r * 1664525u + 1013904223u; Y[t] = (int32_t)r >> 2;
            r = r * 1664525u + 1013904223u; A0[t] = A1[t] = (int32_t)r >> 2;
        }
        evkp_rep_on = 0; add(A0, Y, n);
        evkp_rep_on = 2; add(A1, Y, n);
        for (int t = 0; t < 40; ++t) if (A0[t] != A1[t]) okAdd = 0;
    }
    if (tick) for (int way = 0; way < 2; ++way) {
        evkp_rep_on = way ? 2 : 0;
        const uint32_t t0 = tick();
        for (int i = 0; i < 16; ++i) add(A0, Y, 32);
        const uint32_t t = tick() - t0;
        *(way ? cycRep : cycC) = t * 150u / 512u;
    }
    evkp_rep_on = okAdd << 1;
    return evkp_rep_on;
}
#endif
