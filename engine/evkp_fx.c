/* Evenkeel FM1 - the SY77's effects. See evkp_fx.h; this follows Evenkeel's core/Effects.cpp line for line where it
 * can, and the comments there say why each number is what it is. */
#include "evkp_fx.h"
#include "evkp.h"      /* (EVKP_P0, EVKP_P1: where the time goes) */

#define PI_F 3.14159265358979f
#define AINL __attribute__((always_inline))
#define QSCALE 16384.f              /* 16-bit delay memory: +-2 full scale */

/* ------------------------------------------------------------------ small maths (no libm on the device) */
typedef union { float f; uint32_t u; int32_t i; } fbits;
static float ex2(float x)
{
    if (x < -126.f) return 0.f;
    if (x > 127.f) x = 127.f;
    int i = (int)x; if ((float)i > x) --i;
    const float f = x - (float)i;
    const float p = 1.f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * (0.0013333f + f * 0.0001540f)))));
    fbits b; b.f = p; b.i += i << 23; return b.f;
}
static float lg2(float x)
{
    fbits b; b.f = x;
    const int e = (int)((b.u >> 23) & 255) - 127;
    b.u = (b.u & 0x007fffffu) | 0x3f800000u;
    const float m = b.f, t = (m - 1.f) / (m + 1.f), t2 = t * t;
    return (float)e + 2.885390082f * t * (1.f + t2 * (0.333333333f + t2 * (0.2f + t2 * (0.142857143f + t2 * 0.111111111f))));
}
static float powf_(float a, float b) { return a <= 0.f ? 0.f : ex2(b * lg2(a)); }
static float expf_(float x) { return ex2(x * 1.442695041f); }
static float sqrtf_(float x) { return x <= 0.f ? 0.f : ex2(0.5f * lg2(x)); }
static float log10f_(float x) { return lg2(x) * 0.301029996f; }
static float fabsf_(float x) { return x < 0 ? -x : x; }
static float minf(float a, float b) { return a < b ? a : b; }
static float maxf(float a, float b) { return a > b ? a : b; }
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static float floorf_(float x) { int i = (int)x; return (float)(i - ((float)i > x)); }
static float sin2pi(float p)
{
    p -= floorf_(p);
    float x = p < 0.5f ? p : p - 1.f;
    const float s = x < 0 ? -1.f : 1.f;
    x = fabsf_(x); if (x > 0.25f) x = 0.5f - x;
    const float r = 2.f * PI_F * x, r2 = r * r;
    return s * r * (1.f - r2 * (0.16666667f - r2 * (0.0083333333f - r2 * (0.000198412698f - r2 * 0.0000027557319f))));
}
static float tanhf_(float x)
{
    if (x > 9.f) return 1.f;
    if (x < -9.f) return -1.f;
    const float e = ex2(2.885390082f * x);
    return (e - 1.f) / (e + 1.f);
}

/* ------------------------------------------------------------------ the parameters (Evenkeel's tables) */
enum { K_NONE, K_MODFREQ, K_PCT100, K_MODDELAY, K_PCT99, K_PHASE, K_REVTIME, K_LPF, K_HPF, K_INITDELAY, K_DELAY300,
       K_DELAY152, K_DELAY50, K_ROOMSIZE, K_DIRECTION, K_GAINDB, K_BRILLIANCE, K_HIGHCTL };
static const uint8_t kModKinds[5][4] = {
    {0}, {K_MODFREQ, K_PCT100, K_PCT100, 0}, {K_MODFREQ, K_PCT100, K_MODDELAY, K_PCT99}, {K_MODFREQ, K_PCT100, 0, 0},
    {K_MODFREQ, K_PCT100, K_PHASE, 0}};
#define REVERB_ {K_REVTIME, K_LPF, K_INITDELAY, 0}
#define ER_ {K_ROOMSIZE, K_LPF, K_INITDELAY, 0}
#define FBER_ {K_ROOMSIZE, K_LPF, K_PCT99, 0}
static const uint8_t kRevKinds[41][4] = {
    {0}, REVERB_, REVERB_, REVERB_, REVERB_, REVERB_, REVERB_, REVERB_, REVERB_,
    {K_DELAY300, K_DELAY300, K_PCT99, 0}, {K_DELAY300, K_DELAY300, K_PCT99, 0}, {K_DELAY152, K_DELAY152, K_PCT99, 0},
    {K_DELAY50, K_HPF, K_LPF, 0}, {K_DELAY50, K_DELAY50, K_LPF, 0}, {K_DELAY152, K_DELAY152, K_PCT99, 0},
    {K_ROOMSIZE, K_PCT99, K_DIRECTION, 0}, ER_, ER_, ER_, FBER_, FBER_, FBER_,
    {K_REVTIME, K_DELAY152, K_PCT99, 0}, {K_REVTIME, K_DELAY152, K_DELAY152, 0}, {K_REVTIME, K_DELAY152, K_PCT99, 0},
    {K_GAINDB, K_GAINDB, K_GAINDB, 0}, {K_BRILLIANCE, K_DELAY300, K_PCT99, 0}, {K_BRILLIANCE, K_DELAY300, K_PCT99, 0},
    {K_HPF, K_GAINDB, K_LPF, 0}, {K_BRILLIANCE, K_DELAY300, K_PCT99, 0}, {K_BRILLIANCE, K_DELAY300, K_PCT99, 0},
    {K_REVTIME, K_PCT100, K_PCT100, 0}, {K_DELAY300, K_PCT99, K_PCT100, 0}, {K_DELAY300, K_PCT99, K_PCT100, 0},
    {K_PCT100, K_HPF, K_LPF, 0}, {K_DELAY152, K_DELAY152, K_PCT99, 0}, {K_BRILLIANCE, K_BRILLIANCE, K_GAINDB, 0},
    {K_PCT100, K_PCT100, K_LPF, 0}, {K_REVTIME, K_REVTIME, K_HIGHCTL, 0}, {K_DELAY152, K_PCT99, K_REVTIME, 0},
    {K_REVTIME, K_DELAY152, K_PCT99, 0}};

static float value(int k, int r)
{
    switch (k) {
        case K_MODFREQ:   return minf(20.f, 0.2f + 0.2f * (float)r);
        case K_MODDELAY:  return minf(15.f, 0.2f + 0.2f * (float)r);
        case K_PCT100:    return (float)clampi(r, 0, 100);
        case K_PCT99:     return (float)clampi(r, 0, 99);
        case K_PHASE:     return (float)(clampi(r, 0, 16) - 8);
        case K_REVTIME:   return r <= 27 ? 0.3f + 0.1f * (float)r : r <= 30 ? 3.f + (float)(r - 27) / 3.f : minf(6.3f, 4.f + 0.209f * (float)(r - 30));
        case K_LPF:       return r >= 14 ? 0.f : 1250.f * powf_(12000.f / 1250.f, (float)r / 13.f);
        case K_HPF:       return r <= 0 ? 0.f : 160.f * powf_(1000.f / 160.f, (float)((r < 8 ? r : 8) - 1) / 7.f);
        case K_INITDELAY: return clampf((float)r, 0.1f, 50.f);
        case K_DELAY300:  return clampf(4.f * (float)r, 0.1f, 300.f);
        case K_DELAY152:  return clampf(4.f * (float)r, 0.1f, 152.f);
        case K_DELAY50:   return clampf(0.5f * (float)r, 0.1f, 50.f);
        case K_ROOMSIZE:  return minf(3.2f, 0.5f + 0.1f * (float)r);
        case K_DIRECTION: return r ? 1.f : 0.f;
        case K_GAINDB:    return (float)(clampi(r, 0, 12) - 6) * 2.f;
        case K_BRILLIANCE:return (float)clampi(r, 0, 12);
        case K_HIGHCTL:   return minf(1.f, 0.1f + 0.1f * (float)r);
        default: return 0.f;
    }
}
static float largest(int k)        /* the value at its largest raw setting (for laying out memory) */
{
    switch (k) {
        case K_DELAY300: return 300.f; case K_DELAY152: return 152.f; case K_DELAY50: return 50.f;
        case K_ROOMSIZE: return 3.2f; case K_INITDELAY: return 50.f; default: return 0.f;
    }
}

