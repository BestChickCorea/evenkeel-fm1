/* Evenkeel FM1 - the SY77 engine in plain C, for small devices (the M-VAVE FM-1) and the browser.
 *
 * A port of Evenkeel's engine (core/FmEngine.cpp, core/Modulation.cpp): FM elements (six operators, the SY77's
 * routing with registers, feedback paths, the accumulator and noise, its 16 operator waves, the EGs with hold and loop,
 * key and velocity scaling), sample elements (from the pocket wave ROM, core/PocketRom.h, decoded as they play), drum
 * sets, and per element: the pitch EG, the main and sub LFOs, both filters with their EGs, resonance, and the dynamic
 * pan, portamento, micro tuning, and sample elements playing the FM element ("waveform = FM"). Up to four elements a
 * note, as the SY77. Voice mode (one voice, every MIDI channel) or multi mode (16 parts, one a channel, sharing the
 * 16 + 16 element voices, each with its volume, pan, tuning and note shift, as the SY77's multis). Left out: the mod matrix and sequencer locks (Evenkeel's additions), the wave ROM's unison copies,
 * and (until step 5) the voice's own effects.
 *
 * C11, single-precision float (the FM-1's chip has an FPU), no library calls and no allocation: the caller owns the
 * evkp_synth (about 60 KB) and the ROM. One render call fills a block; everything else is control.
 */
#ifndef EVKP_H
#define EVKP_H
#include <stdint.h>
#include "evkp_models.h"
/* EVKP_HOT: on the render's per-sample functions; a platform can put them in fast memory (the FM-1: RAM) */
/* Where the time goes, on the device: the build sets EVKP_PROF to a free-running counter's address, and the engine adds
 * each part's time to evkp_prof[] (the firmware reads and clears it). Elsewhere it costs nothing. */
enum { EVKP_P_FM, EVKP_P_WM, EVKP_P_CYC, EVKP_P_MODEL, EVKP_P_FXMOD, EVKP_P_FXREV, EVKP_P_FX, EVKP_P_KEYS, EVKP_P_FDN, EVKP_P_N };
#ifdef EVKP_PROF
extern volatile uint32_t evkp_prof[EVKP_P_N];
/* (0.9.10) inside the whole-number FM element (renderFmInt): 0 its setup each block, 1 the control steps (control,
   the operators' steps, the noise and wave inputs), 2 the operators' EGs (stepEgN, opAmp), 3 the operators' loops
   (opRunInt), 4 the sum (acc), 5 the output (to float, the filters and the pan). One set a core, each written only
   by its own core and never cleared (0.9.11: in 0.9.10 both cores added into one set, which the firmware cleared,
   and it read three times the FM elements' whole time): the reader takes the difference from its last look. */
