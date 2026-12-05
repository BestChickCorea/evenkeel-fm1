/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the model engines (see evkp_models.h). Single precision, no library calls, no allocation: each model's
 * state lives in the element that plays it (the largest, the plucked string's delay line, is 512 bytes). */
#include "evkp_models.h"
/* (the model engines run from the flash: they are only heard when a sample element plays a model wave, and the fast
 * RAM goes to the FM and sample elements every voice uses; evkp.c calls them through pointers, out of a RAM call's reach) */
#undef EVKP_HOT
#define EVKP_HOT

#define PI_F 3.14159265f
static inline __attribute__((always_inline)) float m_ex2(float x)                       /* 2^x, to about 1e-7 relative (a pole's radius needs it: 0.99998...) */
{
    if (x < -60.f) return 0.f;
    if (x > 60.f) x = 60.f;
    int i = (int)(x < 0.f ? x - 0.5f : x + 0.5f);                  /* the nearest integer, so f is within -0.5..0.5 */
    const float f = x - (float)i;
    const float p = 1.f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * (0.00133336f + f * 0.00015404f)))));
    union { float f; uint32_t u; } v; v.u = (uint32_t)(i + 127) << 23;
    return p * v.f;
}
static inline __attribute__((always_inline)) float m_db(float db) { return m_ex2(db * 0.16609640f); }
static inline __attribute__((always_inline)) float m_sin(float x)                       /* sin(x), x within a few turns of 0 */
{
    const float t = x * 0.15915494f;
    float f = t - (float)(int)t; if (f < 0.f) f += 1.f;           /* turns, 0..1 */
    float y = f < 0.5f ? f : f - 1.f;                             /* -0.5..0.5 */
    y *= 2.f * PI_F;                                              /* -pi..pi */
    const float y2 = y * y;
    return y * (1.f + y2 * (-0.16666667f + y2 * (0.0083333f + y2 * (-0.00019841f + y2 * (2.7557e-6f - y2 * 2.505e-8f)))));
}
static inline __attribute__((always_inline)) float m_cos(float x) { return m_sin(x + 0.5f * PI_F); }
static float m_clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline __attribute__((always_inline)) float m_abs(float v) { return v < 0.f ? -v : v; }
static inline __attribute__((always_inline)) uint32_t m_lcg(uint32_t* r) { *r = *r * 1664525u + 1013904223u; return *r; }
static inline __attribute__((always_inline)) float m_rnd(uint32_t* r) { return (float)(int32_t)m_lcg(r) * (1.f / 2147483648.f); }
static inline __attribute__((always_inline)) float m_log2(float x)                      /* x > 0 */
{
    union { float f; uint32_t u; } v; v.f = x;
    const float e = (float)((int)((v.u >> 23) & 255) - 127);
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;                      /* 1..2 */
    const float m = v.f;
    return e - 1.7417939f + (2.8212026f + (-1.4699568f + (0.44717955f - 0.056570851f * m) * m) * m) * m;
}
static float u8(const uint8_t* s, int i) { return (float)s[i] * (1.f / 255.f); }

/* ---------------------------------------------------------------- 0 Pluck */
static inline __attribute__((always_inline)) void ksTune(evkp_model* m, float hz)
{
    evkp_ks* k = &m->u.ks;
    float period = m->sr / hz;
    int div = 1;
    while (period / (float)div > (float)(EVKP_KS_LEN - 8) && div < 8) div *= 2;
    k->div = (int8_t)div;
    const float L = period / (float)div;                          /* the loop's delay, in string samples */
    const float lossDelay = k->damp;                              /* the two-point loss filter delays by damp */
    float d = L - lossDelay;
    if (d < 2.f) d = 2.f;
    int N = (int)(d - 0.2f);
    float fr = d - (float)N;                                      /* 0.2 .. 1.2: the allpass's share */
    if (N > EVKP_KS_LEN - 2) { N = EVKP_KS_LEN - 2; fr = 0.5f; }
    k->n = N;
    k->ap = (1.f - fr) / (1.f + fr);
    k->step = 1.f / (float)div;
    /* the decay: a loop's gain so that the note falls 60 dB in its time (settings 3-4, ms) */
    float t60 = (float)(m->set[3] | m->set[4] << 8) * 0.001f;
    if (t60 < 0.05f) t60 = 0.05f;
    k->gain = m_db(-60.f * (period / m->sr) / t60);
    m->hz = hz;
}
static void ksStart(evkp_model* m, uint32_t seed)
{
    evkp_ks* k = &m->u.ks;
    k->damp = 0.03f + 0.62f * u8(m->set, 1);                     /* the loss filter, (1-a) x + a x1: damping */
    k->buzz = u8(m->set, 5);                                      /* the bridge's buzz (sawari): how much, from what swing */
    k->buzzFrom = 0.05f + 0.95f * u8(m->set, 6);
    ksTune(m, m->hz);
    uint32_t r = seed;
    const int N = k->n;
    const float bright = m_clamp(u8(m->set, 0) * 0.75f + (float)m->velocity / 127.f * 0.25f, 0.f, 1.f);
    const float pick = 0.02f + 0.48f * u8(m->set, 2);            /* 100%: the middle of the string */
    float tmp[EVKP_KS_LEN];
    for (int i = 0; i < N; ++i) {                                 /* the string bent at the pick, and some noise */
        const float t = (float)i / (float)N;
        const float tri = t < pick ? t / pick : (1.f - t) / (1.f - pick);
        tmp[i] = bright * m_rnd(&r) + (1.f - bright) * (2.f * tri - 1.f);   /* brighter: more of a sharp, noisy pluck */
    }
    const float a = 0.1f + 0.9f * m_ex2(m_log2(bright + 1e-4f) * 0.5f);   /* a lowpass on it, once round: the brightness */
    { float z = tmp[N - 1]; for (int i = 0; i < N; ++i) { z += a * (tmp[i] - z); tmp[i] = z; } }
    const int D = (int)(pick * (float)N) > 0 ? (int)(pick * (float)N) : 1;   /* the pick's comb: what reflects back cancels */
    float mean = 0.f, peak = 1e-6f;
    for (int i = 0; i < N; ++i) mean += tmp[i];
    mean /= (float)N;
    float out[EVKP_KS_LEN];
    for (int i = 0; i < N; ++i) { out[i] = (tmp[i] - mean) - 0.5f * (tmp[(i + N - D) % N] - mean); if (m_abs(out[i]) > peak) peak = m_abs(out[i]); }
    for (int i = 0; i < EVKP_KS_LEN; ++i) k->buf[i] = 0;
    for (int i = 0; i < N; ++i) k->buf[i] = (int16_t)(out[i] / peak * 16000.f);
    k->w = N; k->apZ = 0.f; k->lpZ = 0.f; k->last = 0.f; k->prev = 0.f; k->frac = 0.f; k->quiet = 1.f;
}
EVKP_HOT static float ksStep(evkp_ks* k)
{
    const int r = (k->w - k->n) & (EVKP_KS_LEN - 1);
    const float x = (float)k->buf[r] * (1.f / 16384.f);
    float y = (1.f - k->damp) * x + k->damp * k->lpZ;            /* the loss */
    k->lpZ = x;
    if (k->buzz > 0.f) {                                          /* the string meets the bridge past a swing: it buzzes */
        const float ay = m_abs(y);
        if (ay > k->buzzFrom) { const float c = k->buzzFrom + (ay - k->buzzFrom) * (1.f - k->buzz); y = y < 0.f ? -c : c; }
    }
    const float o = k->ap * y + k->apZ; k->apZ = y - k->ap * o;   /* the fractional delay */
    float v = o * k->gain * 16384.f;
    v = v > 32767.f ? 32767.f : v < -32768.f ? -32768.f : v;
    k->buf[k->w] = (int16_t)v;
    k->w = (k->w + 1) & (EVKP_KS_LEN - 1);
    return x;
}
EVKP_HOT static float ksNext(evkp_model* m)
{
    evkp_ks* k = &m->u.ks;
    if (k->div == 1) { const float y = ksStep(k) * 0.9f; k->quiet = k->quiet * 0.9995f; if (m_abs(y) > k->quiet) k->quiet = m_abs(y); return y; }
    k->frac += k->step;                                           /* a low note: the string runs at sr / div, read between */
    if (k->frac >= 1.f) { k->frac -= 1.f; k->prev = k->last; k->last = ksStep(k); k->quiet = k->quiet * 0.999f; if (m_abs(k->last) > k->quiet) k->quiet = m_abs(k->last); }
    return (k->prev + (k->last - k->prev) * k->frac) * 0.9f;     /* (levels matched to the 0.9 build's) */
}