/* ------------------------------------------------------------------ DSP pieces */
AINL static inline int16_t q16(float x)
{
    /* toward zero (rounding would leave the feedback loops a last-bit hum forever), then held to +-32767 in whole
       numbers: min and max without a branch (a taken branch is some 6 of the FM-1's cycles). The same as clamping
       first for anything under 131072 (8 x full scale), far past what reaches a delay line */
    int32_t i = (int32_t)(x * QSCALE);
    i = i > 32767 ? 32767 : i;
    i = i < -32767 ? -32767 : i;
    return (int16_t)i;
}
static void dlTake(evkp_dline* d, int16_t** mem, int* left, int need)
{
    int len = need > 0 ? need + 3 : 0;
    if (len > *left) len = *left;
    if (len < 4) len = 0;
    d->buf = len ? *mem : 0; d->len = len; d->w = 0;
    for (int i = 0; i < len; ++i) d->buf[i] = 0;
    *mem += len; *left -= len;
}
AINL static inline void dlPush(evkp_dline* d, float x) { if (!d->len) return; d->buf[d->w] = q16(x); if (++d->w >= d->len) d->w = 0; }
AINL static inline float dlTapI(const evkp_dline* d, int t)                /* t whole samples ago (1 <= t <= len - 2) */
{
    if (!d->len) return 0.f;
    if (t < 1) t = 1; else if (t > d->len - 2) t = d->len - 2;
    int a = d->w - t; if (a < 0) a += d->len;
    return (float)d->buf[a] * (1.f / QSCALE);
}
AINL static inline float dlTap(const evkp_dline* d, float t)              /* t samples ago (fractional; t >= 1) */
{
    if (!d->len) return 0.f;
    t = clampf(t, 1.f, (float)(d->len - 2));
    const int i = (int)t; const float f = t - (float)i;
    int a = d->w - i; if (a < 0) a += d->len;
    int b = a - 1; if (b < 0) b += d->len;
    const float x = (float)d->buf[a], y = (float)d->buf[b];
    return (x + (y - x) * f) * (1.f / QSCALE);
}
static void dlClear(evkp_dline* d) { for (int i = 0; i < d->len; ++i) d->buf[i] = 0; d->w = 0; }

static void bqThru(evkp_biquad* b) { b->b0 = 1; b->b1 = b->b2 = b->a1 = b->a2 = 0; }
static void bqClear(evkp_biquad* b) { b->z1 = b->z2 = 0; }
AINL static inline float bq(evkp_biquad* b, float x) { const float y = b->b0 * x + b->z1; b->z1 = b->b1 * x - b->a1 * y + b->z2; b->z2 = b->b2 * x - b->a2 * y; return y; }
static void bqLowpass(evkp_biquad* b, float hz, float sr)
{
    hz = clampf(hz, 20.f, sr * 0.45f);
    const float c = sin2pi(hz / sr + 0.25f), al = sin2pi(hz / sr) / (2.f * 0.707f), a0 = 1 + al;
    b->b0 = (1 - c) / 2 / a0; b->b1 = (1 - c) / a0; b->b2 = b->b0; b->a1 = -2 * c / a0; b->a2 = (1 - al) / a0;
}
static void bqHighpass(evkp_biquad* b, float hz, float sr)
{
    hz = clampf(hz, 10.f, sr * 0.45f);
    const float c = sin2pi(hz / sr + 0.25f), al = sin2pi(hz / sr) / (2.f * 0.707f), a0 = 1 + al;
    b->b0 = (1 + c) / 2 / a0; b->b1 = -(1 + c) / a0; b->b2 = b->b0; b->a1 = -2 * c / a0; b->a2 = (1 - al) / a0;
}
static void bqPeak(evkp_biquad* b, float hz, float sr, float db)
{
    const float A = ex2(db / 40.f * 3.321928095f), al = sin2pi(hz / sr) / (2.f * 0.9f), c = sin2pi(hz / sr + 0.25f), a0 = 1 + al / A;
    b->b0 = (1 + al * A) / a0; b->b1 = -2 * c / a0; b->b2 = (1 - al * A) / a0; b->a1 = b->b1; b->a2 = (1 - al / A) / a0;
}
static void bqShelf(evkp_biquad* b, float hz, float sr, float db, int high)
{
    const float A = ex2(db / 40.f * 3.321928095f), c = sin2pi(hz / sr + 0.25f), s = sin2pi(hz / sr);
    const float al = s / 2 * 1.414213562f, sa = 2 * sqrtf_(A) * al;
    if (!high) {
        const float a0 = (A + 1) + (A - 1) * c + sa;
        b->b0 = A * ((A + 1) - (A - 1) * c + sa) / a0; b->b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0;
        b->b2 = A * ((A + 1) - (A - 1) * c - sa) / a0; b->a1 = -2 * ((A - 1) + (A + 1) * c) / a0; b->a2 = ((A + 1) + (A - 1) * c - sa) / a0;
    } else {
        const float a0 = (A + 1) - (A - 1) * c + sa;
        b->b0 = A * ((A + 1) + (A - 1) * c + sa) / a0; b->b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
        b->b2 = A * ((A + 1) + (A - 1) * c - sa) / a0; b->a1 = 2 * ((A - 1) - (A + 1) * c) / a0; b->a2 = ((A + 1) - (A - 1) * c - sa) / a0;
    }
}

/* ------------------------------------------------------------------ the reverb (eight lines, input diffusion) */
static const int kBase[8] = {1153, 1327, 1559, 1801, 2063, 2347, 2617, 2903};
static const int kApBase[4] = {142, 107, 379, 277};
static int fdnLengths(float size, float rate, int len[8], int apLen[4])
{
    const float scale = rate / 44100.f;
    size = clampf(size, 0.2f, 2.2f);
    int total = 0;
    for (int i = 0; i < 8; ++i) { len[i] = (int)((float)kBase[i] * size * scale); if (len[i] < 8) len[i] = 8; total += len[i] + 3; }
    for (int i = 0; i < 4; ++i) { apLen[i] = (int)((float)kApBase[i] * scale * minf(1.5f, 0.5f + size * 0.5f)); if (apLen[i] < 4) apLen[i] = 4; total += apLen[i] + 3; }
    return total;
}
static int fdnNeed(float size, float predelayMs, float rate)
{
    int len[8], ap[4];
    return fdnLengths(size, rate, len, ap) + (int)(predelayMs * 0.001f * rate) + 1 + 3;
}
static void fdnLayout(evkp_fdn* r, int16_t** mem, int* left, float size, float predelayMs, float rate)
{
    fdnLengths(size, rate, r->len, r->apLen);
    /* the lines and diffusers hold exactly their delay (dlTake adds 3): the oldest sample is the one about to be
       written over, read and written in one place (fdnOld, fdnNew) */
    for (int i = 0; i < 8; ++i) dlTake(&r->lines[i], mem, left, r->len[i] - 3);
    for (int i = 0; i < 4; ++i) dlTake(&r->ap[i], mem, left, r->apLen[i] - 3);
    dlTake(&r->pre, mem, left, (int)(predelayMs * 0.001f * rate) + 1);
    r->size = size; r->predelayMs = predelayMs;
}
static void fdnClear(evkp_fdn* r)
{
    r->hpX = r->hpY = r->olL = r->olR = 0;
    dlClear(&r->pre);
    for (int i = 0; i < 8; ++i) { dlClear(&r->lines[i]); r->lp[i] = 0; }
    for (int i = 0; i < 4; ++i) dlClear(&r->ap[i]);
}
/* A one-pole low-pass's coefficient (y += (x - y)(1 - a)) for a cutoff, as Evenkeel's at the output rate sr. At half
 * the rate the same formula damps less (the cutoff sits nearer the top of the band), so there the coefficient is the
 * one whose gain matches the full-rate filter's at a fifth of the half rate (4.4 kHz at 44.1 kHz): the tails then
 * lose their top end as fast as Evenkeel's do, a rule for every half-rate one-pole. */
static float onePole(float hz, float rate, float sr)
{
    const float af = expf_(-2 * PI_F * hz / sr);
    if (rate >= sr) return af;
    const float fr = 0.2f * rate;
    const float cf = sin2pi(fr / sr + 0.25f), ch = sin2pi(fr / rate + 0.25f);
    const float G2 = (1 - af) * (1 - af) / (1 - 2 * af * cf + af * af);
    if (G2 >= 0.99999f) return 0.f;
    const float A = 1 - G2, B = 1 - G2 * ch, D = B * B - A * A;
    const float a = (B - sqrtf_(D > 0 ? D : 0)) / A;
    return clampf(a, 0.f, 0.9999f);
}
/* as Reverb::set (the size is the layout's) */
static void fdnSet(evkp_fdn* r, float rate, float sr, float t60, float dampHz, float diffusion, float predelayMs, float outLpfHz, float levelDb)
{
    t60 = maxf(0.1f, t60);
    for (int i = 0; i < 8; ++i) r->g[i] = ex2(-3.f * (float)r->len[i] / (t60 * rate) * 3.321928095f);
    r->damp = dampHz <= 0 ? 0.05f : onePole(dampHz, rate, sr);
    r->diff = clampf(diffusion, 0.f, 0.85f);
    r->preLen = (int)(predelayMs * 0.001f * rate); if (r->preLen < 1) r->preLen = 1;
    r->hpA = expf_(-2 * PI_F * 250.f / rate);
    r->outGain = 0.891f * 0.6f * 1.78f * (1.8f / t60) * ex2(levelDb / 20.f * 3.321928095f);
    r->olp = outLpfHz > 0 ? onePole(outLpfHz, rate, sr) : 0.f;
}
AINL static inline float fdnOld(const evkp_dline* d) { return (float)d->buf[d->w] * (1.f / QSCALE); }
AINL static inline void fdnNew(evkp_dline* d, float x) { d->buf[d->w] = q16(x); if (++d->w >= d->len) d->w = 0; }
AINL static inline float fdnDiffuse(evkp_fdn* r, int i, float x)
{
    const float d = fdnOld(&r->ap[i]), v = x + r->diff * d;
    fdnNew(&r->ap[i], v);
    return d - r->diff * v;
}
/* (in the RAM on the FM-1: the reverbs' network is the effects' busiest code, and the flash is slow when its cache
   misses; reached from the flash through a pointer) */
