/* Evenkeel FM1 - the SY77's effect section, ported from Evenkeel's core/Effects.cpp (where the comments say why each
 * number is what it is): two modulation units (Mod 1, Mod 2) and two reverb units (Rev 1, Rev 2) in the SY77's three
 * routings, and stereo mix 1 and 2:
 *   off    : group 1 -> Out 1, group 2 -> Out 2
 *   mode 1 : group 1 -> Mod 1 -> Rev 1 -> Out 1;   group 2 -> Mod 2 -> Rev 2 -> Out 2
 *   mode 2 : group 1 -> Mod 1 -> Rev 1 -> Rev 2 -> Out 1;   group 2 -> Mod 2 -> Out 2
 *   mode 3 : group 1 -> Mod 1 (left) + group 1 -> Mod 2 (right) -> Rev 1 -> Rev 2 -> Out 1;   group 2 -> Out 2
 * Out 1 and Out 2 are mixed into the FM-1's one stereo output, as Evenkeel mixes them.
 *
 * What differs from Evenkeel, to fit the FM-1's memory (each a rule for every type, not for any voice):
 *  - Delay memory is 16-bit (Evenkeel's is 32-bit float): about 84 dB below full scale, under the SY77's own.
 *  - The reverbs proper (the eight-line network in types 1-8, 22-24, 31 and 38-40) run at half the sample rate, so
 *    their tails stop at a quarter of it (11 kHz at 44.1 kHz); the SY77's tails are mostly gone by then (their damping).
 *  - The other reverb-unit types (delays, reflections) run at the full rate when their delays fit the unit's memory
 *    as set, and at half the rate when they don't (the longest delays and largest rooms).
 *  - A unit at half the rate is EVKP_FX_LAT samples late (0.7 ms at 44.1 kHz: its half-band filters, flat to 9 kHz),
 *    and so is what passes it dry; the rack then delays its other paths (the other output, the stereo mixes) by as
 *    much, so nothing is heard twice a moment apart. The whole output is that much late while such a unit is in use.
 * Memory: 2 x 5.8 KB for the modulation units, 2 x 48 KB for the reverb units (EVKP_FX_POOL samples each).
 * Plain C11, no library calls, no allocation. */
#ifndef EVKP_FX_H
#define EVKP_FX_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    EVKP_FX_MODLINE = 1456,     /* a modulation unit's delay per side: 30 ms at 48 kHz */
    EVKP_FX_POOL = 24576,       /* a reverb unit's delay memory, samples (48 KB) */
    EVKP_FX_TAPS = 24,
    EVKP_FX_LAT = 30,           /* a half-rate unit's delay (samples): its half-band filters */
    EVKP_FX_ALIGN = 64          /* the most the rack delays an output to keep its paths in step (two half-rate units) */
};

typedef struct { int16_t* buf; int len, w; } evkp_dline;
typedef struct { float b0, b1, b2, a1, a2, z1, z2; } evkp_biquad;

/* the eight-line network reverb */
typedef struct {
    evkp_dline pre, lines[8], ap[4];
    int len[8], apLen[4], preLen;
    float g[8], lp[8], damp, diff, hpA, hpX, hpY, olp, olL, olR, outGain;
    float size, predelayMs;     /* what its memory was laid out for */
} evkp_fdn;

typedef struct {
    uint8_t type, balance, level, p[4];
} evkp_fxparams;