/* ---------------------------------------------------------------- 1 Tonewheel and pipes */
static const int8_t kTwFoot[9] = { -12, 7, 0, 12, 19, 24, 28, 31, 36 };   /* 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1' */
/* the tonewheels' tuning: the gear ratios make each pitch class a little off equal temperament (cents, about) */
static const float kTwCents[12] = { 0.f, -0.36f, 0.27f, -0.16f, 0.46f, -0.08f, 0.04f, 0.19f, -0.49f, 0.12f, 0.38f, -0.27f };
enum { TBL = 256 };
static float kWheel[TBL + 1], kPipe[TBL + 1];
static int tablesMade;
static void makeTables(void)
{
    if (tablesMade) return;
    for (int i = 0; i <= TBL; ++i) {
        const float p = 2.f * PI_F * (float)i / (float)TBL;
        kWheel[i] = m_sin(p) + 0.012f * m_sin(3.f * p);           /* a wheel is near a sine, a trace of the 3rd */
        kPipe[i] = (m_sin(p) + 0.32f * m_sin(2.f * p) + 0.14f * m_sin(3.f * p) + 0.06f * m_sin(4.f * p) + 0.03f * m_sin(5.f * p)) * 0.72f;
    }
    tablesMade = 1;
}
EVKP_HOT static float tbl(const float* t, float ph) { const float x = ph * (float)TBL; const int i = (int)x; const float f = x - (float)i; return t[i] + (t[i + 1] - t[i]) * f; }
static inline __attribute__((always_inline)) float twWheelHz(float hz, int k, int pipes, int* ok, float sr)
{
    float f = hz * m_ex2((float)kTwFoot[k] / 12.f);
    float note = 69.f + 12.f * m_log2(f / 440.f);
    *ok = 1;
    if (!pipes) {
        while (note > 102.5f) { note -= 12.f; f *= 0.5f; }        /* foldback: no wheel above F#7, none below C1 */
        while (note < 23.5f) { note += 12.f; f *= 2.f; }
        int pc = ((int)(note + 0.5f)) % 12; if (pc < 0) pc += 12;
        f *= m_ex2(kTwCents[pc] / 1200.f);
    }
    if (f > sr * 0.45f) *ok = 0;
    return f;
}
static inline __attribute__((always_inline)) void twTune(evkp_model* m, float hz)
{
    evkp_tw* t = &m->u.tw;
    for (int k = 0; k < 9; ++k) {
        int ok; const float f = twWheelHz(hz, k, t->pipes, &ok, m->sr);
        t->inc[k] = ok ? f / m->sr : 0.f;
    }
    int ok; const float pf = twWheelHz(hz, t->percHarm, t->pipes, &ok, m->sr);
    t->percInc = ok ? pf / m->sr : 0.f;
    m->hz = hz;
}
/* drawbar k (0-8) from settings 0-4: two a byte, the first in the low four bits */
static int twBar(const uint8_t* set, int k) { const int v = (set[k >> 1] >> ((k & 1) * 4)) & 15; return v > 8 ? 8 : v; }
static void twStart(evkp_model* m, uint32_t clock, uint32_t seed)
{
    evkp_tw* t = &m->u.tw;
    makeTables();
    const uint8_t f = m->set[5];                                  /* bits 0-1 percussion (1 second, 2 third), 2 fast, 3 soft, 4 pipes */
    t->pipes = (int8_t)((f >> 4) & 1);
    const int perc = f & 3;
    t->percHarm = (int8_t)(perc == 2 ? 4 : 3);                    /* third: 2 2/3'; second: 4' */
    t->rng = seed;
    twTune(m, m->hz);
    const float window = (float)(clock % (uint32_t)(m->sr * 8.f)) / m->sr;   /* phase-locked: where the wheel is now */
    float sum = 0.f;
    for (int k = 0; k < 9; ++k) {
        const int d = twBar(m->set, k);
        t->amp[k] = d ? m_ex2(-(float)(8 - d) * 0.4983f) : 0.f;   /* 3 dB a step */
        sum += t->amp[k];
        float ph = t->inc[k] * m->sr * window;
        ph -= (float)(int)ph;
        t->ph[k] = t->pipes ? (m_rnd(&t->rng) * 0.5f + 0.5f) : ph;
        t->h3[k] = t->pipes ? 1.f + m_rnd(&t->rng) * 0.0009f : 1.f;   /* pipes are each a hair off */
    }
    if (perc && !(f & 8)) for (int k = 0; k < 9; ++k) t->amp[k] *= 0.7f;   /* full percussion takes 3 dB off */
    const float norm = 1.f / (sum > 1.5f ? sum : 1.5f) * 0.9f;
    for (int k = 0; k < 9; ++k) t->amp[k] *= norm;
    t->leak = u8(m->set, 7) * 0.02f * norm;
    t->perc = perc ? ((f & 8) ? 0.5f : 1.f) * norm * 1.5f : 0.f;
    t->percMul = m_db(-60.f / (((f & 4) ? 0.3f : 1.2f) * m->sr));
    t->percPh = t->ph[t->percHarm];
    t->click = u8(m->set, 6) * (t->pipes ? 0.25f : 0.5f);
    t->clickMul = m_db(-60.f / ((t->pipes ? 0.06f : 0.004f) * m->sr));
    t->clickLp = 0.f;
    t->speak = t->pipes ? 0.f : 1.f;
    t->speakMul = m_db(-60.f / (0.09f * m->sr));                  /* a pipe speaks over about 90 ms */
    t->chiffBp[0] = t->chiffBp[1] = 0.f;
    t->chiffK = 2.f * m_sin(PI_F * m_clamp(m->hz * 3.f / m->sr, 0.001f, 0.45f));
}
EVKP_HOT static float twNext(evkp_model* m)
{
    evkp_tw* t = &m->u.tw;
    const float* w = t->pipes ? kPipe : kWheel;
    float y = 0.f;
    for (int k = 0; k < 9; ++k) {
        if (t->inc[k] <= 0.f) continue;
        const float a = t->amp[k] + t->leak;
        if (a > 0.f) y += a * tbl(w, t->ph[k]);
        t->ph[k] += t->inc[k] * t->h3[k]; if (t->ph[k] >= 1.f) t->ph[k] -= 1.f;
    }
    if (t->perc > 1e-5f && t->percInc > 0.f) {
        y += t->perc * tbl(kWheel, t->percPh);
        t->percPh += t->percInc; if (t->percPh >= 1.f) t->percPh -= 1.f;
        t->perc *= t->percMul;
    }
    if (t->pipes) {                                               /* the speech: the pipe's tone grows, the chiff fades */
        t->speak = 1.f - (1.f - t->speak) * t->speakMul;
        y *= t->speak;
        if (t->click > 1e-5f) {                                   /* the chiff: noise rung at the 3rd harmonic */
            const float n = m_rnd(&t->rng);
            t->chiffBp[0] += t->chiffK * t->chiffBp[1];
            t->chiffBp[1] += t->chiffK * (n - t->chiffBp[0] - 0.3f * t->chiffBp[1]);
            y += t->click * t->chiffBp[0] * 0.5f;
            t->click *= t->clickMul;
        }
    } else if (t->click > 1e-5f) {                                /* the key click: the contacts closing */
        t->clickLp += 0.5f * (m_rnd(&t->rng) - t->clickLp);
        y += t->click * t->clickLp;
        t->click *= t->clickMul;
    }
    return y;
}