EVKP_HOT __attribute__((noinline)) static void fdnProcess(evkp_fdn* r, float in, float* outL, float* outR)
{
    if (!r->ap[3].len) { *outL = *outR = 0.f; return; }    /* (no room for it: laid out last, so all or none) */
    r->hpY = r->hpA * (r->hpY + in - r->hpX); r->hpX = in; in = r->hpY;
    dlPush(&r->pre, in);
    float x = dlTapI(&r->pre, r->preLen);
    for (int i = 0; i < 4; ++i) x = fdnDiffuse(r, i, x);
    float o[8], h[8];
    for (int i = 0; i < 8; ++i) {
        const float y = fdnOld(&r->lines[i]);
        r->lp[i] = y + (r->lp[i] - y) * r->damp;
        o[i] = r->lp[i] * r->g[i]; h[i] = o[i];
    }
    for (int s = 1; s < 8; s <<= 1)
        for (int i = 0; i < 8; i += 2 * s)
            for (int j = i; j < i + s; ++j) { const float a = h[j], b = h[j + s]; h[j] = a + b; h[j + s] = a - b; }
    for (int i = 0; i < 8; ++i) fdnNew(&r->lines[i], h[i] * 0.35355339f + x * 0.5f);
    float l = (o[0] - o[2] + o[4] - o[6]) * r->outGain, rr = (o[1] + o[3] - o[5] - o[7]) * r->outGain;
    if (r->olp > 0) { r->olL = l + (r->olL - l) * r->olp; r->olR = rr + (r->olR - rr) * r->olp; l = r->olL; rr = r->olR; }
    *outL = l; *outR = rr;
}
/* Light: lines 2, 4, 6 and 8 (the longer of each pair, so the echoes come as far apart as the eight's longest) and the
   first two diffusers; with half the lines its output is turned up 4 dB, to the eight's level on noise (measured) */
static void fdnLight(evkp_fdn* r, float in, float* outL, float* outR)
{
    if (!r->ap[3].len) { *outL = *outR = 0.f; return; }
    r->hpY = r->hpA * (r->hpY + in - r->hpX); r->hpX = in; in = r->hpY;
    dlPush(&r->pre, in);
    float x = dlTapI(&r->pre, r->preLen);
    x = fdnDiffuse(r, 0, x); x = fdnDiffuse(r, 1, x);
    float o[4];
    for (int i = 0; i < 4; ++i) {
        const int k = 2 * i + 1;
        const float y = fdnOld(&r->lines[k]);
        r->lp[k] = y + (r->lp[k] - y) * r->damp;
        o[i] = r->lp[k] * r->g[k];
    }
    const float a = o[0] + o[1], b = o[0] - o[1], c = o[2] + o[3], d = o[2] - o[3];
    fdnNew(&r->lines[1], 0.5f * (a + c) + x * 0.5f); fdnNew(&r->lines[3], 0.5f * (b + d) + x * 0.5f);
    fdnNew(&r->lines[5], 0.5f * (a - c) + x * 0.5f); fdnNew(&r->lines[7], 0.5f * (b - d) + x * 0.5f);
    const float g = 1.6f * r->outGain;
    float l = (o[0] - o[2]) * g, rr = (o[1] - o[3]) * g;
    if (r->olp > 0) { r->olL = l + (r->olL - l) * r->olp; r->olR = rr + (r->olR - rr) * r->olp; l = r->olL; rr = r->olR; }
    *outL = l; *outR = rr;
}

/* ------------------------------------------------------------------ the units */
typedef struct { float size, damp, diff, levelDb; } revchar;
static const revchar kRevChar[9] = {{1, 8000, 0.6f, 0},
    {1.25f, 11200, 0.7f, 6.1f}, {0.6f, 13800, 0.65f, 2.5f}, {0.8f, 11600, 0.8f, 3.6f}, {1.7f, 5700, 0.7f, 7.9f},
    {0.5f, 17400, 0.6f, 1.2f}, {1.0f, 11400, 0.7f, 4.1f}, {0.35f, 16900, 0.5f, -0.2f}, {0.4f, 36000, 0.25f, -0.3f}};
static float combLevel(int t, float t60)
{
    float l = 6.1f;
    switch (t) { case 22: l = -4.4f; break; case 23: l = -4.2f; break; case 24: l = -1.1f; break; case 31: l = 6.55f; break;
                 case 38: l = -2.5f; break; case 39: l = -1.15f; break; case 40: l = -1.7f; break; default: break; }
    return t == 31 ? l : l + 9.4f * log10f_(maxf(0.1f, t60) / 1.8f);
}
static float erLevel(int t)
{
    switch (t) { case 15: return 5.5f; case 16: return 3.9f; case 17: return -3.1f; case 18: return -4.6f;
                 case 19: return 5.4f; case 20: return -1.9f; case 21: return -4.1f; default: return 0.f; }
}
static float erSpan(int t)          /* seconds per unit of room size */
{
    return t == 15 ? 0.084f : (t == 20 || t == 21) ? 0.109f : (t == 17 || t == 18) ? 0.153f : t == 19 ? 0.10f : 0.085f;
}
static int hasFdn(int t) { return (t >= 1 && t <= 8) || (t >= 22 && t <= 24) || t == 31 || t >= 38; }

/* A reverb unit's memory for its type at a rate: the delay lines (ms) and the reverbs it needs, at the values set
 * (useMax 0) or at their largest (useMax 1). apply: lay them out; otherwise only count. Returns the samples. */
static int revLayout(evkp_fxunit* u, float rate, int useMax, int apply)
{
    const int t = clampi(u->p.type, 0, 40);
    float v[4];
    for (int i = 0; i < 4; ++i) { const int k = kRevKinds[t][i]; v[i] = useMax && largest(k) > 0 ? largest(k) : value(k, u->p.p[i]); }
    float dms[4] = {0, 0, 0, 0}, fs[2] = {0, 0}, fpd[2] = {0, 0};
    int extra[4] = {0, 0, 0, 0};
    switch (t) {
        case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: fs[0] = kRevChar[t].size; fpd[0] = 50.f; break;
        case 9: case 10: case 11: dms[0] = v[0]; dms[1] = v[1]; break;
        case 12: dms[0] = v[0]; break;
        case 13: dms[0] = maxf(v[0], v[1]); break;
        case 14: dms[0] = v[1]; dms[1] = v[0]; dms[2] = v[0]; break;
        case 15: case 16: case 17: case 18: case 19: case 20: case 21: {
            const float span = erSpan(t) * v[0] * 1000.f;
            dms[0] = span + ((t >= 16 && t <= 18) ? v[2] : 0.f); extra[0] = 3;
            if (t == 15 || t >= 19) { dms[1] = span; extra[1] = 3; }
            break;
        }
        case 22: dms[1] = v[1]; fs[0] = 1.25f; fpd[0] = 0.1f; break;
        case 23: dms[0] = maxf(v[1], v[2]); fs[0] = 1.25f; fpd[0] = 0.1f; break;
        case 24: dms[0] = v[1]; fs[0] = 1.25f; fpd[0] = 0.1f; break;
        case 26: case 29: dms[0] = v[1]; break;
        case 27: case 30: dms[0] = v[1]; dms[1] = 1.5f * v[1]; break;
        case 31: fs[0] = 1.25f; fpd[0] = 0.1f; break;
        case 32: case 33: dms[0] = v[0]; dms[1] = 0.75f * v[0]; break;
        case 35: dms[0] = v[0]; dms[1] = v[1]; break;
        case 38: fs[0] = 1.25f; fs[1] = 1.3f; fpd[0] = fpd[1] = 0.1f; break;
        case 39: dms[0] = v[0]; fs[1] = 1.25f; fpd[1] = 0.1f; break;
        case 40: fs[0] = 1.25f; fpd[0] = 0.1f; dms[0] = v[1]; break;
        default: break;
    }
    int total = 0;
    int16_t* mem = u->mem; int left = u->memLen;
    for (int i = 0; i < 4; ++i) {
        const int need = dms[i] > 0 ? (int)(dms[i] * 0.001f * rate) + 2 + extra[i] : 0;
        total += need ? need + 3 : 0;
        if (apply) dlTake(&u->dl[i], &mem, &left, need);
    }
    for (int k = 0; k < 2; ++k) {
        if (fs[k] <= 0) { if (apply) { u->rv[k].size = 0; for (int i = 0; i < 8; ++i) u->rv[k].lines[i].len = 0; for (int i = 0; i < 4; ++i) u->rv[k].ap[i].len = 0; u->rv[k].pre.len = 0; } continue; }
        total += fdnNeed(fs[k], fpd[k], rate);
        if (apply) fdnLayout(&u->rv[k], &mem, &left, fs[k], fpd[k], rate);
    }
    return total;
}

