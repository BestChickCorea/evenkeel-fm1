/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the step sequencer. Sixteen patterns of up to 64 steps; a step holds up to four notes (a chord), a
 * velocity and a gate, or is a rest, or ties the step before it on. It plays the synth on the sample each step falls
 * on (the block is split there, as the arpeggiator does), with swing, and a click if asked for. Recording: step by
 * step with the sequencer stopped (the panel does that), or live while it plays, each note put on its nearest step.
 * Plain C, no allocation: the song (7.2 KB) is kept by the host (the device's flash, the emulator page's storage). */
#ifndef EVKP_SEQ_H
#define EVKP_SEQ_H
#include "evkp.h"
#include "evkp_arp.h"

enum { EVKP_SEQ_PATTERNS = 16, EVKP_SEQ_STEPS = 64, EVKP_SEQ_NOTES = 4, EVKP_SEQ_NONE = 0xFF, EVKP_SEQ_TIE = 1 };
typedef struct { uint8_t note[EVKP_SEQ_NOTES], vel, gate, flags; } evkp_step;   /* gate: % of the step, 5-100 */
typedef struct { uint8_t length, rate, swing, pad; evkp_step step[EVKP_SEQ_STEPS]; } evkp_pattern;  /* rate: EVKP_ARP_4..32; swing 50-75 % */
typedef struct { uint8_t magic[4]; evkp_pattern pat[EVKP_SEQ_PATTERNS]; } evkp_song;

typedef struct {
    evkp_song* song;
    float sr, bpm;
    int8_t playing, recording, pattern, replace, click;   /* click: 0 off, 1 while recording, 2 always */
    int8_t channel;                      /* the MIDI channel it plays (multi mode: the part) */
    int8_t request;                      /* from the panel, done at the next block: 1 start, 2 stop */
    int16_t pos;                         /* the step sounding (-1 before the first) */
    float untilStep, untilOff, dur;      /* samples to the next step, to the gate's end (< 0 none); this step's length */
    uint8_t sounding[EVKP_SEQ_NOTES];
    int8_t nSounding;
    uint32_t written[2];                 /* live recording: the steps written in this pass (replace) */
    float clickEnv, clickPh, clickInc;
    int8_t changed;                      /* the song changed (recorded): for the host to keep it */
} evkp_seq;

void evkp_seq_song_init(evkp_song* song);                       /* empty patterns, 16 steps of 1/16 */
int evkp_seq_song_valid(const evkp_song* song);
void evkp_seq_init(evkp_seq* q, evkp_song* song, float sampleRate);
void evkp_seq_play(evkp_seq* q, evkp_synth* s, int on);
void evkp_seq_set(evkp_seq* q, float bpm, int pattern, int click, int replace);
/* a note played live while recording: put on its nearest step (velocity 0: let go, ignored) */
void evkp_seq_record(evkp_seq* q, int note, int vel, int gate);
/* evkp_arp_render_groups with the steps that fall due started first (0.9.24: on the block's first sample) */
void evkp_seq_render_groups(evkp_seq* q, evkp_arp* a, evkp_synth* s, float* const g[4], int n);
float evkp_seq_step_beats(int rate);                             /* a step's length in beats */
#endif