/* ---------------------------------------------------------------- 2 Modal */
static const float kModeRatio[8][EVKP_MODES] = {
    { 1.f, 3.98f, 9.38f, 15.6f, 23.4f, 32.8f, 43.6f, 56.0f, 70.0f, 85.5f },            /* marimba bar (tuned) */
    { 1.f, 2.756f, 5.404f, 8.933f, 13.34f, 18.64f, 24.81f, 31.87f, 39.81f, 48.63f },   /* free bar */
    { 0.5f, 1.f, 1.183f, 1.506f, 2.f, 2.514f, 2.662f, 3.011f, 4.166f, 5.433f },        /* bell */
    { 1.f, 2.32f, 4.25f, 6.63f, 9.38f, 12.6f, 16.1f, 20.0f, 24.3f, 29.0f },            /* glass */
    { 1.f, 6.267f, 17.55f, 34.39f, 56.84f, 84.91f, 118.6f, 157.9f, 202.8f, 253.3f },   /* tine (a clamped bar) */
    { 1.f, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f, 3.6f, 3.652f },     /* drum head */
    { 1.f, 1.62f, 2.21f, 2.67f, 3.16f, 3.6f, 4.04f, 4.5f, 4.94f, 5.37f },              /* plate */
    { 1.f, 2.f, 3.f, 4.f, 5.f, 6.f, 7.f, 8.f, 9.f, 10.f },                             /* string */
};
static inline __attribute__((always_inline)) void mdTune(evkp_model* m, float hz)
{
    evkp_modal* d = &m->u.md;
    for (int i = 0; i < EVKP_MODES; ++i) {
        const float f = hz * d->ratio[i];
        if (f >= m->sr * 0.45f) { d->b1[i] = 0.f; d->b2[i] = 0.f; continue; }
        const float w = 2.f * PI_F * f / m->sr;
        d->b1[i] = 2.f * d->r[i] * m_cos(w);
        d->b2[i] = -d->r[i] * d->r[i];
    }
    m->hz = hz;
}
static void mdStart(evkp_model* m, uint32_t seed)
{
    evkp_modal* d = &m->u.md;
    const int body = m->set[0] & 7;
    const float hard = m_clamp(u8(m->set, 1) * 0.8f + (float)m->velocity / 127.f * 0.2f, 0.f, 1.f);
    float t60 = (float)m->set[2] * 0.05f;                         /* setting 2: in 50 ms steps */
    if (t60 < 0.03f) t60 = 0.03f;
    const float damping = u8(m->set, 3) * 1.5f;                   /* high modes die sooner */
    const float stretch = 1.f + ((float)m->set[4] - 128.f) / 1280.f;
    const float pos = 0.02f + 0.48f * u8(m->set, 5);
    d->rng = seed;
    float sum = 0.f;
    for (int i = 0; i < EVKP_MODES; ++i) {
        const float ratio = m_ex2(m_log2(kModeRatio[body][i]) * stretch);
        d->ratio[i] = ratio;
        const float t = t60 / (1.f + damping * (ratio > 1.f ? ratio - 1.f : 0.f));
        d->r[i] = m_db(-60.f / (t * m->sr));
        float g = m_abs(m_sin(PI_F * (float)(i + 1) * pos));       /* where it's struck: some modes have a node there */
        g = g < 0.08f ? 0.08f : g;
        g *= m_ex2(-m_log2(ratio > 0.5f ? ratio : 0.5f) * (1.f - hard) * 1.6f);   /* a soft mallet: less of the high modes */
        d->g[i] = g; sum += g;
        d->y1[i] = d->y2[i] = 0.f;
    }
    mdTune(m, m->hz);
    for (int i = 0; i < EVKP_MODES; ++i) {
        const float f = m->hz * d->ratio[i];
        const float sw = m_sin(2.f * PI_F * (f < m->sr * 0.45f ? f : m->sr * 0.45f) / m->sr);
        d->g[i] = d->g[i] / sum * (sw > 0.01f ? sw : 0.01f) * 6.f;       /* an impulse then rings at about g */
    }
    d->exc = 1.f; d->excMul = m_db(-60.f / (0.012f * m->sr));    /* the strike's noise: about 12 ms */
    d->bow = u8(m->set, 6) * 0.5f; d->bowLp = 0.f; d->quiet = 1.f;
}
EVKP_HOT static float mdNext(evkp_model* m)
{
    evkp_modal* d = &m->u.md;
    float x = d->exc >= 1.f ? 1.f : 0.f;                         /* the strike, */
    if (d->bow > 0.f && d->exc > 1e-4f) { d->bowLp += 0.5f * (m_rnd(&d->rng) - d->bowLp); x += d->bow * d->bowLp * d->exc; }   /* and its noise */
    d->exc *= d->excMul;
    float y = 0.f;
    for (int i = 0; i < EVKP_MODES; ++i) {
        if (d->b2[i] == 0.f) continue;
        const float v = d->b1[i] * d->y1[i] + d->b2[i] * d->y2[i] + d->g[i] * x;
        d->y2[i] = d->y1[i]; d->y1[i] = v;
        y += v;
    }
    d->quiet *= 0.9998f; if (m_abs(y) > d->quiet) d->quiet = m_abs(y);
    return y;
}