typedef struct {
    int8_t reverb, half;        /* half: runs at half the rate */
    int8_t lite;                /* the rack's quality is Light (EVKP_FX_LIGHT) */
    evkp_fxparams p;
    float sr, rate;             /* the output rate, and the rate it runs at */
    evkp_dline dl[4];
    evkp_biquad f[6];
    evkp_fdn rv[2];
    float phase, fbL, fbR, smBal, smLvl;
    float lfoS, lfoC;           /* a modulation unit's LFO: sin and cos of 2 pi phase, turned a step each sample */
    int ntaps;
    float taps[EVKP_FX_TAPS], tapGain[EVKP_FX_TAPS], tapPan[EVKP_FX_TAPS], tapNorm;
    int32_t tapI[EVKP_FX_TAPS];  /* each tap's whole samples back and fraction, and its gain to each side (once a block) */
    float tapF[EVKP_FX_TAPS], tapGL[EVKP_FX_TAPS], tapGR[EVKP_FX_TAPS];
    /* half rate: the input's history (also the dry sound's, EVKP_FX_LAT late), the half-rate output's, which of a
       pair is next and what the second will be */
    float hinL[64], hinR[64], houtL[32], houtR[32];   /* doubled rings: [p + k] is k samples ago (p from hip, hop) */
    uint8_t hip, hop;
    uint32_t quiet;             /* samples in a row with nothing in and nothing out: past nap, the unit sleeps */
    int32_t nap;                /* its longest way from in to out (samples at the output rate): an echo can come that late */
    int hphase;
    float hnext, hnextR;
    /* what configure worked out: the type's values in their units, the modulation constants, distortion */
    float v[4], c[12], dK[2], dM[2];
    /* the layout of its memory: what it was made for */
    int laidType, laidMax, laidHalf;
    uint8_t laidP[4];
    int16_t* mem;
    int memLen;
} evkp_fxunit;

typedef struct { float buf[EVKP_FX_ALIGN]; int w; } evkp_fxalign;
typedef struct {
    float sr;
    uint8_t mode, mix1, mix2, configured, quality;
    uint8_t sumGroups;          /* the global rack: group 2 added to group 1 before the effects (mode 2: one chain) */
    int8_t lastLat[4];          /* what each output ring delayed by last block (a ring not delaying is skipped) */
    evkp_fxunit mod[2], rev[2];
    /* keeping every path in step: the dry sound for stereo mix 1 and 2 (g 0-3), and Out 1 and Out 2 (L, R) */
    evkp_fxalign dry[4], out[4];
    int16_t modMem[2][2 * EVKP_FX_MODLINE];
    int16_t revMem[2][EVKP_FX_POOL];
} evkp_fx;

/* sr: the output rate (up to 48 kHz for the memory above). Starts with the effects off. */
void evkp_fx_init(evkp_fx* fx, float sampleRate);
/* The 29 bytes of a voice's or a multi's effects (evkp_voice.fx, evkp_multi.fx); null: off. Between blocks. A unit
 * whose type changes, or every unit when the mode does, starts from silence (as Evenkeel's). */
void evkp_fx_set(evkp_fx* fx, const uint8_t* bytes29);
void evkp_fx_reset(evkp_fx* fx);
/* g: group 1 L, R, group 2 L, R (as evkp_render_groups writes them; read only). Writes Out 1 + Out 2. */
void evkp_fx_process(evkp_fx* fx, const float* const g[4], float* outL, float* outR, int n);
/* The effects' quality, a setting of the instrument's (not of a voice): Full is the SY77's effects as Evenkeel has them;
 * Light the same types for less of the chip (the reverbs' networks four lines and two diffusers instead of eight and
 * four, their half-band filters 15 taps instead of 31 (flat to 7.5 kHz), the reflections every other tap, the
 * symphonic two delay taps instead of four); Off: the sound goes through dry. Between blocks; a change starts the
 * effects from silence. */
enum { EVKP_FX_FULL, EVKP_FX_LIGHT, EVKP_FX_OFF };
void evkp_fx_quality(evkp_fx* fx, int quality);
/* For the bench: whether a reverb unit runs at half the rate now (0, 1). */
int evkp_fx_unit_half(const evkp_fx* fx, int revUnit);
/* How late the output is now (samples; 0 unless a reverb unit runs at half the rate). */
int evkp_fx_latency(const evkp_fx* fx);
/* What the effects as set cost a sample on the desktop computer the load model is scaled from (ns; evkp_effects_load
 * turns it into the FM-1's share): each unit in use, by its type, measured by tools/pocket_cost. */
float evkp_fx_ns(const evkp_fx* fx);

#ifdef __cplusplus
}
#endif
#endif