static void unitClear(evkp_fxunit* u)
{
    for (int i = 0; i < 4; ++i) dlClear(&u->dl[i]);
    for (int i = 0; i < 6; ++i) bqClear(&u->f[i]);
    if (u->reverb) for (int k = 0; k < 2; ++k) if (u->rv[k].size > 0) fdnClear(&u->rv[k]);
    u->fbL = u->fbR = 0; u->phase = 0;
    u->lfoS = 0.f; u->lfoC = 1.f;               /* (0.9.20) the LFO at its phase 0 too, not where it was */
    u->smLvl = -2.f;                            /* (0.9.20) the balance and level taken as they are, not glided to from
                                                   the last sound's (a reset is a new start: the same sound each time) */
    for (int i = 0; i < 64; ++i) u->hinL[i] = u->hinR[i] = 0;
    for (int i = 0; i < 32; ++i) u->houtL[i] = u->houtR[i] = 0;
    u->hip = u->hop = 0; u->quiet = 0;
    u->hphase = 0; u->hnext = u->hnextR = 0;
}

/* the distortion curve's constants for an amount (Evenkeel's distort) */
static void distortion(evkp_fxunit* u, int k, float amount)
{
    const float p = clampf(amount, 0.f, 100.f);
    const float K = 57.f * expf_(-0.0725f * (90.f - p));
    const float G = 1.36f * powf_(8.2f / 1.36f, (p - 40.f) / 50.f);
    u->dK[k] = K; u->dM[k] = G / (1.1f * K);
}
static float distort(const evkp_fxunit* u, int k, float x) { return u->dM[k] * (tanhf_(u->dK[k] * x) + 0.1f * u->dK[k] * x); }

/* A fixed delay of ms milliseconds in samples at the unit's rate. At the full rate, as Evenkeel has it (fractions
 * read between two samples, which also dulls a little each time round a feedback loop). At half the rate a delay
 * that was a whole number of samples could become a fraction and dull the loop far more, or the other way round, so
 * there the fraction is chosen to dull the loop as the full rate's does (the same loss at low and middle
 * frequencies), and the delay moves by at most half a sample (23 us) to make room for it. */
static float staticDelay(const evkp_fxunit* u, float ms)
{
    const float t = ms * 0.001f * u->sr;
    if (!u->half) return t;
    const float ff = t - floorf_(t), q = ff * (1.f - ff) * 0.25f;
    const float fh = 0.5f * (1.f - sqrtf_(1.f - 4.f * q));
    const float x = 0.5f * t;
    return floorf_(x - fh + 0.5f) + fh;
}

/* (0.9.19) small, not fast: it runs when a voice or an effect setting changes, never per sample, and for speed the
   compiler made it 17.5 KB, the firmware's biggest function (12 KB of the program space back) */
__attribute__((minsize)) static void configure(evkp_fxunit* u, const evkp_fxparams* np, int force)
{
    const int typeChanged = force || np->type != u->p.type;
    u->p = *np;
    if (!u->reverb) {
        if (typeChanged) unitClear(u);
        u->rate = u->sr;
        const int t = clampi(u->p.type, 0, 4);
        for (int i = 0; i < 4; ++i) u->v[i] = value(kModKinds[t][i], u->p.p[i]);
        const float hz = u->v[0], depth = u->v[1] / 100.f, sr = u->sr;
        u->c[0] = hz / sr;                                  /* phase step */
        u->c[1] = depth;
        if (t == 1) {
            u->c[2] = 0.0007f * sr;
            u->c[3] = 0.0038f * powf_(hz / 2.2f, -0.85f) * sr * powf_(depth, 1.1f);
            u->c[4] = u->v[2] / 100.f;                      /* AMD */
        } else if (t == 2) {
            u->c[2] = u->v[2] * 0.001f * sr;
            const float kFl = minf(0.95f, 0.41f * powf_(hz / 2.2f, -0.6f)) * powf_(depth, 1.6f) / maxf(depth, 1e-3f);
            u->c[3] = depth * kFl;
            u->c[4] = u->v[3] / 100.f;
        } else if (t == 3) {
            u->c[2] = 0.012f * sr;
            u->c[3] = minf(0.010f, 0.0035f * powf_(hz / 2.2f, -0.7f)) * sr * powf_(depth, 1.5f);
        } else if (t == 4) {
            u->c[2] = u->v[2] / 8.f * 0.25f;               /* the right side's offset, in cycles */
            u->c[3] = 1.f - expf_(-2.f * PI_F * 6.f / sr);
            u->c[7] = sin2pi(u->c[2] + 0.25f); u->c[8] = sin2pi(u->c[2]);  /* cos, sin of the offset */
        }
        u->nap = EVKP_FX_MODLINE;
        u->c[5] = sin2pi(u->c[0]); u->c[6] = sin2pi(u->c[0] + 0.25f);
        u->lfoS = sin2pi(u->phase); u->lfoC = sin2pi(u->phase + 0.25f);
        return;
    }
    const int t = clampi(u->p.type, 0, 40);
    /* the memory: the same layout keeps what's ringing; a new one starts from silence */
    {
        int half, useMax;
        if (hasFdn(t)) { half = 1; useMax = revLayout(u, u->sr * 0.5f, 1, 0) <= u->memLen; }
        else if (revLayout(u, u->sr, 1, 0) <= u->memLen) { half = 0; useMax = 1; }
        else if (revLayout(u, u->sr, 0, 0) <= u->memLen) { half = 0; useMax = 0; }
        else { half = 1; useMax = revLayout(u, u->sr * 0.5f, 1, 0) <= u->memLen; }
        int same = !typeChanged && u->laidType == t && u->laidHalf == half && u->laidMax == useMax;
        if (same && !useMax) for (int i = 0; i < 4; ++i) same &= u->laidP[i] == u->p.p[i];
        u->half = (int8_t)half;
        u->rate = half ? u->sr * 0.5f : u->sr;
        if (!same) {
            revLayout(u, u->rate, useMax, 1);
            u->laidType = t; u->laidHalf = half; u->laidMax = useMax;
            for (int i = 0; i < 4; ++i) u->laidP[i] = u->p.p[i];
            unitClear(u);
        }
        /* its longest way through: the longest delay line, and each reverb network's pre-delay, diffusers and longest
           line (at the unit's rate; doubled at half the rate) */
        int nap = 0;
        for (int i = 0; i < 4; ++i) if (u->dl[i].len > nap) nap = u->dl[i].len;
        for (int k = 0; k < 2; ++k) {
            const evkp_fdn* r = &u->rv[k];
            if (r->size <= 0) continue;
            int w = r->pre.len, top = 0;
            for (int i = 0; i < 4; ++i) w += r->ap[i].len;
            for (int i = 0; i < 8; ++i) if (r->lines[i].len > top) top = r->lines[i].len;
            nap += w + top;
        }
        u->nap = nap << u->half;
    }
    const float rate = u->rate;
    for (int i = 0; i < 4; ++i) u->v[i] = value(kRevKinds[t][i], u->p.p[i]);
    const float* v = u->v;
    /* the fixed delays, in samples at the unit's rate: c[0-2] the parameters', c[4] 1.5 x the second's, c[5] 0.75 x
       the first's (only those that are delays are used) */
    for (int i = 0; i < 3; ++i) u->c[i] = staticDelay(u, v[i]);
    u->c[4] = staticDelay(u, 1.5f * v[1]); u->c[5] = staticDelay(u, 0.75f * v[0]);
    for (int i = 0; i < 6; ++i) bqThru(&u->f[i]);
    u->ntaps = 0;
    if (t >= 1 && t <= 8) {
        const revchar* c = &kRevChar[t];
        fdnSet(&u->rv[0], rate, u->sr, v[0], c->damp, c->diff, v[2], v[1], c->levelDb);
    } else if (t == 22 || t == 23 || t == 24 || t == 31) {
        fdnSet(&u->rv[0], rate, u->sr, v[0], 11200, 0.7f, 0.1f, 0, combLevel(t, v[0]));
    } else if (t == 38) {
        const float hf = 11200.f * powf_(36000.f / 11200.f, (v[2] - 0.6f) / 0.4f);
        fdnSet(&u->rv[0], rate, u->sr, v[0], hf, 0.7f, 0.1f, 0, combLevel(t, v[0]));
        fdnSet(&u->rv[1], rate, u->sr, v[1], hf, 0.7f, 0.1f, 0, combLevel(t, v[1]));
    } else if (t == 39) {
        fdnSet(&u->rv[1], rate, u->sr, v[2], 11200, 0.7f, 0.1f, 0, combLevel(t, v[2]));
    } else if (t == 40) {
        fdnSet(&u->rv[0], rate, u->sr, v[0], 11200, 0.7f, 0.1f, 0, combLevel(t, v[0]));
    }
    evkp_biquad* f = u->f;
#define LPF_OR_THRU(b, hz) do { if ((hz) > 0) bqLowpass(&(b), (hz), rate); else bqThru(&(b)); } while (0)
#define HPF_OR_THRU(b, hz) do { if ((hz) > 0) bqHighpass(&(b), (hz), rate); else bqThru(&(b)); } while (0)
#define BRILLIANCE(b, br) bqShelf(&(b), 3000.f, rate, ((br) - 6.f) * 0.6f, 1)
    switch (t) {
        case 12: HPF_OR_THRU(f[0], v[1]); LPF_OR_THRU(f[1], v[2]); f[2] = f[0]; f[3] = f[1]; break;
        case 13: LPF_OR_THRU(f[0], v[2]); f[1] = f[0]; break;
        case 16: case 17: case 18: case 19: case 20: case 21: LPF_OR_THRU(f[0], v[1]); f[1] = f[0]; break;
        case 25: bqShelf(&f[0], 800.f, rate, v[0], 0); bqPeak(&f[1], 1260.f, rate, v[1]); bqShelf(&f[2], 3000.f, rate, v[2], 1);
                 f[3] = f[0]; f[4] = f[1]; f[5] = f[2]; break;
        case 26: case 27: BRILLIANCE(f[0], v[0]); f[1] = f[0]; break;
        case 29: case 30: bqShelf(&f[0], 3000.f, rate, (v[0] - 6.f) * 0.1f, 1); f[1] = f[0]; break;
        case 28: HPF_OR_THRU(f[0], v[0]); bqPeak(&f[1], 1260.f, rate, v[1]); LPF_OR_THRU(f[2], v[2]); f[3] = f[0]; f[4] = f[1]; f[5] = f[2]; break;
        case 31: case 32: case 33: bqLowpass(&f[0], 5000.f, rate); f[1] = f[0]; break;
        case 34: HPF_OR_THRU(f[0], v[1]); LPF_OR_THRU(f[1], v[2]); f[2] = f[0]; f[3] = f[1]; break;
        case 36: BRILLIANCE(f[0], v[0]); BRILLIANCE(f[1], v[1]); bqPeak(&f[2], 1260.f, rate, v[2]); f[3] = f[2]; break;
        case 37: LPF_OR_THRU(f[0], v[2]); f[1] = f[0]; break;
        default: break;
    }
#undef LPF_OR_THRU
#undef HPF_OR_THRU
#undef BRILLIANCE
    /* (a type change clears the filters' state above; Evenkeel's configure clears it the same way) */
    switch (t) {
        case 31: distortion(u, 0, v[1]); break;
        case 32: case 33: distortion(u, 0, v[2]); break;
        case 34: distortion(u, 0, v[0]); break;
        case 37: distortion(u, 0, v[0]); distortion(u, 1, v[1]); break;
        default: break;
    }
    if (t >= 15 && t <= 21) {
        const int n = (t == 17 || t == 18 || t == 20 || t == 21) ? 24 : 14;
        const float span = erSpan(t) * v[0];
        uint32_t seed = 12345u + (uint32_t)t;
        float norm = 0;
        for (int k = 0; k < n; ++k) {
            seed = seed * 1664525u + 1013904223u;
            const float jitter = (float)(seed >> 8) / 16777216.f;
            const float pos = ((float)k + 0.3f + 0.6f * jitter) / (float)n;
            u->taps[k] = pos * span * rate + 1.f;
            float gn;
            if (t == 18 || t == 21) gn = 0.25f + 0.75f * pos;
            else if (t == 17 || t == 20) gn = 0.9f;
            else gn = powf_(1.f - 0.85f * pos, 1.5f);
            u->tapGain[k] = gn * (k % 2 ? -1.f : 1.f) * 3.f / sqrtf_((float)n) * ex2(erLevel(t) / 20.f * 3.321928095f);
            u->tapPan[k] = t == 15 ? (((v[2] > 0) == (k % 2 == 0)) ? 1.f : 0.f) : (((seed >> 20) & 1) ? 1.f : 0.f);
            norm += fabsf_(u->tapGain[k]);
        }
        u->ntaps = n;
        u->tapNorm = maxf(1.f, norm);
    }
}