/* ---------------------------------------------------------------- 3 Scanned */
static inline __attribute__((always_inline)) void scTune(evkp_model* m, float hz) { m->u.sc.inc = hz / m->sr * (float)EVKP_SCAN_N; m->hz = hz; }
static void scStart(evkp_model* m)
{
    evkp_scan* c = &m->u.sc;
    const int shape = m->set[0];                                  /* 0 pluck, 1 hammer, 2 sine, 3 saw, 4 square, 5 noise */
    c->k = 0.02f + 0.43f * u8(m->set, 1);                         /* tension */
    c->center = 0.0002f + 0.03f * u8(m->set, 2);                  /* centring */
    c->damp = 0.002f + 0.05f * u8(m->set, 3);
    const float width = 0.04f + 0.5f * u8(m->set, 4);             /* the hammer's width */
    static const int8_t kStride[4] = { 1, 3, 5, 7 };              /* the scan path: round, or skipping masses */
    c->stride = kStride[m->set[5] & 3];
    c->fixedEnds = 0;
    uint32_t r = (uint32_t)m->velocity * 7919u + 17u;
    float peak = 1e-6f;
    for (int i = 0; i < EVKP_SCAN_N; ++i) {
        const float u = (float)i / (float)EVKP_SCAN_N;
        float v;
        switch (shape) {
            case 0: { const float p = 0.3f; v = u < p ? u / p : (1.f - u) / (1.f - p); break; }             /* plucked */
            case 1: { float t = (u - 0.3f) / width; v = 1.f - t * t; v = v > 0.f ? v * v : 0.f; break; }    /* a hammer's bump */
            case 2: v = m_sin(2.f * PI_F * u); break;
            case 3: v = 2.f * u - 1.f; break;
            case 4: v = u < 0.5f ? 1.f : -1.f; break;
            default: v = m_rnd(&r); break;
        }
        if (shape >= 2 && shape != 5 && width < 0.5f) {           /* a narrower hammer: the shape only where it struck */
            float t = (u - 0.3f) / (width * 2.f); const float w = 1.f - t * t; v *= w > 0.f ? w : 0.f;
        }
        c->x[i] = v * (0.8f + 0.2f * (float)m->velocity / 127.f); c->v[i] = 0.f;
        if (m_abs(c->x[i]) > peak) peak = m_abs(c->x[i]);
    }
    c->norm = 1.f / peak;
    float mean = 0.f;
    for (int i = 0; i < EVKP_SCAN_N; ++i) mean += c->x[i];
    mean /= (float)EVKP_SCAN_N;
    for (int i = 0; i < EVKP_SCAN_N; ++i) c->xp[i] = c->x0[i] = c->x[i] - mean;
    c->phase = 0.f;
    c->tick = 0.f;
    c->tickStep = 30.f * m_ex2(u8(m->set, 6) * 6.5f) / m->sr;    /* motion: 30 .. 2700 steps a second */
    scTune(m, m->hz);
}
EVKP_HOT static void scStepString(evkp_scan* c)
{
    float mean = 0.f;
    for (int i = 0; i < EVKP_SCAN_N; ++i) {
        const int a = i == 0 ? EVKP_SCAN_N - 1 : i - 1, b = i == EVKP_SCAN_N - 1 ? 0 : i + 1;
        const float f = c->k * (c->x[a] + c->x[b] - 2.f * c->x[i]) - c->center * c->x[i] - c->damp * c->v[i];
        c->v[i] += f;
    }
    for (int i = 0; i < EVKP_SCAN_N; ++i) { c->x[i] += c->v[i]; mean += c->x[i]; }
    if (c->fixedEnds) { c->x[0] = c->x[EVKP_SCAN_N - 1] = 0.f; c->v[0] = c->v[EVKP_SCAN_N - 1] = 0.f; }
    mean /= (float)EVKP_SCAN_N;
    for (int i = 0; i < EVKP_SCAN_N; ++i) { c->xp[i] = c->x0[i]; c->x0[i] = c->x[i] - mean; }
}
EVKP_HOT static float scRead(const float* t, int i, float f, int st)   /* cubic (Catmull-Rom) along the scan path */
{
    const int n = EVKP_SCAN_N;
    const float y0 = t[((i + n - 1) * st) % n], y1 = t[(i * st) % n], y2 = t[((i + 1) * st) % n], y3 = t[((i + 2) * st) % n];
    return y1 + 0.5f * f * (y2 - y0 + f * (2.f * y0 - 5.f * y1 + 4.f * y2 - y3 + f * (3.f * (y1 - y2) + y3 - y0)));
}
EVKP_HOT static float scNext(evkp_model* m)
{
    evkp_scan* c = &m->u.sc;
    c->tick += c->tickStep;
    if (c->tick >= 1.f) { c->tick -= (float)(int)c->tick; scStepString(c); }
    const int i = (int)c->phase; const float f = c->phase - (float)i;
    const float a = scRead(c->xp, i, f, c->stride), b = scRead(c->x0, i, f, c->stride);
    const float y = a + (b - a) * c->tick;                       /* from the shape before to the shape now, smoothly */
    c->phase += c->inc; while (c->phase >= (float)EVKP_SCAN_N) c->phase -= (float)EVKP_SCAN_N;
    return y * c->norm * 0.9f;
}

