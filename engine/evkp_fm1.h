/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the instrument as one piece: the engine, the effects, the arpeggiator (its latch: HOLD) and the
 * panel, wired together. The device (firmware/main.c) and the emulator page (web/fm1_app.c) both run this, so what
 * the emulator does is what the FM-1 does. The platform gives it the memories, the ROM and a lock (the device masks
 * its audio interrupt while the panel changes what the audio plays), and calls it: the panel's controls and frames
 * from its main loop, MIDI in, and the audio from its audio interrupt. */
#ifndef EVKP_FM1_H
#define EVKP_FM1_H
#include "evkp.h"
#include "evkp_fx.h"
#include "evkp_arp.h"
#include "evkp_vf.h"
#include "evkp_ui.h"

enum { EVKP_FM1_BLOCK = 128 };

typedef struct {
    evkp_synth synth;
    evkp_fx fx;
    evkp_arp arp;
    evkp_voice voice, scratch;
    evkp_multi multi;
    evkp_voice partVoices[16];
    evkp_ui ui;
    evkp_ui_settings settings;
    float outL[EVKP_FM1_BLOCK], outR[EVKP_FM1_BLOCK], groups[4][EVKP_FM1_BLOCK];
    float gain, gainNow;
    float dynEnv, dynGain;      /* the output's compressor and limiter: the level it follows, the gain now */
    int fxBypass;               /* the platform is short of time: the effects are skipped (the sound goes through dry) */
    int fxAutoLight;            /* (0.9.7) Effects quality Auto, and the platform short of time: the effects at Light */
    int voiceOk, playingMulti;
    void (*lock)(int on);                /* 1: hold the audio off; 0: let it go (null: nothing to lock) */
    void (*noteOut)(int st, int d1, int d2);   /* (0.9.24) the panel's notes, as played, for the platform to send on (null: not) */
    int16_t scope[EVKP_SCOPE_N];         /* (0.9.17) the output for FLOW's live picture: every second sample (scopeAt: how many) */
    volatile uint32_t scopeAt;
    uint32_t scopePhase;
    /* (0.9.27) MIDI clock: the last beat's 24 ticks' times (ms), how many, where the next goes, the tempo they make
       (0: none coming), the ticks since Start, whether it runs, the last one's time */
    uint32_t clkAt[24], clkTicks, clkLast;
    uint8_t clkN, clkPos, clkRun;
    float clkBpm;
} evkp_fm1;

/* images: Internal (wide, writable), Preset 1, Preset 2 (the SY77's layout; may be read only); fb: the panel's
   frame buffer (240 x 240; on the device a strip, see evkp_ui_draw_strips) */
void evkp_fm1_init(evkp_fm1* f, float sampleRate, const uint8_t* rom, uint32_t romBytes, uint8_t* const images[3],
                   const uint32_t sizes[3], uint16_t* fb);
void evkp_fm1_rom_tail(evkp_fm1* f, const uint8_t* tail, uint32_t split);
void evkp_fm1_rom_swap(evkp_fm1* f, const uint8_t* swap, uint32_t bytes, const char* names);   /* (0.9.19) a swapped wave ROM and its names (124 x EVKP_WAVE_NAME, or 0); 0 the built-in */
void evkp_fm1_settings(evkp_fm1* f, const evkp_ui_settings* s);   /* kept settings, before evkp_fm1_start */
void evkp_fm1_start(evkp_fm1* f, int state);                      /* memory * 64 + slot */
void evkp_fm1_midi(evkp_fm1* f, int status, int d1, int d2);      /* MIDI in (a channel message) */
/* (0.9.27) MIDI clock in (0xF8 a tick, 0xFA start, 0xFB continue, 0xFC stop; 0: only the time passing, called now and
   then), ms the platform's milliseconds: while ticks come, the beat (the mod matrix's tempo LFOs and lanes) and PLAY
   take their tempo, and after Start the beat follows them; half a second without one, PLAY's tempo again */
void evkp_fm1_clock(evkp_fm1* f, int status, uint32_t ms);
void evkp_fm1_render(evkp_fm1* f, int n);                         /* n <= EVKP_FM1_BLOCK into outL / outR */
/* the same in two halves, for a platform that runs them on two cores (the effects a block behind): the voices into
 * four group buffers (group 1 L R, group 2 L R), then the effects and the master gain from them into outL / outR.
 * The effects touch only f->fx and the gain: nothing the voices use. */
void evkp_fm1_render_voices(evkp_fm1* f, float* const g[4], int n);
void evkp_fm1_render_fx(evkp_fm1* f, const float* const g[4], float* outL, float* outR, int n);
/* the rack set again from what plays: the global rack (settings.fxGlobal) or the voice's or multi's own */
/* (0.9.7) the quality the effects run at: the setting, Auto as Full or (fxAutoLight) Light */
int evkp_fm1_fx_quality_now(const evkp_fm1* f);
void evkp_fm1_fx_refresh(evkp_fm1* f);
/* (0.9.2) Internal's voices that are copies of factory voices (the same name and voice mode as one in Preset 1 or 2)
 * given the factory voice's levels as they are now (0.9.1 levelled the factory voices): its volume, its elements' or
 * keys' levels. Nothing else of theirs changes. Returns how many; the host stores Internal after. */
int evkp_fm1_relevel_internal(uint8_t* internal, uint32_t internalSize, const uint8_t* const presets[2], const uint32_t presetSizes[2]);
/* (0.9.16) the factory voices' FM operators had their last key-on step left at rate 63, level 63: after the decay the
 * note jumped back to full and held there (heard on long notes, HOLD most of all, as a pause and a restart, or one
 * part coming in late). evkp_fm1_fix_sustain_voice: such an operator's Level 4 set to its Level 3, so the note sustains
 * where its decay got to; returns how many operators. evkp_fm1_fix_sustain_internal: the same for Internal's copies of
 * factory voices (the same name and voice mode as one in Preset 1 or 2); returns how many voices. */
int evkp_fm1_fix_sustain_voice(uint8_t* record, uint32_t recordSize);
int evkp_fm1_fix_sustain_internal(uint8_t* internal, uint32_t internalSize, const uint8_t* const presets[2], const uint32_t presetSizes[2]);
/* Internal from an SY77 image written into it (every voice to the wide layout); slots emptied to store into */
void evkp_fm1_widen_internal(uint8_t* internal);
void evkp_fm1_empty_slots(uint8_t* internal, int from, int n);
#endif
