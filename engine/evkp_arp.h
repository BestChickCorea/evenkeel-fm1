/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - what the keys play (0.9.25: the FM-1's PLAY). Not on the SY77: an addition, set per performance
 * rather than stored in a voice. It sits in front of the synth: notes go to evkp_arp_note_on/off instead of
 * evkp_note_on/off, and rendering goes through evkp_arp_render_groups. One of:
 *   pass    the keys straight through; with latch on (Hold) they sound on after they're let go, until a new chord
 *   arp     the arpeggiator: the held notes (each made a chord, if a chord is set) up, down, up-down, as played or at
 *           random, over 1-4 octaves
 *   turing  a Turing machine (after Music Thing Modular's): a loop of `length` bits, each step's outgoing bit turned
 *           over with a chance of `change` % (0 locked, the loop the same each time round), read as a note of the
 *           scale over `octaves` from the root (the lowest key held, else the last one pressed); the keys don't sound
 *   markov  the notes played are learned (which pitch class follows which) and it plays on in their manner: each
 *           step the next pitch class drawn from what followed the last one (`change` %: any note of the scale), the
 *           octave nearest the last note within `octaves` from the root; the keys sound and teach it
 *   chords  each key a chord (its type, or the scale's own chord on that degree)
 * The stepped ones (arp, turing, markov) step on the audio block's first sample (0.9.25: a block is never split,
 * which is what took the arpeggiator off in 0.9.13): up to one block late (2.9 ms), the steps' average spacing exact.
 * Plain C, no allocation: it fits the device as is. */
#ifndef EVKP_ARP_H
#define EVKP_ARP_H
#include "evkp.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { EVKP_ARP_OFF, EVKP_ARP_UP, EVKP_ARP_DOWN, EVKP_ARP_UPDOWN, EVKP_ARP_PLAYED, EVKP_ARP_RANDOM, EVKP_ARP_MODES };
/* the step length, as a note value of the tempo */
enum { EVKP_ARP_4, EVKP_ARP_8, EVKP_ARP_8T, EVKP_ARP_16, EVKP_ARP_16T, EVKP_ARP_32, EVKP_ARP_RATES };
enum { EVKP_ARP_HELD = 16, EVKP_ARP_CHORD = 6 };
/* (0.9.25) what plays the keys: evkp_arp_gen */
enum { EVKP_GEN_PASS, EVKP_GEN_ARP, EVKP_GEN_TURING, EVKP_GEN_MARKOV, EVKP_GEN_CHORDS, EVKP_GENS };
/* the chords (0 none): major, minor, 7, maj7, m7, sus2, sus4, power (1 5 8), octave, the scale's triad, its 7th chord */
enum { EVKP_CHORDS = 12, EVKP_CHORD_SCALE3 = 10, EVKP_CHORD_SCALE4 = 11 };
enum { EVKP_SCALES = 10 };   /* chromatic, major, minor, dorian, mixolydian, pentatonic major and minor, blues, harmonic minor, whole tone */

typedef struct evkp_arp {
    int8_t mode, rate, octaves, latch;  /* octaves 1-4; latch: keeps playing after the keys are let go, until a new chord */
    int8_t channel;                      /* the MIDI channel it plays on (multi mode: the part), 0-15 */
    float bpm, gate;                     /* 40-240; gate: how much of a step the note sounds, 0.05-1 */
    /* state */
    float sr;
    uint8_t held[EVKP_ARP_HELD], heldVel[EVKP_ARP_HELD];   /* in the order played */
    int8_t numHeld, keysDown;                               /* keysDown: keys physically held (for latch) */
    uint8_t heldCh[EVKP_ARP_HELD];                          /* (hold, the mode off: the channel each held note sounds on) */
    uint32_t down[4];                                       /* (the mode off: the notes whose keys are down, a bit each) */
    int16_t pos; int8_t dir;
    int playing;                         /* the note sounding, -1 none */
    int32_t untilStep, untilOff;         /* samples, in 256ths (0.9.28: no doubles in the audio path) */
    uint32_t rng;
    /* (0.9.25) */
    int8_t gen, chord, scale, key, change, length, root, playVel, last;
    uint16_t reg;                        /* the Turing machine's loop */
    uint8_t learned[12][12];             /* Markov: how often each pitch class followed each */
    int8_t prevPc;                       /* the last pitch class played on the keys (-1 none), for learning */
    uint8_t chordKey[EVKP_ARP_HELD], chordNotes[EVKP_ARP_HELD][EVKP_ARP_CHORD], numChords;   /* chords: what each key sounds */
} evkp_arp;

void evkp_arp_init(evkp_arp* a, float sampleRate);
void evkp_arp_set(evkp_arp* a, evkp_synth* s, int mode, int rate, int octaves, float bpm, float gate, int latch);
/* (0.9.25) what plays: EVKP_GEN_*, the chord (0 none, 1..), the scale and its key (0 C .. 11 B), change % (0-100), the
   Turing machine's length (2-16); evkp_arp_set's mode is the arpeggiator's order (EVKP_ARP_UP ..; OFF with pass) */
void evkp_arp_gen(evkp_arp* a, evkp_synth* s, int gen, int chord, int scale, int key, int change, int length);
void evkp_arp_note_on(evkp_arp* a, evkp_synth* s, int note, int vel);
void evkp_arp_note_off(evkp_arp* a, evkp_synth* s, int note);
/* the steps due started at the block's start, then the block whole (evkp_render_groups, or the synth's render hook) */
void evkp_arp_render_groups(evkp_arp* a, evkp_synth* s, float* const g[4], int numSamples);
void evkp_arp_stop(evkp_arp* a, evkp_synth* s);                  /* lets go of everything (latch too) */
void evkp_arp_forget(evkp_arp* a);                               /* Markov: what it learned, forgotten */
int evkp_arp_chord(int chord, int scale, int key, int note, uint8_t* out);   /* a chord's notes on a key -> how many */

#ifdef __cplusplus
}
#endif
#endif