/* ---------------------------------------------------------------- 4 Formant */
/* the five formants of five vowels (a e i o u) for four voices: frequency (Hz), level (dB), bandwidth (Hz) */
static const int16_t kFormant[4][5][15] = {
    { /* bass */
      { 600, 1040, 2250, 2450, 2750, 0, -7, -9, -9, -20, 60, 70, 110, 120, 130 },
      { 400, 1620, 2400, 2800, 3100, 0, -12, -9, -12, -18, 40, 80, 100, 120, 120 },
      { 250, 1750, 2600, 3050, 3340, 0, -30, -16, -22, -28, 60, 90, 100, 120, 120 },
      { 400, 750, 2400, 2600, 2900, 0, -11, -21, -20, -40, 40, 80, 100, 120, 120 },
      { 350, 600, 2400, 2675, 2950, 0, -20, -32, -28, -36, 40, 80, 100, 120, 120 } },
    { /* tenor */
      { 650, 1080, 2650, 2900, 3250, 0, -6, -7, -8, -22, 80, 90, 120, 130, 140 },
      { 400, 1700, 2600, 3200, 3580, 0, -14, -12, -14, -20, 70, 80, 100, 120, 120 },
      { 290, 1870, 2800, 3250, 3540, 0, -15, -18, -20, -30, 40, 90, 100, 120, 120 },
      { 400, 800, 2600, 2800, 3000, 0, -10, -12, -12, -26, 40, 80, 100, 120, 120 },
      { 350, 600, 2700, 2900, 3300, 0, -20, -17, -14, -26, 40, 60, 100, 120, 120 } },
    { /* alto */
      { 800, 1150, 2800, 3500, 4950, 0, -4, -20, -36, -60, 80, 90, 120, 130, 140 },
      { 400, 1600, 2700, 3300, 4950, 0, -24, -30, -35, -60, 60, 80, 120, 150, 200 },
      { 350, 1700, 2700, 3700, 4950, 0, -20, -30, -36, -60, 50, 100, 120, 150, 200 },
      { 450, 800, 2830, 3500, 4950, 0, -9, -16, -28, -55, 70, 80, 100, 130, 135 },
      { 325, 700, 2530, 3500, 4950, 0, -12, -30, -40, -64, 50, 60, 170, 180, 200 } },
    { /* soprano */
      { 800, 1150, 2900, 3900, 4950, 0, -6, -32, -20, -50, 80, 90, 120, 130, 140 },
      { 350, 2000, 2800, 3600, 4950, 0, -20, -15, -40, -56, 60, 100, 120, 150, 200 },
      { 270, 2140, 2950, 3900, 4950, 0, -12, -26, -26, -44, 60, 90, 100, 120, 120 },
      { 450, 800, 2830, 3800, 4950, 0, -11, -22, -22, -50, 40, 80, 100, 120, 120 },
      { 325, 700, 2700, 3800, 4950, 0, -16, -35, -40, -60, 50, 60, 170, 180, 200 } },
};
static inline __attribute__((always_inline)) void foTune(evkp_model* m, float hz) { m->u.fo.inc = hz / m->sr; m->hz = hz; }
static void foStart(evkp_model* m, uint32_t seed)
{
    evkp_formant* f = &m->u.fo;
    const int voice = m->set[1] & 3;
    const float vpos = u8(m->set, 0) * 4.f;                       /* a e i o u, and between */
    const int v0 = (int)vpos > 3 ? 3 : (int)vpos; const float vf = vpos - (float)v0;
    const float bwScale = m_ex2(((float)m->set[3] - 128.f) / 64.f);   /* width */
    const float shift = m_ex2(((float)m->set[4] - 128.f) / 256.f);    /* formant shift */
    for (int k = 0; k < 5; ++k) {
        const int16_t* a = kFormant[voice][v0]; const int16_t* b = kFormant[voice][v0 + 1];
        const float hz = ((float)a[k] + ((float)b[k] - (float)a[k]) * vf) * shift;
        const float db = (float)a[5 + k] + ((float)b[5 + k] - (float)a[5 + k]) * vf;
        const float bw = ((float)a[10 + k] + ((float)b[10 + k] - (float)a[10 + k]) * vf) * bwScale;
        f->z1[k] = f->z2[k] = 0.f;
        if (hz >= m->sr * 0.45f) { f->b1[k] = f->b2[k] = f->g[k] = 0.f; continue; }
        const float r = m_ex2(-PI_F * bw / m->sr * 1.442695f);
        f->b1[k] = 2.f * r * m_cos(2.f * PI_F * hz / m->sr);
        f->b2[k] = -r * r;
        f->g[k] = m_db(db) * (1.f - r) * 2.2f;
    }
    f->open = 0.9f - 0.4f * u8(m->set, 5);                        /* brightness: the pulse's open share, smaller brighter */
    f->breath = u8(m->set, 2) * 0.5f;
    f->jitter = 0.004f;
    f->rng = seed; f->phase = 0.f; f->lp = 0.f;
    foTune(m, m->hz);
}
EVKP_HOT static float foNext(evkp_model* m)
{
    evkp_formant* f = &m->u.fo;
    const float p0 = f->phase;
    f->phase += f->inc;
    if (f->phase >= 1.f) { f->phase -= 1.f; if (f->jitter > 0.f) f->phase += f->jitter * m_rnd(&f->rng) * 0.2f; if (f->phase < 0.f) f->phase = 0.f; }
    /* the glottal flow, sin^2 over the open share; its slope excites the tract (the closing is the bright part) */
    const float g0 = p0 < f->open ? m_sin(PI_F * p0 / f->open) : 0.f, g1 = f->phase < f->open ? m_sin(PI_F * f->phase / f->open) : 0.f;
    float x = (g1 * g1 - g0 * g0) / (f->inc * PI_F * 2.f / f->open + 1e-6f);
    if (f->breath > 0.f) { f->lp += 0.5f * (m_rnd(&f->rng) - f->lp); x += f->breath * f->lp * (0.3f + g1 * g1); }
    float y = 0.f;
    for (int k = 0; k < 5; ++k) {
        if (f->g[k] == 0.f) continue;
        const float v = f->b1[k] * f->z1[k] + f->b2[k] * f->z2[k] + f->g[k] * x;
        f->z2[k] = f->z1[k]; f->z1[k] = v; y += v;
    }
    return y * 1.35f;
}