static void processMod(evkp_fxunit* u, float* l, float* r)
{
    const int t = clampi(u->p.type, 0, 4);
    if (t == 0) return;
    /* the LFO turned a step: (sin, cos) by the step's (c[5], c[6]); the phase kept beside it, to set it again each
       block (unitProcess), so its rounding never builds up */
    u->phase += u->c[0]; if (u->phase >= 1.f) u->phase -= 1.f;
    { const float s0 = u->lfoS, c0 = u->lfoC; u->lfoS = s0 * u->c[6] + c0 * u->c[5]; u->lfoC = c0 * u->c[6] - s0 * u->c[5]; }
    const float sn = u->lfoS, cs = u->lfoC, depth = u->c[1];
    float wl = *l, wr = *r;
    switch (t) {
        case 1: {
            dlPush(&u->dl[0], *l); dlPush(&u->dl[1], *r);
            const float sl = sn, sr2 = cs, base = u->c[2], sw = u->c[3];
            wl = *l + dlTap(&u->dl[0], base + sw * (0.5f + 0.5f * sl));
            wr = *r + dlTap(&u->dl[1], base + sw * (0.5f + 0.5f * sr2));
            const float amd = u->c[4];
            wl *= 1.f - amd * 0.1f * (1.f + sl); wr *= 1.f - amd * 0.1f * (1.f - sl);
            break;
        }
        case 2: {
            const float d = u->c[2], dk = u->c[3], fb = u->c[4];
            const float sl = sn, sr2 = cs;
            dlPush(&u->dl[0], *l + u->fbL * fb); dlPush(&u->dl[1], *r + u->fbR * fb);
            const float al = dlTap(&u->dl[0], 1.f + d * (1.f + dk * sl)), ar = dlTap(&u->dl[1], 1.f + d * (1.f + dk * sr2));
            u->fbL = al; u->fbR = ar;
            wl = 0.5f * (*l + al); wr = 0.5f * (*r + ar);
            break;
        }
        case 3: {
            dlPush(&u->dl[0], *l); dlPush(&u->dl[1], *r);
            const float base = u->c[2], sw = u->c[3];
            /* sin(p + a) = sin p cos a + cos p sin a: a = 1/3, 2/3 and 1/6 of a turn */
#define TP(side, ca, sa) dlTap(&u->dl[side], base + sw * (0.5f + 0.5f * (sn * (ca) + cs * (sa))))
            if (u->lite) {          /* Light: one tap a side (the first of each pair), as loud as the two (on noise) */
                wl = 0.7f * *l + 1.7f * TP(0, 1.f, 0.f);
                wr = 0.7f * *r + 1.7f * TP(1, -0.5f, -0.866025404f);
            } else {
                wl = 0.7f * *l + 1.2f * (TP(0, 1.f, 0.f) + TP(0, -0.5f, 0.866025404f));
                wr = 0.7f * *r + 1.2f * (TP(1, -0.5f, -0.866025404f) + TP(1, 0.5f, 0.866025404f));
            }
#undef TP
            break;
        }
        case 4: {
            const float a = u->c[3];
            u->fbL += a * (0.5f * (1.f + sn) - u->fbL);
            u->fbR += a * (0.5f * (1.f + sn * u->c[7] + cs * u->c[8]) - u->fbR);
            const float gl = 1.f - 0.6f * depth * u->fbL, gr = 1.f - 0.6f * depth * u->fbR;
            wl = *l * gl * gl; wr = *r * gr * gr;
            break;
        }
        default: break;
    }
    *l = wl; *r = wr;
}

