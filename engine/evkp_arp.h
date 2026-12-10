/* Evenkeel FM1 - the arpeggiator. Not on the SY77: an addition, set per performance rather than stored in a voice.
 * It sits in front of the synth: notes go to evkp_arp_note_on/off instead of evkp_note_on/off, and rendering goes
 * through evkp_arp_render, which plays each step on its sample (it splits the block where a step falls).
 * With the mode off it passes notes straight through, or with latch on holds them (0.9.13: HOLD, the arpeggiator's
 * modes no longer offered on the FM-1): the notes sound on after the keys are let go, until a new chord replaces them
 * or hold is switched off. Plain C, no allocation: it fits the device as is. */
#ifndef EVKP_ARP_H
#define EVKP_ARP_H
#include "evkp.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { EVKP_ARP_OFF, EVKP_ARP_UP, EVKP_ARP_DOWN, EVKP_ARP_UPDOWN, EVKP_ARP_PLAYED, EVKP_ARP_RANDOM, EVKP_ARP_MODES };
/* the step length, as a note value of the tempo */
enum { EVKP_ARP_4, EVKP_ARP_8, EVKP_ARP_8T, EVKP_ARP_16, EVKP_ARP_16T, EVKP_ARP_32, EVKP_ARP_RATES };
enum { EVKP_ARP_HELD = 16 };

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
    double untilStep, untilOff;          /* samples */
    uint32_t rng;
} evkp_arp;

void evkp_arp_init(evkp_arp* a, float sampleRate);
void evkp_arp_set(evkp_arp* a, evkp_synth* s, int mode, int rate, int octaves, float bpm, float gate, int latch);
void evkp_arp_note_on(evkp_arp* a, evkp_synth* s, int note, int vel);
void evkp_arp_note_off(evkp_arp* a, evkp_synth* s, int note);
/* plays what is due now, and says how many samples to render before asking again (at most max) */
int evkp_arp_run(evkp_arp* a, evkp_synth* s, int max);
/* evkp_render with the steps on their samples */
void evkp_arp_render(evkp_arp* a, evkp_synth* s, float* L, float* R, int numSamples);
/* the same into the two output groups (evkp_render_groups), for the effects */
void evkp_arp_render_groups(evkp_arp* a, evkp_synth* s, float* const g[4], int numSamples);
void evkp_arp_stop(evkp_arp* a, evkp_synth* s);                  /* lets go of everything (latch too) */

#ifdef __cplusplus
}
#endif
#endif
