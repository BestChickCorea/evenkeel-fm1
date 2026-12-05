/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the model engines: small synths that stand where a sampled wave would, in a sample element. Each is a
 * wave of the wave list (a ROM entry with flag 4: its type and twelve settings, no samples), so a voice picks one as
 * it picks a wave, and the element's EG, filters, LFOs, pan and "waveform = FM" all work on it as on a wave. An
 * element may carry settings of its own in place of the entry's (evkp_element.model).
 *
 *   0 Pluck      a plucked string (Karplus-Strong: a delay line, a loss filter, a fractional-delay allpass)
 *   1 Tonewheel  a tonewheel organ: nine drawbars of phase-locked wheels, foldback, leakage, key click, percussion;
 *                or (settings[11] bit 6) pipes: flue ranks with their harmonics, a slower speech and a chiff
 *   2 Modal      a struck body: ten resonant modes in one of eight families of ratios, and the strike's noise
 *   3 Scanned    a string of 32 masses set moving by a hammer, read as a wavetable at the note's pitch
 *   4 Formant    a sung vowel: a glottal pulse through five formant resonators (FOF's table of vowels)
 *   5 Analog     two band-limited oscillators (saw, square, pulse, triangle, three-saw stack), hard sync, a sub
 *                oscillator an octave down, noise, pulse-width modulation and drift (0.9.0)
 *   6 Morph      a blend of two of the 32 single cycles, swept over time and by an LFO (played by evkp.c from the
 *                single cycles' RAM copies, not here) (0.9.0)
 *   7 Drum       a synthesized drum: kick, snare, tom, closed and open hat, clap, rim, cowbell (0.9.0)
 *
 * Settings (bytes of the wave entry, 7-18, or the element's own), as the panel shows them; x/255 a share:
 *   Pluck:     0 brightness, 1 damping, 2 pick point (100%: mid-string), 3-4 decay (ms, little-endian),
 *              5 buzz, 6 buzz from
 *   Tonewheel: 0-4 the nine drawbars 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1', two a byte (0-8, the first in the
 *              low four bits); 5 bits 0-1 percussion (1 second, 2 third), 2 fast decay, 3 soft, 4 pipes (ranks);
 *              6 key click (pipes: chiff), 7 leakage
 *   Modal:     0 object (marimba bar, free bar, bell, glass, tine, drum head, plate, string), 1 hardness,
 *              2 decay (50 ms steps), 3 high damping, 4 stretch (128 none), 5 strike point, 6 strike noise
 *   Scanned:   0 start shape (pluck, hammer, sine, saw, square, noise), 1 tension, 2 centring, 3 damping,
 *              4 hammer width, 5 scan path (round, skip 3, skip 5, skip 7), 6 motion
 *   Formant:   0 vowel (a e i o u at 0 64 128 191 255), 1 voice (bass, tenor, alto, soprano), 2 breath,
 *              3 width (128 as sung), 4 formant shift (128 none), 5 brightness
 *   Analog:    0 wave (saw, square, pulse, triangle, saw stack), 1 pulse width (stack: spread), 2 PWM depth, 3 PWM
 *              rate, 4 oscillator 2 level, 5 its detune (to 50 cents), 6 its interval (unison, fifth, octave, octave
 *              down, two octaves), 7 sync (oscillator 2 synced to 1, at 1 to 4 times its pitch), 8 sub, 9 noise,
 *              10 drift
 *   Morph:     0 wave A, 1 wave B (single cycles 0-31), 2 position (0 A, 255 B), 3 sweep (128 none: how far the
 *              position travels, down or up), 4 sweep time (50 ms steps), 5 LFO depth, 6 LFO rate, 7 velocity (to B)
 *   Drum:      0 drum (kick, snare, tom, closed hat, open hat, clap, rim, cowbell), 1 tune (128: the drum's own
 *              pitch, an octave either way), 2 decay, 3 tone, 4 snap, 5 pitch sweep, 6 key follow, 7 noise
 * These are the lost 0.9 build's (its panel showed them so; recovered 3 Dec 2026), so its wave ROM's model waves
 * (157-188, and 23 25 35 45) read the same here. */
#ifndef EVKP_MODELS_H
#define EVKP_MODELS_H
#include <stdint.h>
#ifndef EVKP_HOT                 /* (evkp.h: the render's per-sample functions, in fast memory where a platform has it) */
#define EVKP_HOT
#endif

enum { EVKP_MODEL_PLUCK, EVKP_MODEL_TONEWHEEL, EVKP_MODEL_MODAL, EVKP_MODEL_SCAN, EVKP_MODEL_FORMANT, EVKP_MODEL_ANALOG,
       EVKP_MODEL_MORPH, EVKP_MODEL_DRUM, EVKP_MODEL_TYPES };
enum { EVKP_KS_LEN = 256, EVKP_MODES = 10, EVKP_SCAN_N = 32 };

typedef struct {
    int16_t buf[EVKP_KS_LEN];                        /* the string, at sr / div */
    float len, ap, apZ, lpZ, gain, damp, last, prev, frac, step, buzz, buzzFrom;
    int32_t w, n;
    int8_t div;
    float quiet;
} evkp_ks;
typedef struct {
    float ph[9], inc[9], amp[9], h3[9];             /* the wheels (pipes: the ranks) */
    float perc, percMul, percAmp, percInc, percPh;
    float click, clickMul, clickLp, speak, speakMul, chiff, chiffMul, chiffLp, chiffBp[2], chiffK;
    float leak;
    uint32_t rng;
    int8_t pipes, percHarm;
} evkp_tw;
typedef struct {
    float y1[EVKP_MODES], y2[EVKP_MODES], b1[EVKP_MODES], b2[EVKP_MODES], g[EVKP_MODES], r[EVKP_MODES], ratio[EVKP_MODES];
    float exc, excMul, bow, bowLp, quiet;
    uint32_t rng;
    int8_t n;
} evkp_modal;
typedef struct {
    float x[EVKP_SCAN_N], v[EVKP_SCAN_N], x0[EVKP_SCAN_N], xp[EVKP_SCAN_N];   /* x0 the shape now, xp a step before */
    float k, damp, center, phase, inc, norm, tick, tickStep;
    int8_t fixedEnds, stride;
} evkp_scan;
typedef struct {
    float z1[5], z2[5], b1[5], b2[5], g[5];
    float phase, inc, open, breath, jitter, lp;
    uint32_t rng;
} evkp_formant;

typedef struct {
    float p1, p2, ps, ss[3], inc1, inc2, base, ratio2, pw, pwmDepth, pwmPh, pwmInc, lvl2, sync, sub, noise, drift, driftV, spread;
    uint32_t rng;
    int16_t tick;
    int8_t wave;
} evkp_va;
typedef struct {
    float ph[6], inc[6], env, envMul, sw, swMul, f0, click, clickMul, noise, z1, z2, b1, b2, bg, hp, hpA, lp, clapT;
    uint32_t rng;
    int8_t kind, claps;
} evkp_drum;

typedef struct {
    uint8_t type, set[12];
    int8_t velocity;
    float sr, hz;                                   /* the rate, and the pitch it was last set to */
    union { evkp_ks ks; evkp_tw tw; evkp_modal md; evkp_scan sc; evkp_formant fo; evkp_va va; evkp_drum dr; } u;
} evkp_model;

/* clock: the synth's running sample count (the tonewheels' phases are taken from it, so notes sharing a wheel agree) */
void evkp_model_start(evkp_model* m, int type, const uint8_t set[12], float sr, float hz, int velocity, uint32_t clock);
void evkp_model_pitch(evkp_model* m, float hz);     /* a new pitch (bend, the pitch EG, LFO): at the control rate */
float evkp_model_next(evkp_model* m);               /* one sample, about -1..1 */
int evkp_model_silent(const evkp_model* m);         /* has it died away (the struck and plucked ones) */
const char* evkp_model_name(int type);
#endif