static void (*volatile fdn_full)(evkp_fdn*, float, float*, float*) = fdnProcess;
/* (timed on their own too: the reverb units' network, inside EVKP_P_FXREV) */
#define FDN(r, x, a, b) do { EVKP_P0(tf_); if (u->lite) fdnLight((r), (x), (a), (b)); else fdn_full((r), (x), (a), (b)); EVKP_P1(EVKP_P_FDN, tf_); } while (0)
static void processRev(evkp_fxunit* u, float* lp, float* rp)
{
    const int t = clampi(u->p.type, 0, 40);
    if (t == 0) return;
    const float* v = u->v;
    const float l = *lp, r = *rp, m = 0.5f * (l + r);
    evkp_dline* dl = u->dl;
    evkp_biquad* f = u->f;
    float wl = 0, wr = 0;
    if (t >= 1 && t <= 8) FDN(&u->rv[0], m, &wl, &wr);
    else switch (t) {
        case 9: {
            dlPush(&dl[0], m);
            const float first = dlTap(&dl[0], u->c[0]), rep = dlTap(&dl[1], u->c[1]);
            dlPush(&dl[1], (first + rep) * (v[2] / 100.f));
            wl = wr = first + rep;
            break;
        }
        case 10: {
            const float fb = v[2] / 100.f, a = dlTap(&dl[0], u->c[0]), b = dlTap(&dl[1], u->c[1]);
            dlPush(&dl[0], m + a * fb); dlPush(&dl[1], m + b * fb);
            wl = a; wr = b;
            break;
        }
        case 11: {
            const float fb = v[2] / 100.f, a = dlTap(&dl[0], u->c[0]), b = dlTap(&dl[1], u->c[1]);
            dlPush(&dl[0], m + b * fb); dlPush(&dl[1], a * fb);
            wl = 1.33f * a; wr = 1.33f * b;
            break;
        }
        case 12: {
            dlPush(&dl[0], m);
            const float d = dlTap(&dl[0], u->c[0]);
            wl = bq(&f[1], bq(&f[0], m)); wr = bq(&f[3], bq(&f[2], d));
            break;
        }
        case 13: {
            dlPush(&dl[0], m);
            wl = bq(&f[0], dlTap(&dl[0], u->c[0])); wr = bq(&f[1], dlTap(&dl[0], u->c[1]));
            break;
        }
        case 14: {
            dlPush(&dl[0], m);
            const float in = dlTap(&dl[0], u->c[1]), fb = v[2] / 100.f;
            const float a = dlTap(&dl[1], u->c[0]), b = dlTap(&dl[2], u->c[0]);
            dlPush(&dl[1], in + b * fb); dlPush(&dl[2], a);
            wl = a; wr = b;
            break;
        }
        case 15: case 16: case 17: case 18: case 19: case 20: case 21: {
            const int fbType = t == 15 || t >= 19;
            const float fb = fbType ? ((t == 15 ? v[1] : v[2]) / 100.f) * 0.8f : 0.f;
            const float pre = (t >= 16 && t <= 18) ? u->c[2] : 1.f;
            const float in = bq(&f[0], m) + (u->fbL + u->fbR) * 0.5f * fb;
            (void)pre;                              /* (in tapI / tapF, worked out once a block: unitProcess) */
            dlPush(&dl[0], in);
            float sum = 0;
            const int16_t* buf = dl[0].buf; const int len = dl[0].len, w = dl[0].w;
            /* (Light: every other reflection, the even ones: their gains up by 3 dB in unitProcess) */
            if (len) for (int k = 0; k < u->ntaps; k += 1 + u->lite) {
                int a = w - u->tapI[k]; if (a < 0) a += len;
                const int b = a ? a - 1 : len - 1;
                const float x0 = (float)buf[a], x = (x0 + ((float)buf[b] - x0) * u->tapF[k]) * (1.f / QSCALE);
                wl += x * u->tapGL[k]; wr += x * u->tapGR[k];
                sum += x * (u->tapGL[k] + u->tapGR[k]);
            }
            if (fbType && u->ntaps) {
                u->fbL = u->fbR = dlTap(&dl[1], u->taps[u->ntaps - 1] + 1.f);
                dlPush(&dl[1], sum / u->tapNorm);
            }
            break;
        }
        case 22: case 23: {
            float a, b;
            if (t == 22) { a = b = dlTap(&dl[1], u->c[1]); dlPush(&dl[1], m + a * (v[2] / 100.f)); }
            else { dlPush(&dl[0], m); a = dlTap(&dl[0], u->c[1]); b = dlTap(&dl[0], u->c[2]); }
            float rl, rr; FDN(&u->rv[0], m + 0.5f * (a + b), &rl, &rr);
            wl = rl + 0.3f * a; wr = rr - 0.3f * b;
            break;
        }
        case 24: {
            const float a = dlTap(&dl[0], u->c[1]);
            float rl, rr; FDN(&u->rv[0], m + a * (v[2] / 100.f) * 0.25f, &rl, &rr);
            dlPush(&dl[0], tanhf_(0.25f * (rl + rr)));
            wl = rl; wr = rr;
            break;
        }
        case 25: case 28: wl = wr = 0.79f * bq(&f[2], bq(&f[1], bq(&f[0], m))); break;
        case 26: case 27: case 29: case 30: {
            const float fb = v[2] / 100.f, d = u->c[1];
            const float a = dlTap(&dl[0], d), b = dlTap(&dl[1], (t == 27 || t == 30) ? u->c[4] : d);
            dlPush(&dl[0], m + a * fb);
            if (t == 27 || t == 30) { dlPush(&dl[1], m + b * fb); wl = bq(&f[0], 0.67f * m + 0.47f * a); wr = bq(&f[1], 0.67f * m + 0.47f * b); }
            else wl = wr = bq(&f[0], 0.67f * m + 0.47f * a);
            if (t >= 29) { wl *= 0.88f; wr *= 0.88f; }
            break;
        }
        case 31: {
            const float dist = distort(u, 0, m);
            float rl, rr; FDN(&u->rv[0], dist, &rl, &rr);
            const float bal = v[2] / 100.f;
            wl = bq(&f[0], dist) * (1.f - bal) + rl * bal * bal; wr = bq(&f[1], dist) * (1.f - bal) + rr * bal * bal;
            break;
        }
        case 32: case 33: {
            const float dist = bq(&f[0], distort(u, 0, m)), fb = v[1] / 100.f;
            const float a = dlTap(&dl[0], u->c[0]), b = dlTap(&dl[1], u->c[5]);
            dlPush(&dl[0], dist + a * fb); dlPush(&dl[1], dist + b * fb);
            wl = dist + 0.5f * a; wr = dist + 0.5f * (t == 33 ? b : a);
            break;
        }
        case 34: wl = wr = bq(&f[1], distort(u, 0, bq(&f[0], m))); break;
        case 35: {
            const float fb = v[2] / 100.f, a = dlTap(&dl[0], u->c[0]), b = dlTap(&dl[1], u->c[1]);
            dlPush(&dl[0], l + a * fb); dlPush(&dl[1], r + b * fb);
            wl = a; wr = b;
            break;
        }
        case 36: wl = 1.2f * bq(&f[2], bq(&f[0], l)); wr = 1.2f * bq(&f[3], bq(&f[1], r)); break;
        case 37: wl = bq(&f[0], distort(u, 0, l)); wr = bq(&f[1], distort(u, 1, r)); break;
        case 38: { float a, b, c, d; FDN(&u->rv[0], l, &a, &b); FDN(&u->rv[1], r, &c, &d); wl = a + 0.3f * b; wr = d + 0.3f * c; break; }
        case 39: {
            const float a = dlTap(&dl[0], u->c[0]);
            dlPush(&dl[0], l + a * (v[1] / 100.f));
            float c, d; FDN(&u->rv[1], r, &c, &d);
            wl = a; wr = d + 0.3f * c;
            break;
        }
        case 40: {
            float a, b; FDN(&u->rv[0], l, &a, &b);
            const float x = dlTap(&dl[0], u->c[1]);
            dlPush(&dl[0], r + x * (v[2] / 100.f));
            wl = a + 0.3f * b; wr = x;
            break;
        }
        default: break;
    }
    *lp = wl; *rp = wr;
}
#undef FDN

/* the half-band filter's taps beside its centre (0.5), at odd offsets 1, 3 ... 15 (equiripple; flat within 0.04 dB
   to 9 kHz at 44.1 kHz, 50 dB down from 12.8 kHz) */
static const float kHalfband[8] = {0.318852604f, -0.100993708f, 0.054623697f, -0.033221483f, 0.020648308f, -0.012507322f, 0.007116713f, -0.004518810f};
/* Light's: 15 taps (equiripple; flat within 0.04 dB to 7.5 kHz, 47 dB down from 14.6 kHz), centred where the 31 are,
   so the unit is as late */
static const float kHalfbandLight[4] = {0.312887f, -0.084434f, 0.032044f, -0.010498f};
/* the reverb-unit types that hear only the middle of their input ((left + right) / 2): their half-band filter in
   need only filter that */
static int monoIn(int t) { return t < 35; }

/* Filter states left to die away go denormal (tiny floats that many chips handle many times slower: on this desktop
   the effects took six times as long over a tail): flushed to zero once a block, far below anything heard. */
static void flush(float* x) { if (*x < 1e-20f && *x > -1e-20f) *x = 0.f; }
static void flushUnit(evkp_fxunit* u)
{
    for (int i = 0; i < 6; ++i) { flush(&u->f[i].z1); flush(&u->f[i].z2); }
    for (int k = 0; k < 2; ++k) {
        evkp_fdn* r = &u->rv[k];
        for (int i = 0; i < 8; ++i) flush(&r->lp[i]);
        flush(&r->olL); flush(&r->olR); flush(&r->hpX); flush(&r->hpY);
    }
    flush(&u->fbL); flush(&u->fbR); flush(&u->hnext); flush(&u->hnextR);
    for (int i = 0; i < 32; ++i) { flush(&u->houtL[i]); flush(&u->houtR[i]); }
}