/* ---------------------------------------------------------------- 5 Analog */
/* PolyBLEP: a step's band-limited correction over the sample either side of it (t: the phase, dt: its step) */
static inline __attribute__((always_inline)) float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
    if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
    return 0.f;
}
static inline __attribute__((always_inline)) float vaSaw(float p, float dt) { return 2.f * p - 1.f - blep(p, dt); }
static inline __attribute__((always_inline)) float vaPulse(float p, float dt, float pw)
{
    float q = p - pw; if (q < 0.f) q += 1.f;
    return (p < pw ? 1.f : -1.f) + blep(p, dt) - blep(q, dt) - (2.f * pw - 1.f);   /* (less its mean: centred; 0.9.0-0.9.7 added it, a DC offset away from 50 %) */
}
static void vaTune(evkp_model* m, float hz)
{
    evkp_va* v = &m->u.va;
    m->hz = hz;
    v->base = hz / m->sr;
    v->inc1 = v->base * (1.f + v->driftV);
    v->inc2 = v->inc1 * v->ratio2;
}
static void vaStart(evkp_model* m, uint32_t seed)
{
    evkp_va* v = &m->u.va;
    static const float kInterval[5] = {1.f, 1.4983071f, 2.f, 0.5f, 4.f};
    v->wave = (int8_t)(m->set[0] < 5 ? m->set[0] : 0);
    v->pw = 0.5f - 0.45f * u8(m->set, 1);                         /* (stack: spread, read below) */
    v->spread = u8(m->set, 1) * 0.0289f;                           /* (stack: up to 50 cents either way) */
    v->pwmDepth = 0.45f * u8(m->set, 2);
    v->pwmInc = (0.1f * m_ex2(u8(m->set, 3) * 6.6f)) / m->sr;     /* 0.1-10 Hz */
    v->lvl2 = u8(m->set, 4);
    const float cents = 50.f * u8(m->set, 5);
    v->sync = (float)m->set[7] > 0.f ? 1.f + 3.f * u8(m->set, 7) : 0.f;
    v->ratio2 = v->sync > 0.f ? v->sync : kInterval[m->set[6] < 5 ? m->set[6] : 0] * m_ex2(cents / 1200.f);
    v->sub = u8(m->set, 8); v->noise = u8(m->set, 9); v->drift = u8(m->set, 10) * 0.006f;   /* (drift: to 10 cents) */
    v->rng = seed; v->driftV = 0.f; v->tick = 0;
    v->p1 = 0.f; v->p2 = 0.f; v->ps = 0.f; v->pwmPh = 0.f;
    v->ss[0] = 0.f; v->ss[1] = 0.33f; v->ss[2] = 0.67f;
    vaTune(m, m->hz);
}
EVKP_HOT static float vaNext(evkp_model* m)
{
    evkp_va* v = &m->u.va;
    if (v->drift > 0.f && ++v->tick >= 64) {                     /* (a slow random walk of the pitch) */
        v->tick = 0;
        v->driftV = v->driftV * 0.995f + v->drift * 0.02f * m_rnd(&v->rng);
        if (v->driftV > v->drift) v->driftV = v->drift; else if (v->driftV < -v->drift) v->driftV = -v->drift;
        v->inc1 = v->base * (1.f + v->driftV); v->inc2 = v->inc1 * v->ratio2;
    }
    const float dt = v->inc1;
    float pw = v->pw;
    if (v->pwmDepth > 0.f) {
        v->pwmPh += v->pwmInc; if (v->pwmPh >= 1.f) v->pwmPh -= 1.f;
        const float tri = v->pwmPh < 0.5f ? 4.f * v->pwmPh - 1.f : 3.f - 4.f * v->pwmPh;
        pw = m_clamp(pw + v->pwmDepth * tri, 0.05f, 0.95f);
    }
    v->p1 += dt;
    int wrapped = 0;
    if (v->p1 >= 1.f) { v->p1 -= 1.f; wrapped = 1; }
    float y;
    switch (v->wave) {
        case 1: y = vaPulse(v->p1, dt, 0.5f); break;
        case 2: y = vaPulse(v->p1, dt, pw); break;
        case 3: y = 4.f * m_abs(v->p1 - 0.5f) - 1.f; break;      /* (a triangle's partials fall fast: plain is clean) */
        case 4: {
            y = 0.f;
            const float d[3] = {1.f, 1.f + v->spread, 1.f - v->spread};
            for (int k = 0; k < 3; ++k) {
                const float dk = dt * d[k];
                v->ss[k] += dk; if (v->ss[k] >= 1.f) v->ss[k] -= 1.f;
                y += vaSaw(v->ss[k], dk);
            }
            y *= 0.6f;
            break;
        }
        default: y = vaSaw(v->p1, dt); break;
    }
    if (v->lvl2 > 0.f) {
        const float dt2 = v->inc2;
        v->p2 += dt2;
        if (v->sync > 0.f && wrapped) v->p2 = v->p1 * v->ratio2;        /* hard sync: restarts with oscillator 1 */
        while (v->p2 >= 1.f) v->p2 -= 1.f;
        const float y2 = v->wave == 1 ? vaPulse(v->p2, dt2, 0.5f) : v->wave == 2 ? vaPulse(v->p2, dt2, pw)
                       : v->wave == 3 ? 4.f * m_abs(v->p2 - 0.5f) - 1.f : vaSaw(v->p2, dt2);
        y += v->lvl2 * y2;
    }
    if (v->sub > 0.f) {
        const float ds = 0.5f * dt;
        v->ps += ds; if (v->ps >= 1.f) v->ps -= 1.f;
        y += v->sub * vaPulse(v->ps, ds, 0.5f);
    }
    if (v->noise > 0.f) y += v->noise * m_rnd(&v->rng);
    return y * 0.45f;
}