enum { EVKP_PF_SETUP, EVKP_PF_CTRL, EVKP_PF_EG, EVKP_PF_OPS, EVKP_PF_SUM, EVKP_PF_OUT, EVKP_PF_N };
extern volatile uint32_t evkp_prof_fm[2][EVKP_PF_N];
#define EVKP_PNOW() (*(volatile uint32_t*)(EVKP_PROF))
#define EVKP_P0(v) const uint32_t v = EVKP_PNOW()
#define EVKP_P1(k, v) (evkp_prof[k] += EVKP_PNOW() - (v))
#else
#define EVKP_P0(v) (void)0
#define EVKP_P1(k, v) (void)0
#endif
#if EVKP_REP                    /* (0.9.4, the FM-1) the hardware-loop versions, checked at the start */
extern int evkp_rep_on;
#define EVKP_REP_SCRATCH (120 * 4)
int evkp_rep_check(void* scratch, uint32_t (*tick)(void), uint32_t* cycC, uint32_t* cycRep);
#endif
#ifndef EVKP_HOT
#define EVKP_HOT
#endif
#ifdef __cplusplus
extern "C" {
#endif

/* ---- voice data: the SY77's own parameters, as Evenkeel decodes them (core/VoiceFileDisk.h), in bytes ---- */
typedef struct {
    int8_t R[4], RR[2], L[4], RL[2], L0, SLP, HT, RS, FAMS, VSON;
    int8_t src0, src1, dst, oac0, oac1, shift0, shift1, cor, pwave, fmlpms, pes, fpm, koe, phase, fpd, tl;
    uint8_t bp[4];
    int8_t egos[4];
    int8_t rvsw, fpc, fpf, wmEg;
} evkp_op;                                          /* 46 bytes */

typedef struct {
    int8_t mode, cutoff, control, rateScale;        /* mode 0 thru, 1 low-pass, 2 high-pass; control 0 EG, 1 LFO, 2 EG+velocity */
    int8_t R[4], RR[2], L[5], RL[2];
    uint8_t bp[4];
    int8_t os[4], pad;
} evkp_filter;                                      /* 28 bytes */

enum { EVKP_FM = 0, EVKP_WM = 1 };
typedef struct {
    int8_t type, level, detune, noteShift;
    uint8_t noteLo, noteHi, velLo, velHi;
    int8_t out;                                     /* bit 0 group 1, bit 1 group 2 (the pocket mixes both) */
    int8_t algNum;
    /* pitch EG, LFOs, filters (an WM element's own, in the same places) */
    int8_t pegR[3], pegRR, pegL[4], pegRL, pegRange, pegRateScale, pegVelSw;
    int8_t lfoSpeed, lfoDelay, lfoPmd, lfoAmd, lfoFmd, lfoWave, lfoPhase;
    int8_t subWave, subSpeed, subMode, subTime, subPmd;
    int8_t resonance, filterVelSens, filterLfoSens, pad0;
    evkp_filter filter[2];
    /* dynamic pan */
    int8_t panSource, panDepth, panHold, panLoop;
    int8_t panR[4], panRR[2], panL[5], panRL[2], pad1;
    /* a sample element: its wave and pitch (its amplitude EG is ops[0], made by the converter) */
    int8_t wmSource, wmFixedPitch, wmFixedNote, wmFine, wmAms;   /* wmSource 0 preset, 1 card, 2 the FM element, 3 single cycle, 4 model */
    uint8_t wmWave;                                /* 0-based within its source */
    /* a model engine's settings of the element's own, in place of its wave entry's (modelOwn 1); see evkp_models.h */
    uint8_t modelOwn, modelType, modelSet[12];
    /* character (a sample element): drive 0-127 (0 off), crush 0-7 (off, 12 10 8 6 5 4 3 bits), and what an FM
       operator hears of it (tap: 0 the raw wave, 1 after the drive and crush, 2 after the filters too) */
    uint8_t drive, crush, tap;
    int8_t microTuning, pad2;
    evkp_op ops[6];                                 /* ops[0] = OP6 ... ops[5] = OP1 (processing order) */
} evkp_element;

typedef struct {
    int8_t source;                                  /* 0 preset waves, 1 card (the drum waves) */
    uint8_t wave;
    int8_t level, fine, noteShift, pan;
    uint8_t flags;                                  /* bit 0 group 1, bit 1 group 2, bit 2 alternate (the choke group) */
    int8_t pad;
} evkp_drumkey;

enum { EVKP_DRUMKEYS = 61, EVKP_MAX_ELEMENTS = 4, EVKP_FX_BYTES = 29 };
/* (0.9.27) the mod matrix (an Evenkeel addition, as desktop Evenkeel's, smaller): 4 routes from a source to a
 * destination, 2 tempo LFOs and 2 step lanes on the beat (PLAY's tempo, or MIDI clock). Kept in the voice's record
 * (evkp_vf.h: evkp_mx_*). Sources: EVKP_MXS_*; destinations: EVKP_MXD_* (desktop Evenkeel's numbers, 0-9) */
enum { EVKP_MXS_NONE, EVKP_MXS_LFO, EVKP_MXS_SUB, EVKP_MXS_PEG, EVKP_MXS_FEG, EVKP_MXS_VEL, EVKP_MXS_KEY, EVKP_MXS_WHEEL,
       EVKP_MXS_WHEEL2, EVKP_MXS_AFTER, EVKP_MXS_BREATH, EVKP_MXS_FOOT, EVKP_MXS_EXPR, EVKP_MXS_BEND, EVKP_MXS_RANDOM,
       EVKP_MXS_TLFO1, EVKP_MXS_TLFO2, EVKP_MXS_LANEA, EVKP_MXS_LANEB, EVKP_MXS_N };
enum { EVKP_MXD_OFF, EVKP_MXD_PITCH, EVKP_MXD_OPLEVEL, EVKP_MXD_CUTOFF, EVKP_MXD_RESO, EVKP_MXD_LEVEL, EVKP_MXD_PAN,
       EVKP_MXD_LFOSPEED, EVKP_MXD_VIBRATO, EVKP_MXD_TREMOLO, EVKP_MXD_N };
enum { EVKP_MX_ROUTES = 4, EVKP_MX_STEPS = 16, EVKP_MX_DIVS = 14 };
typedef struct { uint8_t src, dest, curve, smooth, el, op; int8_t amount, pad; } evkp_mxroute;   /* el 0 every element, 1-4; op 0 every operator, 1-6 */
typedef struct { uint8_t div, shape, retrig, pad; } evkp_mxlfo;                                  /* shape: sine, triangle, saw up, saw down, square, sample and hold */
typedef struct { uint8_t len, div, glide, pad; int8_t step[EVKP_MX_STEPS]; } evkp_mxlane;        /* steps -100..100 */
typedef struct { uint8_t on, pad[3]; evkp_mxroute r[EVKP_MX_ROUTES]; evkp_mxlfo lfo[2]; evkp_mxlane lane[2]; } evkp_matrix;
typedef struct {
    char name[12];                                  /* 10 characters and a terminator */
    int8_t isDrumSet, mono, volume, numElements;
    int8_t bendRange, aftertouchBend, randomPitch, volumeLowLimit;
    uint8_t pitchModAssign, pitchModDepth, ampModAssign, ampModDepth, filterModAssign, filterModDepth;
    uint8_t cutoffAssign, cutoffDepth, egBiasAssign, egBiasDepth, panLfoAssign, panLfoDepth, panBiasAssign, panBiasDepth;
    uint8_t volumeAssign;
    uint8_t portamentoTime;                     /* 0 off .. 127 */
    int8_t portamentoMode;                      /* mono voices: 0 only when playing legato (fingered), 1 always */
    int8_t hasMicro;                            /* micro[] holds the voice's micro tuning */
    evkp_element elements[EVKP_MAX_ELEMENTS];
    evkp_drumkey keys[EVKP_DRUMKEYS];
    /* micro tuning: each note's pitch, as tenths of a cent away from equal temperament (for the elements whose micro
       tuning switch is on: evkp_element.microTuning) */
    int16_t micro[128];
    /* the voice's effects: the SY77's 29 bytes as stored (mode, Mod 1, Mod 2, Rev 1, Rev 2, stereo mix 1 and 2; see
       evkp_fx.h) */
    uint8_t fx[EVKP_FX_BYTES], pad3[3];
    evkp_matrix mx;                                 /* (0.9.27) the mod matrix (mx.on 0: none, nothing of it runs) */
} evkp_voice;

/* ---- the synth ---- */
/* The SY77's polyphony: 16 FM element voices and 16 sample element voices, shared by every note. A note takes one
 * of each kind for each of its elements; when there aren't enough, the oldest notes give theirs up (released ones
 * first), fading out over EVKP_STEAL_FADE samples in a few spare slots so the steal doesn't click. */
/* A multi, as stored: what each of the 16 parts plays and how. voice: an index into the bank the multi came with
 * (0xFFFF: the part is off). volume 0-127; pan 0 = the voice's own, 1-63 = -31..+31; tune in 1.171875-cent steps;
 * noteShift in semitones; outputs: bit 0 output group 1, bit 1 group 2 (0: the part is silent); fx: the multi's effects
 * (the 29 bytes, as a voice's). 172 bytes. */
typedef struct { uint16_t voice; uint8_t volume, pan; int8_t tune, noteShift; uint8_t outputs, pad; } evkp_multipart;
typedef struct { char name[12]; evkp_multipart parts[16]; uint8_t fx[EVKP_FX_BYTES], pad[3]; } evkp_multi;

enum {
    EVKP_FM_VOICES = 16, EVKP_WM_VOICES = 16, EVKP_SPARE = 4,
    EVKP_FM_SLOTS = EVKP_FM_VOICES + EVKP_SPARE, EVKP_WM_SLOTS = EVKP_WM_VOICES + EVKP_SPARE,
    EVKP_SLOTS = EVKP_FM_SLOTS + EVKP_WM_SLOTS,
    EVKP_MAX_NOTES = EVKP_SLOTS, EVKP_CHUNK = 32, EVKP_STEAL_FADE = 64,
    EVKP_CYC_SLOTS = 4, EVKP_CYC_N = 512, EVKP_CYC_LEVELS = 7, EVKP_CYC_LEN = 1024   /* 512 + 256 + ... + 8 */
};

/* Work done, counted as it renders, for the load model (evkp_load). */
typedef struct {
    uint32_t samples;           /* output samples rendered */
    uint32_t fmElementSamples;  /* FM elements x samples */
    uint32_t operatorSamples;   /* operators actually computed x samples (silent ones are skipped) */
    uint32_t sampleElementSamples;
    uint32_t filterSamples;     /* filters actually run x samples (open ones are skipped) */
    uint32_t steals;            /* held notes cut short to make room */
    uint32_t tailsCut;          /* let-go notes whose tails were cut short to make room */
} evkp_stats;

typedef struct {
    const evkp_op* o;
    uint32_t phase, inc, baseInc;
    float lv, target, up, dn, outAmp, g0, g1, rsd, am, rvd, cor;
    float aNow;                 /* its amplitude at the end of the last run (FM: ramped across each run) */
    float kl[4], rl[2];
    int32_t hold;
    int8_t stage;
    const int16_t* wave;
} evkp_opstate;

typedef struct {                                    /* the multi-segment EG (pitch, filters, pan) */
    float lv, target, speed, speedScale, rsd;
    int8_t law, loopSeg, seg, numKeyOn, numRel, released, done;
    int8_t rates[6], levels[6], rRates[2], rLevels[2];
} evkp_seg;

typedef struct {
    int8_t wave, decay;
    float phase, inc, delayLeft, fadeLen, fade, held;
    uint32_t rng;
} evkp_lfo;

typedef struct { float ic1, ic2, a1, a2, a3, k; } evkp_svf;

typedef struct {                                    /* a sample being decoded as it plays */
    const uint8_t* data;
    uint32_t samples, loopStart, next, base;
    int32_t pred, loopPred;
    int8_t index, loopIndex, looped, ended;
    float hist[4], frac, gain;
    float swellG, swellG0, swellMul;                /* a cut attack's level curve, from the loop's start on */
    uint32_t swellLeft;
    /* played well above its rate (more than one stored sample a output sample): a low-pass on the stored samples
       at the output's top, so what lies above it doesn't fold back down (two sections: b0, a1, a2 each; state) */
    int8_t aaOn;
    float aaC[6], aaZ[4];
    /* an attack and cycles wave (flag 2): after the recorded attack, K single cycles of N samples (8 bits), passed
       through in T seconds and then held, read at the wave's period */
    const int8_t* cyc;
    int16_t cycK, cycN;
    float cycPhase, cycInc, cycPos, cycPosInc, cycGain;
} evkp_stream;

typedef struct {
    const evkp_element* d;
    evkp_opstate ops[6];
    float reg[4], fb[4], level;
    /* modulation */
    evkp_lfo lfo, sub;
    evkp_seg peg, feg[2], pan;
    evkp_svf svf[2];
    int8_t fActive[2], highpass1, wm;
    float keyScaleOff[2], egDepth[2], velShift, pegScaleOct, k, keyOnCutoff, randCents;
    float resRatio, resGain, fGain[2];
    float pitchRatio[6], amGain[6];
    int32_t ctrl, startDelay, panHold;
    float panSrc, gL, gR, dL, dR, lastLfo;
    int note, velocity;
    /* a sample element or drum key */
    union {
        evkp_stream st;                         /* a sample element's wave */
        /* (0.9.12) an FM element's inputs as renderFmInt reads them, worked out once (the element's note, the voice
           as edited: gen is the synth's voiceGen + 1 they were made for, 0 none): each a kind (0 nothing, 1 an
           operator's output this sample, 2 its output a sample ago, 3 the sample elements, 4 the sum, 5 noise) in
           the high bits and the operator in the low 3; fbw[k]: the last operator writing register k, -1 none) */
        struct { int32_t Gi[6][2]; uint8_t src[6][2]; int8_t accOn[6], A0[6], A1[6], usesWm, noisy, fbw[4]; uint32_t gen; } fmc;
    };
    float sBase, sRatio, amGainWm, drumFade, drumFadeMul;
    int8_t cycSlot2;            /* Morph: the second single cycle's slot (-1: none) */
    float mPos, mStep, mBase, mSweep, mSweepInc, mSweepAmt, mLfoPh, mLfoInc, mLfoDepth;   /* Morph: A to B, and its moves */
    float wmA, wmDa, wmEnd;     /* a sample element's amplitude, ramped over runs of up to 16 samples (wmEnd < 0: start) */
    int16_t wmRun;
    int8_t amsNeg, hasWave;
    int8_t xm;                                 /* a sample element playing the FM element ("waveform = FM") */
    int8_t model;                               /* its wave is a model engine (s->models[slot - EVKP_FM_SLOTS]) */
    int8_t cycSlot;                             /* a single cycle played from the cache (s->cyc[cycSlot]); -1 none */
    int8_t cycLevel;                            /* which of its copies: 512 >> cycLevel samples a cycle */
    float cycPhase, cycStep;                    /* where in that copy, and how far a sample */
    int8_t tap;                                 /* character: what the FM element hears (0 raw, 1 + drive/crush, 2 + filters) */
    float driveG, driveNorm, crushQ, crushInv;  /* the drive's gain and level match; the crush's steps (0: off) */
    float portaCents, portaDecay;               /* portamento: cents still to glide, and how that shrinks a control step */
    /* (0.9.27) the mod matrix: each route's smoothed value, the note's random value, the beat it started on, and what
       the routes make of the element's level (a gain), pan and main LFO speed */
    float mxSm[EVKP_MX_ROUTES], mxRand, mxLevel, mxPan, mxRate;
    uint32_t mxStartW; float mxStartF;           /* the beat it started on: whole beats, and the fraction */
    int8_t mxInit;
    /* the pool, and the savings */
    int8_t inUse, fBypass[2];
    float fLastIn[2];
    int8_t part;                                /* the part (multi) it plays for */
    int8_t dest;                                /* output groups: 1 group 1, 2 group 2, 3 both */
} evkp_elemstate;

typedef struct {
    int8_t active, released, sustained, drum, alternate, drumLoops, stealing;
    int8_t core;                                /* which core renders it (evkp_split_assign; 0 when not split) */
    int8_t numElems, elem[EVKP_MAX_ELEMENTS];   /* indices into evkp_synth.elems */
    int16_t fadeLeft;
    int note;
    int8_t part;
    uint32_t started;
    int32_t drumLeft;
    float wmOut[EVKP_CHUNK], fmOut[EVKP_CHUNK], xmLast;
} evkp_note;

/* A part: its voice, controllers and the multi's settings for it (voice mode uses part 0 alone, plainly). */
typedef struct {
    const evkp_voice* voice;
    int8_t sustain, portamentoOn, on;
    int lastPitch;                              /* the last note played, where the next one glides from */
    uint8_t cc[128], ccSeen[16];                /* controllers 0-127, and which have been moved (a bit each) */
    float pressure, bend, volume, channelVolume, expression;
    /* controller results */
    float bendCents, pmdAdd, amdAdd, fmdAdd, cutoffAdd, egBias, panLfo, panBias;
    /* the multi's settings: output gain, tuning (cents), note shift, static pan (-1..1; > 1: the voice's own) */
    float gain, tuneCents, staticPan;
    int noteShift;
    int8_t groups;                              /* the multi's output groups for it (bits 0 and 1), in place of each element's own */
} evkp_part;
enum { EVKP_PARTS = 16 };

typedef struct evkp_synth_ {
    float sr;
    int8_t multi;                               /* 0: voice mode (part 0 plays every channel) */
    evkp_part parts[EVKP_PARTS];
    const uint8_t* rom;
    uint32_t romBytes;
    const uint8_t* romTail;                     /* the ROM's sample data from romSplit on (the device: in another flash region) */
    uint32_t romSplit;
    /* (0.9.19) a swapped wave ROM: an EKPR of its own (table and data); an entry's offset with bit 31 set is data in
       the built-in ROM (rom + offset), else in the swapped one. 0: the built-in ROM plays */
    const uint8_t* romSwap;
    uint32_t romSwapBytes;
    int limitFm, limitWm;                      /* 1..16 each; the SY77's are 16 and 16 */
    int8_t savings;                             /* skip silent operators, open filters, faded tails (default on) */
    int8_t fmBlock;                             /* FM elements an operator at a time where the wiring allows (default on) */
    evkp_note notes[EVKP_MAX_NOTES];
    evkp_elemstate elems[EVKP_SLOTS];           /* 0..EVKP_FM_SLOTS-1 FM, the rest sample elements */
    evkp_stats stats;
    uint32_t counter, rng;
    float dcX[4], dcY[4], dcR;
    uint32_t clock;                             /* samples rendered (the tonewheels keep their phase by it) */
    /* (0.9.27) the beat the mod matrix's tempo LFOs and step lanes follow: beats (quarter notes) since the start, and
       how many a second (PLAY's tempo, or MIDI clock's: evkp_set_tempo, evkp_set_beat) */
    uint32_t beatW; float beatF;                /* (0.9.28: whole beats and a fraction, not a double: none in the audio path) */
    float bps;
    float mxMv[EVKP_PARTS][4];                  /* each part's tempo LFOs and lanes this chunk (mxMvAt: the clock + 1 they're for) */
    uint32_t mxMvAt[EVKP_PARTS];
    float mxCoef[16];                           /* each smoothing time's step, a control step (evkp_init) */
    uint32_t voiceGen;                          /* (0.9.12) bumped when a voice is edited under its notes (fmc) */
    evkp_model models[EVKP_WM_SLOTS];          /* the model engines' states, one a sample element slot */
    /* the single cycles (wave source 3) being played, decoded once: each a 512-sample cycle and its copies at half,
       a quarter ... of the length (band-limited by a half-band filter), so a note reads the copy whose partials all
       fit under the output's top, one sample a sample, at any pitch (EVKP_CYC_SLOTS waves at a time; more: the slow
       way, decoding and filtering the ROM's 512 samples as they pass) */
    int16_t cyc[EVKP_CYC_SLOTS][EVKP_CYC_LEN];
    int16_t cycWave[EVKP_CYC_SLOTS];            /* the wave number in each slot (0: empty) */
    uint32_t cycUsed[EVKP_CYC_SLOTS];           /* when each was last asked for */
    float noteBuf[3][2][EVKP_CHUNK];            /* a note's sound by where it goes: group 1, group 2, both */
    float bus[3][2][EVKP_CHUNK];                /* all notes' sound, the same way */
    float noteBuf1[3][2][EVKP_CHUNK], bus1[3][2][EVKP_CHUNK];   /* the same for the second core's notes */
    /* the render the arpeggiator and sequencer call for each stretch between their notes (0: evkp_render_groups);
       a platform with two cores puts its own here, which splits the notes between them */
    void (*render)(struct evkp_synth_* s, float* const g[4], int n);
} evkp_synth;

/* sr: the output rate. rom: the pocket wave ROM ("EKPR"), kept alive by the caller (null: sample elements are silent). */
void evkp_init(evkp_synth* s, float sr, const uint8_t* rom, uint32_t romBytes);
/* The ROM in two parts (the device keeps them in two flash regions): sample data at offsets from split on is at
 * tail + (offset - split); tail 0: those waves are missing (silent) until it comes. No wave crosses the split. */
void evkp_set_rom_tail(evkp_synth* s, const uint8_t* tail, uint32_t split);
void evkp_set_rom_swap(evkp_synth* s, const uint8_t* swap, uint32_t bytes);   /* (0.9.19) 0: back to the built-in ROM */
void evkp_set_voice(evkp_synth* s, const evkp_voice* v);     /* voice mode with this voice (kept alive by the caller) */
/* Multi mode: 16 parts, part n on MIDI channel n (0-15), sharing the element voices. voices: the bank the multi's
 * voice numbers point into (count of them); kept alive by the caller. Stops all notes. */
void evkp_set_multi(evkp_synth* s, const evkp_multi* m, const evkp_voice* voices, int count);
/* One part's voice (null: silent) and settings, as evkp_multipart has them. */
void evkp_part_voice(evkp_synth* s, int part, const evkp_voice* v);
void evkp_part_settings(evkp_synth* s, int part, int volume, int pan, int tune, int noteShift, int outputs);
/* Element voices the device can afford (the SY77's 16 and 16 at most). */
void evkp_set_limits(evkp_synth* s, int fmVoices, int sampleVoices);
/* the processor fell behind: two element voices of each kind fewer (at least two), the notes over them faded out */
void evkp_overload(evkp_synth* s);
void evkp_set_savings(evkp_synth* s, int on);
/* MIDI by channel (0-15): in voice mode every channel plays the voice; in multi mode, the channel's part. */
void evkp_midi_note_on(evkp_synth* s, int channel, int note, int velocity);
void evkp_midi_note_off(evkp_synth* s, int channel, int note);
void evkp_midi_controller(evkp_synth* s, int channel, int number, int value);   /* 1 mod wheel, 7 volume, 11 expression (multi), 64 sustain, 65 portamento, 120/123 all off, 121 reset */
void evkp_midi_pitch_bend(evkp_synth* s, int channel, int value14);             /* 0..16383, centre 8192 */
void evkp_midi_pressure(evkp_synth* s, int channel, int value);
/* the same on channel 1 */
void evkp_note_on(evkp_synth* s, int note, int velocity);
void evkp_note_off(evkp_synth* s, int note);
void evkp_controller(evkp_synth* s, int number, int value);
void evkp_pitch_bend(evkp_synth* s, int value14);
void evkp_pressure(evkp_synth* s, int value);
void evkp_all_off(evkp_synth* s);
/* Writes n samples (any n) to left and right: every element that is heard, once (both output groups mixed). */
void evkp_render(evkp_synth* s, float* left, float* right, int n);
/* The same as the SY77's two output groups, for the effects: g[0] group 1 left, g[1] right, g[2] group 2 left, g[3]
 * right (an element sent to both groups is in both). Use one or the other render, not both. */
void evkp_render_groups(evkp_synth* s, float* const g[4], int n);
/* The same in two parts, for two cores: each core renders the notes evkp_split_assign gave it (core 0 or 1; -1: all)
 * into its own g (written, not added to), at the same time, then evkp_render_groups_finish on the sum (core 0). No
 * note-on or -off between the two. Core 0's part also moves the clock. */
void evkp_render_groups_core(evkp_synth* s, float* const g[4], int n, int core);
void evkp_render_groups_finish(evkp_synth* s, float* const g[4], int n);
/* Gives the second core notes worth up to `share` (an FM element 2, any other 1), the first core the rest, in the
 * order they sit; returns what all the notes sounding are worth. */
int evkp_split_assign(evkp_synth* s, int share);
/* For the meters: element voices sounding now (stolen ones still fading included), and each operator's EG level
 * (0..1) of the newest note's first element. */
int evkp_active_elements(const evkp_synth* s, int* fm, int* sampled);
void evkp_meter(const evkp_synth* s, float out[6]);
/* The work counted since the last call (and zeroes it). */
void evkp_take_stats(evkp_synth* s, evkp_stats* out);
/* The load model: the share of the FM-1's chip (both cores, 1 = all of it) that this much work takes in real time.
 * An estimate: the per-unit costs were measured on a desktop computer and scaled by one factor, set so that one FM
 * element voice costs what the FM-1's own DX7 engine is reported to spend on one note (about 5%). To be calibrated
 * on the device. */
float evkp_load(const evkp_stats* st, float sampleRate);
float evkp_effects_load(float effectNsPerSample);      /* the same for an effect's measured desktop cost */
/* (0.9.27) the beat: its tempo (beats a minute) and, from MIDI clock, where it is (beats since the start) */
void evkp_set_tempo(evkp_synth* s, float bpm);
void evkp_set_beat(evkp_synth* s, uint32_t whole, float frac);
void evkp_beat_add(evkp_synth* s, float beats);   /* (forward or back, up to a beat or so) */
/* For the panel: a setting in its units (LFO speed in Hz, delays in seconds, a filter's cutoff in Hz), and the wave
 * ROM's first entry for a wave number (24 bytes: number - 1, flags (4: a model engine), rate, root, gain, model type,
 * its twelve settings), or 0 */
float evkp_info_lfo_hz(int speed);
float evkp_info_sublfo_hz(int speed);
float evkp_info_lfo_delay(int d);
float evkp_info_sub_time(int d);
float evkp_info_cutoff(int v, int highPass);
const uint8_t* evkp_info_rom_entry(const uint8_t* rom, uint32_t romBytes, int number);

#ifdef __cplusplus
}
#endif
#endif