static void unitWork(evkp_fxunit* restrict u, float* restrict L, float* restrict R, int n);
static void unitProcess(evkp_fxunit* u, float* L, float* R, int n)
{
    EVKP_P0(t0);
    unitWork(u, L, R, n);
    EVKP_P1(u->reverb ? EVKP_P_FXREV : EVKP_P_FXMOD, t0);
}
/* Half the rate (the reverbs' networks, and delays too long for the memory at the full rate): a 31-tap half-band
 * filter (15 at Light), every other sample through the effect, and back up with the same filter; EVKP_FX_LAT samples
 * late, and the dry sound with it. In three passes over the block, each a tight loop with its state in registers: the
 * input filtered down, the effect on the half-rate samples, the output filtered up and mixed. The same arithmetic in
 * the same order as sample by sample (0.8.7 and before). n <= 64. */
static void halfRun(evkp_fxunit* restrict u, float* restrict L, float* restrict R, int n, float bal, float lvl, int gliding)
{
    const int hbN = u->lite ? 4 : 8, mono = u->reverb && monoIn(u->p.type);
    const float* const hb = u->lite ? kHalfbandLight : kHalfband;
    float dlb[64], drb[64], zl[32], zr[32];
    int nz = 0;
    /* 1: in. (rings written twice, so the 31 samples back from p are in a row: no shifting) */
    {
        int p = u->hip, ph = u->hphase;
        float* const inL = u->hinL; float* const inR = u->hinR;
        for (int i = 0; i < n; ++i) {
            p = (p - 1) & 31;
            inL[p] = inL[p + 32] = L[i]; inR[p] = inR[p + 32] = R[i];
            const float* hl = inL + p; const float* hr = inR + p;
            dlb[i] = hl[EVKP_FX_LAT]; drb[i] = hr[EVKP_FX_LAT];
            if (ph) {
                if (mono) {         /* (the type takes the middle: filter only that) */
                    float zm = 0.5f * (hl[15] + hr[15]);
                    for (int k = 0; k < hbN; ++k) zm += hb[k] * ((hl[14 - 2 * k] + hl[16 + 2 * k]) + (hr[14 - 2 * k] + hr[16 + 2 * k]));
                    zl[nz] = zr[nz] = 0.5f * zm;
                } else {
                    float a = 0.5f * hl[15], b = 0.5f * hr[15];
                    for (int k = 0; k < hbN; ++k) {
                        a += hb[k] * (hl[14 - 2 * k] + hl[16 + 2 * k]);
                        b += hb[k] * (hr[14 - 2 * k] + hr[16 + 2 * k]);
                    }
                    zl[nz] = a; zr[nz] = b;
                }
                ++nz;
            }
            ph ^= 1;
        }
        u->hip = (uint8_t)p;
    }
    /* 2: the effect */
    for (int j = 0; j < nz; ++j) processRev(u, &zl[j], &zr[j]);
    /* 3: out, and the mix */
    {
        int q = u->hop, ph = u->hphase, j = 0;
        float* const oL = u->houtL; float* const oR = u->houtR;
        float hn = u->hnext, hnR = u->hnextR, smBal = u->smBal, smLvl = u->smLvl;
        for (int i = 0; i < n; ++i) {
            if (gliding) {
                smBal += (bal - smBal) * 0.002f;
                smLvl += (lvl - smLvl) * 0.002f;
            }
            float l, r;
            if (ph) {
                q = (q - 1) & 15;
                oL[q] = oL[q + 16] = zl[j]; oR[q] = oR[q + 16] = zr[j]; ++j;
                const float* ol = oL + q; const float* orr = oR + q;
                l = r = 0;
                for (int k = 0; k < hbN; ++k) {
                    l += hb[k] * (ol[7 - k] + ol[8 + k]);
                    r += hb[k] * (orr[7 - k] + orr[8 + k]);
                }
                l *= 2.f; r *= 2.f;
                hn = ol[7]; hnR = orr[7];
            } else { l = hn; r = hnR; }
            ph ^= 1;
            L[i] = (dlb[i] * (1.f - smBal) + l * smBal) * smLvl;
            R[i] = (drb[i] * (1.f - smBal) + r * smBal) * smLvl;
        }
        u->hop = (uint8_t)q; u->hphase = ph; u->hnext = hn; u->hnextR = hnR; u->smBal = smBal; u->smLvl = smLvl;
    }
}
static void unitWork(evkp_fxunit* restrict u, float* restrict L, float* restrict R, int n)
{
    if (u->p.type == 0) return;                    /* Through: the sound passes unchanged */
    if (u->reverb && u->ntaps && u->p.type >= 15 && u->p.type <= 21) {
        /* the early reflections' taps: their places as dlTap would clamp and split them, and their gains to each side */
        const int t = u->p.type;
        const float pre = (t >= 16 && t <= 18) ? u->c[2] : 1.f, top = (float)(u->dl[0].len - 2);
        for (int k = 0; k < u->ntaps; ++k) {
            const float at = clampf(pre + u->taps[k], 1.f, top > 1.f ? top : 1.f);
            const int i = (int)at;
            u->tapI[k] = i; u->tapF[k] = at - (float)i;
            const float gk = u->lite ? 1.41421356f * u->tapGain[k] : u->tapGain[k];
            u->tapGL[k] = gk * (1.f - u->tapPan[k]); u->tapGR[k] = gk * u->tapPan[k];
        }
    }
    /* asleep: nothing has come in or gone out for a while, and nothing comes in now; the output is the (silent) input */
    float pin = 0;
    for (int i = 0; i < n; ++i) { const float a = fabsf_(L[i]) + fabsf_(R[i]); if (a > pin) pin = a; }
    /* (no sooner than its longest way from in to out: a short sound's echo can come out of that much silence after
       it; four blocks, as 0.8.2 had it, put a reverb to sleep in its pre-delay after a short note, never heard) */
    if (pin < 1e-7f && u->quiet > (uint32_t)u->nap + 256u) { for (int i = 0; i < n; ++i) L[i] = R[i] = 0; return; }
    const float bal = (float)clampi(u->p.balance, 0, 100) / 100.f;
    const float lvl = powf_((float)clampi(u->p.level, 0, 100) / 100.f, 1.18f);
    /* the balance and level glide to a change; once there (a millionth off) they stay put, not worked out each sample */
    if (u->smLvl < -1.f) { u->smBal = bal; u->smLvl = lvl; }   /* (after a reset) */
    const int gliding = fabsf_(bal - u->smBal) > 1e-6f || fabsf_(lvl - u->smLvl) > 1e-6f;
    if (!gliding) { u->smBal = bal; u->smLvl = lvl; }
    if (!u->reverb) { u->lfoS = sin2pi(u->phase); u->lfoC = sin2pi(u->phase + 0.25f); }
    if (u->half) halfRun(u, L, R, n, bal, lvl, gliding);
    else for (int i = 0; i < n; ++i) {
        if (gliding) {
            u->smBal += (bal - u->smBal) * 0.002f;
            u->smLvl += (lvl - u->smLvl) * 0.002f;
        }
        float l = L[i], r = R[i];
        const float dl = l, dr = r;
        if (u->reverb) processRev(u, &l, &r); else processMod(u, &l, &r);
        L[i] = (dl * (1.f - u->smBal) + l * u->smBal) * u->smLvl;
        R[i] = (dr * (1.f - u->smBal) + r * u->smBal) * u->smLvl;
    }
    float pout = 0;
    for (int i = 0; i < n; ++i) { const float a = fabsf_(L[i]) + fabsf_(R[i]); if (a > pout) pout = a; }
    if (pin < 1e-7f && pout < 1e-6f) { if (u->quiet < 0x40000000u) u->quiet += (uint32_t)n; } else u->quiet = 0;
    flushUnit(u);
}

/* ------------------------------------------------------------------ the rack */
void evkp_fx_init(evkp_fx* fx, float sr)
{
    for (unsigned i = 0; i < sizeof *fx; ++i) ((unsigned char*)fx)[i] = 0;
    fx->sr = sr;
    for (int u = 0; u < 2; ++u) {
        evkp_fxunit* m = &fx->mod[u]; evkp_fxunit* r = &fx->rev[u];
        m->reverb = 0; r->reverb = 1; m->sr = r->sr = sr; m->smLvl = r->smLvl = 1.f;
        m->mem = fx->modMem[u]; m->memLen = 2 * EVKP_FX_MODLINE;
        { int16_t* mem = m->mem; int left = m->memLen; dlTake(&m->dl[0], &mem, &left, EVKP_FX_MODLINE - 3); dlTake(&m->dl[1], &mem, &left, EVKP_FX_MODLINE - 3); }
        r->mem = fx->revMem[u]; r->memLen = EVKP_FX_POOL;
        r->laidType = -1;
    }
    evkp_fx_set(fx, 0);
}