/* ---------------------------------------------------------------- 7 Drum */
/* A two-pole band-pass's coefficients (gain 1 at hz) */
static void drBand(evkp_drum* d, float hz, float q, float sr)
{
    if (hz > sr * 0.45f) hz = sr * 0.45f;
    const float r = 1.f - PI_F * hz / (q * sr);
    d->b1 = 2.f * r * m_cos(2.f * PI_F * hz / sr); d->b2 = -r * r; d->bg = 1.f - r;
    d->z1 = d->z2 = 0.f;
}
static inline __attribute__((always_inline)) float drBandRun(evkp_drum* d, float x)
{
    const float y = d->b1 * d->z1 + d->b2 * d->z2 + d->bg * x;
    d->z2 = d->z1; d->z1 = y;
    return y;
}
static float drMul(float seconds, float sr) { return m_ex2(-1.442695f / (seconds * sr)); }   /* to 1/e in seconds */
static void drTune(evkp_model* m, float hz)
{
    evkp_drum* d = &m->u.dr;
    static const float kBase[8] = {52.f, 185.f, 115.f, 1.f, 1.f, 1.f, 1650.f, 540.f};
    const float tune = m_ex2(((float)m->set[1] - 128.f) / 128.f);
    const float follow = u8(m->set, 6);
    const float key = follow > 0.f ? m_ex2(follow * m_log2(hz / 261.63f)) : 1.f;
    m->hz = hz;
    d->f0 = kBase[d->kind] * tune * key;
    static const float kHat[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.f, 800.f};   /* the metallic squares' ratios */
    if (d->kind == 3 || d->kind == 4) for (int k = 0; k < 6; ++k) d->inc[k] = kHat[k] * 2.f * tune * key / m->sr;
    if (d->kind == 7) { d->inc[0] = d->f0 / m->sr; d->inc[1] = d->f0 * 1.4815f / m->sr; }
}
static void drStart(evkp_model* m, uint32_t seed)
{
    evkp_drum* d = &m->u.dr;
    d->kind = (int8_t)(m->set[0] < 8 ? m->set[0] : 0);
    d->rng = seed; d->claps = 3;                                /* (the clap's bursts: 0-2 while they come) */
    for (int k = 0; k < 6; ++k) d->ph[k] = 0.f;
    drTune(m, m->hz);
    const float decay = m_ex2(u8(m->set, 2) * 6.f);               /* 1-64 times the drum's own */
    static const float kDecay[8] = {0.09f, 0.05f, 0.08f, 0.012f, 0.10f, 0.05f, 0.012f, 0.03f};
    const float vel = (float)m->velocity / 127.f;
    d->env = 0.6f + 0.4f * vel; d->envMul = drMul(kDecay[d->kind] * decay, m->sr);
    d->sw = d->kind == 0 ? 6.f * u8(m->set, 5) : d->kind == 2 ? 2.f * u8(m->set, 5) : 0.f;
    d->swMul = drMul(d->kind == 0 ? 0.035f : 0.06f, m->sr);
    d->click = u8(m->set, 4); d->clickMul = drMul(0.004f, m->sr);
    d->noise = u8(m->set, 7);
    const float tone = u8(m->set, 3);
    d->hp = d->lp = 0.f;
    d->hpA = m_ex2(-2.f * PI_F * (2000.f + 6000.f * tone) / m->sr * 1.442695f);
    switch (d->kind) {
        case 1: drBand(d, 1800.f + 4000.f * tone, 0.7f, m->sr); break;                 /* the snare's wires */
        case 3: case 4: drBand(d, 7000.f + 3000.f * tone, 1.2f, m->sr); break;          /* the hats' ring */
        case 5: drBand(d, 900.f + 1200.f * tone, 2.f, m->sr); d->clapT = 0.f; d->claps = 0; break;
        case 7: drBand(d, 2000.f + 1500.f * tone, 1.5f, m->sr); break;
        default: drBand(d, 3000.f, 1.f, m->sr); break;
    }
}
EVKP_HOT static float drNext(evkp_model* m)
{
    evkp_drum* d = &m->u.dr;
    const float sr = m->sr;
    float y = 0.f;
    const float n = m_rnd(&d->rng);
    switch (d->kind) {
        case 0: case 2: {                                         /* kick, tom: a sine falling to its pitch */
            d->ph[0] += d->f0 * (1.f + d->sw) / sr; if (d->ph[0] >= 1.f) d->ph[0] -= 1.f;
            d->sw *= d->swMul;
            y = m_sin(2.f * PI_F * d->ph[0] - PI_F) * d->env;
            if (d->noise > 0.f) y += 0.3f * d->noise * drBandRun(d, n) * d->env;
            break;
        }
        case 1: {                                                 /* snare: two body tones and the wires */
            d->ph[0] += d->f0 / sr; if (d->ph[0] >= 1.f) d->ph[0] -= 1.f;
            d->ph[1] += d->f0 * 1.83f / sr; if (d->ph[1] >= 1.f) d->ph[1] -= 1.f;
            const float body = 0.6f * m_sin(2.f * PI_F * d->ph[0] - PI_F) + 0.4f * m_sin(2.f * PI_F * d->ph[1] - PI_F);
            const float bodyEnv = d->env * d->env;                /* (the body dies twice as fast as the wires) */
            y = (1.f - 0.5f * d->noise) * body * bodyEnv + (0.3f + 1.2f * d->noise) * drBandRun(d, n) * d->env;
            break;
        }
        case 3: case 4: {                                         /* hats: six squares, rung through a band */
            float sq = 0.f;
            for (int k = 0; k < 6; ++k) { d->ph[k] += d->inc[k]; if (d->ph[k] >= 1.f) d->ph[k] -= 1.f; sq += d->ph[k] < 0.5f ? 1.f : -1.f; }
            const float x = (1.f - d->noise) * sq * 0.17f + d->noise * n;
            d->hp = d->hpA * (d->hp + x - d->lp); d->lp = x;  /* (a one-pole high-pass: hp holds its output, lp the input) */
            y = 2.5f * drBandRun(d, d->hp) * d->env;
            break;
        }
        case 5: {                                                 /* clap: three quick bursts, then the room */
            d->clapT += 1.f / sr;
            if (d->claps < 3 && d->clapT >= 0.011f) { d->clapT = 0.f; d->claps++; d->click = 1.f; }
            const float burst = d->claps < 3 ? d->click : 0.f;
            y = 3.f * drBandRun(d, n) * (burst + (d->claps >= 3 ? d->env : 0.f));
            if (d->claps < 3) { d->click *= drMul(0.006f, sr); return y * 0.7f; }
            break;
        }
        case 6: {                                                 /* rim: a high knock */
            d->ph[0] += d->f0 / sr; if (d->ph[0] >= 1.f) d->ph[0] -= 1.f;
            d->ph[1] += d->f0 * 0.3f / sr; if (d->ph[1] >= 1.f) d->ph[1] -= 1.f;
            y = (0.7f * m_sin(2.f * PI_F * d->ph[0] - PI_F) + 0.5f * m_sin(2.f * PI_F * d->ph[1] - PI_F)) * d->env;
            break;
        }
        default: {                                                /* cowbell: two squares through a band */
            for (int k = 0; k < 2; ++k) { d->ph[k] += d->inc[k]; if (d->ph[k] >= 1.f) d->ph[k] -= 1.f; }
            const float x = (d->ph[0] < 0.5f ? 1.f : -1.f) + (d->ph[1] < 0.5f ? 1.f : -1.f);
            y = 1.6f * drBandRun(d, x) * d->env;
            break;
        }
    }
    if (d->click > 0.001f && d->kind != 5) { y += d->click * n * 0.8f; d->click *= d->clickMul; }
    d->env *= d->envMul;
    return y;
}

/* ---------------------------------------------------------------- the dispatch */
void evkp_model_start(evkp_model* m, int type, const uint8_t set[12], float sr, float hz, int velocity, uint32_t clock)
{
    m->type = (uint8_t)(type < EVKP_MODEL_TYPES ? type : 0);
    for (int i = 0; i < 12; ++i) m->set[i] = set[i];
    m->sr = sr; m->hz = hz > 1.f ? hz : 1.f; m->velocity = (int8_t)(velocity > 127 ? 127 : velocity < 1 ? 1 : velocity);
    const uint32_t seed = clock * 2654435761u + 12345u;
    switch (m->type) {
        case EVKP_MODEL_PLUCK: ksStart(m, seed); break;
        case EVKP_MODEL_TONEWHEEL: twStart(m, clock, seed); break;
        case EVKP_MODEL_MODAL: mdStart(m, seed); break;
        case EVKP_MODEL_SCAN: scStart(m); break;
        case EVKP_MODEL_ANALOG: vaStart(m, seed); break;
        case EVKP_MODEL_DRUM: drStart(m, seed); break;
        case EVKP_MODEL_MORPH: break;                     /* (evkp.c plays it) */
        default: foStart(m, seed); break;
    }
}
EVKP_HOT void evkp_model_pitch(evkp_model* m, float hz)
{
    if (hz < 1.f) hz = 1.f;
    const float d = hz / m->hz;
    if (d > 0.9995f && d < 1.0005f) return;                       /* (no change worth the work) */
    switch (m->type) {
        case EVKP_MODEL_PLUCK: ksTune(m, hz); break;
        case EVKP_MODEL_TONEWHEEL: twTune(m, hz); break;
        case EVKP_MODEL_MODAL: mdTune(m, hz); break;
        case EVKP_MODEL_SCAN: scTune(m, hz); break;
        case EVKP_MODEL_ANALOG: vaTune(m, hz); break;
        case EVKP_MODEL_DRUM: drTune(m, hz); break;
        case EVKP_MODEL_MORPH: break;
        default: foTune(m, hz); break;
    }
}
EVKP_HOT float evkp_model_next(evkp_model* m)
{
    switch (m->type) {
        case EVKP_MODEL_PLUCK: return ksNext(m);
        case EVKP_MODEL_TONEWHEEL: return twNext(m);
        case EVKP_MODEL_MODAL: return mdNext(m);
        case EVKP_MODEL_SCAN: return scNext(m);
        case EVKP_MODEL_ANALOG: return vaNext(m);
        case EVKP_MODEL_DRUM: return drNext(m);
        case EVKP_MODEL_MORPH: return 0.f;
        default: return foNext(m);
    }
}
EVKP_HOT int evkp_model_silent(const evkp_model* m)
{
    if (m->type == EVKP_MODEL_PLUCK) return m->u.ks.quiet < 1e-5f;
    if (m->type == EVKP_MODEL_MODAL) return m->u.md.exc < 1e-4f && m->u.md.quiet < 1e-5f;
    if (m->type == EVKP_MODEL_DRUM) return m->u.dr.env < 1e-5f && m->u.dr.claps >= 3 && m->u.dr.click < 1e-3f;
    return 0;
}
const char* evkp_model_name(int type)
{
    static const char* const n[EVKP_MODEL_TYPES] = { "Pluck", "Tonewheel", "Modal", "Scanned", "Formant", "Analog", "Morph", "Drum" };
    return type >= 0 && type < EVKP_MODEL_TYPES ? n[type] : "?";
}