void evkp_fx_set(evkp_fx* fx, const uint8_t* b)
{
    static const uint8_t off[29] = {0};
    if (!b) b = off;
    const int mode = b[0] < 3 ? b[0] : 3;
    const int force = !fx->configured || mode != fx->mode;
    fx->mode = (uint8_t)mode;
    for (int u = 0; u < 2; ++u) {
        evkp_fxparams mp, rp;
        const uint8_t* m = b + 1 + 7 * u;
        mp.type = (uint8_t)(m[0] < 4 ? m[0] : 4); mp.balance = m[1]; mp.level = m[2];
        for (int i = 0; i < 4; ++i) mp.p[i] = m[3 + i];
        const uint8_t* r = b + 15 + 6 * u;
        rp.type = (uint8_t)(r[0] < 40 ? r[0] : 40); rp.balance = r[1]; rp.level = r[2];
        for (int i = 0; i < 3; ++i) rp.p[i] = r[3 + i];
        rp.p[3] = 0;
        configure(&fx->mod[u], &mp, force);
        configure(&fx->rev[u], &rp, force);
    }
    fx->mix1 = (uint8_t)(b[27] & 1); fx->mix2 = (uint8_t)(b[28] & 1);
    fx->configured = 1;
}

void evkp_fx_quality(evkp_fx* fx, int q)
{
    q = clampi(q, 0, 2);
    if (q == fx->quality) return;
    fx->quality = (uint8_t)q;
    for (int u = 0; u < 2; ++u) fx->mod[u].lite = fx->rev[u].lite = (int8_t)(q == EVKP_FX_LIGHT);
    /* (0.9.14) only the units start empty (their layout differs at Light); the dry signal's alignment buffers keep
       what they hold (the latency is the same at both qualities), so the sound itself doesn't drop out for a moment */
    for (int u = 0; u < 2; ++u) { unitClear(&fx->mod[u]); unitClear(&fx->rev[u]); }
}

void evkp_fx_reset(evkp_fx* fx)
{
    for (int u = 0; u < 2; ++u) { unitClear(&fx->mod[u]); unitClear(&fx->rev[u]); }
    for (int k = 0; k < 4; ++k) { for (int i = 0; i < EVKP_FX_ALIGN; ++i) fx->dry[k].buf[i] = fx->out[k].buf[i] = 0; fx->dry[k].w = fx->out[k].w = 0; fx->lastLat[k] = 0; }
}

int evkp_fx_unit_half(const evkp_fx* fx, int k) { return fx->rev[k & 1].p.type ? fx->rev[k & 1].half : 0; }
int evkp_fx_latency(const evkp_fx* fx)
{
    const int a = fx->rev[0].p.type && fx->rev[0].half ? EVKP_FX_LAT : 0, b = fx->rev[1].p.type && fx->rev[1].half ? EVKP_FX_LAT : 0;
    return fx->mode == 1 ? (a > b ? a : b) : fx->mode >= 2 ? a + b : 0;
}

static int halfLat(const evkp_fxunit* u) { return u->p.type && u->half ? EVKP_FX_LAT : 0; }
/* x in, x d samples ago out (d < EVKP_FX_ALIGN) */
AINL static inline float aligned(evkp_fxalign* a, float x, int d)
{
    a->buf[a->w] = x;
    const float y = a->buf[(a->w - d) & (EVKP_FX_ALIGN - 1)];
    a->w = (a->w + 1) & (EVKP_FX_ALIGN - 1);
    return y;
}

static void rack(evkp_fx* fx, const float* const g[4], float* outL, float* outR, int n);
void evkp_fx_process(evkp_fx* fx, const float* const g[4], float* outL, float* outR, int n)
{
    EVKP_P0(t0);
    rack(fx, g, outL, outR, n);
    EVKP_P1(EVKP_P_FX, t0);         /* (all of it, the units too: the firmware takes them off) */
}
static void rack(evkp_fx* fx, const float* const g[4], float* outL, float* outR, int n)
{
    enum { B = 64 };
    /* (static: off the stack, which is small on the FM-1's second core; one rack renders at a time) */
    static float o1L[B], o1R[B], o2L[B], o2R[B], c[B], d[B];
    const int mode = fx->quality == EVKP_FX_OFF ? 0 : fx->mode;
    for (int off = 0; off < n; off += B) {
        const int m = n - off < B ? n - off : B;
        const float* g0 = g[0] + off; const float* g1 = g[1] + off; const float* g2 = g[2] + off; const float* g3 = g[3] + off;
        if (fx->sumGroups) for (int i = 0; i < m; ++i) { o1L[i] = g0[i] + g2[i]; o1R[i] = g1[i] + g3[i]; o2L[i] = o2R[i] = 0.f; }
        else for (int i = 0; i < m; ++i) { o1L[i] = g0[i]; o1R[i] = g1[i]; o2L[i] = g2[i]; o2R[i] = g3[i]; }
        switch (mode) {
            default: break;
            case 1:
                unitProcess(&fx->mod[0], o1L, o1R, m); unitProcess(&fx->rev[0], o1L, o1R, m);
                unitProcess(&fx->mod[1], o2L, o2R, m); unitProcess(&fx->rev[1], o2L, o2R, m);
                break;
            case 2:
                unitProcess(&fx->mod[0], o1L, o1R, m); unitProcess(&fx->rev[0], o1L, o1R, m); unitProcess(&fx->rev[1], o1L, o1R, m);
                unitProcess(&fx->mod[1], o2L, o2R, m);
                break;
            case 3:
                for (int i = 0; i < m; ++i) { c[i] = g0[i]; d[i] = g1[i]; }
                unitProcess(&fx->mod[0], o1L, o1R, m);
                unitProcess(&fx->mod[1], c, d, m);
                for (int i = 0; i < m; ++i) { o1L[i] *= 1.41f; o1R[i] = 1.41f * d[i]; }
                unitProcess(&fx->rev[0], o1L, o1R, m); unitProcess(&fx->rev[1], o1L, o1R, m);
                break;
        }
        /* each path's delay (the half-rate units in it), and the rack's: the longest */
        int lat1 = 0, lat2 = 0;
        if (mode == 1) { lat1 = halfLat(&fx->rev[0]); lat2 = halfLat(&fx->rev[1]); }
        else if (mode >= 2) lat1 = halfLat(&fx->rev[0]) + halfLat(&fx->rev[1]);
        const int lat = lat1 > lat2 ? lat1 : lat2;
        /* a ring that delays nothing now and didn't last block is skipped (nothing in it is wanted); one that starts
           delaying starts from silence */
        const int8_t want[4] = {(int8_t)(mode && fx->mix1 ? lat1 : 0), (int8_t)(mode && fx->mix2 && mode != 3 ? lat2 : 0),
                                (int8_t)(lat - lat1), (int8_t)(lat - lat2)};
        for (int k = 0; k < 4; ++k) if (want[k] != fx->lastLat[k]) {
            if (!fx->lastLat[k]) for (int i = 0; i < EVKP_FX_ALIGN; ++i) {
                if (k < 2) fx->dry[2 * k].buf[i] = fx->dry[2 * k + 1].buf[i] = 0; else fx->out[2 * k - 4].buf[i] = fx->out[2 * k - 3].buf[i] = 0;
            }
            fx->lastLat[k] = want[k];
        }
        if (mode && fx->mix1) {
            if (lat1) for (int i = 0; i < m; ++i) { o1L[i] += aligned(&fx->dry[0], g0[i], lat1); o1R[i] += aligned(&fx->dry[1], g1[i], lat1); }
            else for (int i = 0; i < m; ++i) { o1L[i] += g0[i]; o1R[i] += g1[i]; }
        }
        if (mode && fx->mix2 && mode != 3) {
            if (lat2) for (int i = 0; i < m; ++i) { o2L[i] += aligned(&fx->dry[2], g2[i], lat2); o2R[i] += aligned(&fx->dry[3], g3[i], lat2); }
            else for (int i = 0; i < m; ++i) { o2L[i] += g2[i]; o2R[i] += g3[i]; }
        }
        if (lat - lat1) for (int i = 0; i < m; ++i) { o1L[i] = aligned(&fx->out[0], o1L[i], lat - lat1); o1R[i] = aligned(&fx->out[1], o1R[i], lat - lat1); }
        if (lat - lat2) for (int i = 0; i < m; ++i) { o2L[i] = aligned(&fx->out[2], o2L[i], lat - lat2); o2R[i] = aligned(&fx->out[3], o2R[i], lat - lat2); }
        for (int i = 0; i < m; ++i) { outL[off + i] = o1L[i] + o2L[i]; outR[off + i] = o1R[i] + o2R[i]; }
    }
}

/* ns a sample for each type, measured by tools/pocket_cost (at 44.1 kHz, the type's own rate rule; filled in below) */
#include "evkp_fx_cost.inc"
float evkp_fx_ns(const evkp_fx* fx)
{
    if (!fx->mode || fx->quality == EVKP_FX_OFF) return 0.f;
    float ns = EVKP_FX_RACK_NS;
    for (int u = 0; u < 2; ++u) {
        const evkp_fxunit* m = &fx->mod[u]; const evkp_fxunit* r = &fx->rev[u];
        if (m->p.type) ns += kCostMod[clampi(m->p.type, 0, 4)];
        if (r->p.type) ns += r->half ? kCostRevHalf[clampi(r->p.type, 0, 40)] : kCostRev[clampi(r->p.type, 0, 40)];
    }
    if (fx->quality == EVKP_FX_LIGHT) ns *= 0.7f;       /* (fxb on the desktop: Light takes about 0.6-0.8 of Full) */
    return ns;
}
