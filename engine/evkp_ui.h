/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the panel: the FM-1's 240x240 screen, its encoders, buttons, keys and lights, as one piece of plain C
 * that the device and the browser emulator both run (no allocation, no library calls). It edits a voice as the SY77
 * stores it (an FM1 wide record, 1376 bytes: the SY77's voice record, and from 1312 the FM1's own per element), and
 * hands the record to the host to play whenever it changes. Rebuilt 3 Dec 2026 against the lost 0.9 build's panel
 * (its screens recovered from its emulator page), page for page.
 *
 *   Buttons: FX SCL ENV LFO EDIT GLO / HOME SAVE ARP SEQ PLAY REC / OCT- OCT+ (the emulator's order)
 *   Encoders: SELECT (page), PRESETS (voice), ALGORITHM (element / operator / drum key), KNOB 1-4 (the four cards) */
#ifndef EVKP_UI_H_INCLUDED
#define EVKP_UI_H_INCLUDED
#include <stdint.h>
#include "evkp.h"
#include "evkp_arp.h"

enum { EVKP_UI_W = 240, EVKP_UI_H = 240, EVKP_UI_KEYS = 27, EVKP_UI_LEDS = 42 };
enum { EVKP_BTN_FX, EVKP_BTN_SCL, EVKP_BTN_ENV, EVKP_BTN_LFO, EVKP_BTN_EDIT, EVKP_BTN_GLO, EVKP_BTN_HOME, EVKP_BTN_SAVE,
       EVKP_BTN_FLT, EVKP_BTN_MIX, EVKP_BTN_PLAY, EVKP_BTN_REC, EVKP_BTN_OCTDOWN, EVKP_BTN_OCTUP, EVKP_BTNS };
enum { EVKP_ENC_SELECT, EVKP_ENC_PRESETS, EVKP_ENC_ALGORITHM, EVKP_ENC_K1, EVKP_ENC_K2, EVKP_ENC_K3, EVKP_ENC_K4, EVKP_ENCS };
enum { EVKP_LED_OFF, EVKP_LED_DIM, EVKP_LED_ON, EVKP_LED_BLINK };
enum { EVKP_MEM_INTERNAL, EVKP_MEM_P1, EVKP_MEM_P2, EVKP_MEMS };

/* the global settings (GLO), kept by the host (64 bytes, as the emulator page keeps them). magic 0xE9: this layout
 * (0.9.2). 0xE8 was bytes 0-27 as here and the rest spare, where 0.8.3-0.9.1 put their new settings and the firmware
 * the voice to start on, at places that moved from build to build (so 0.8.x could find Global effects or Light on by
 * themselves): an 0xE8 block keeps 0-27 and starts the rest afresh (evkp_ui_settings_migrate). */
enum { EVKP_SETTINGS_MAGIC = 0xE9 };
typedef struct {
    uint8_t magic, velCurve, fixedVel, wheel2Cc, footCc, keysCh, rxCh, local, notesRx, progChange, device, master;
    uint8_t arpMode, arpRate, arpOct, arpLatch, arpBpm, octave;   /* (0.9.25) PLAY: the kind, rate, octaves, on, tempo */
    int8_t transpose, fineTune;                               /* SCL's tuning page: the keys' note shift and fine tune */
    uint8_t seqGate, seqClick, seqRecMode;   /* (0.9.25) PLAY: gate %, the arpeggio's order and latch, change % (evkp_ui.c kPlay) */
    uint8_t playMode;                         /* 0 voice, 1 multi */
    uint8_t multiMem, seqPattern, seqJob;    /* (0.9.25) PLAY: the Turing machine's length; the scale and key */
    int8_t seqAmount;                         /* (0.9.25) PLAY: the chord */
    uint8_t fxQuality;                        /* the effects: 0 Full, 1 Light, 2 Off (EVKP_FX_FULL ...), 3 Auto (0.9.7) */
    uint8_t fxGlobal;                         /* the effects from: 0 each voice's (and multi's) own, 1 the global rack */
    uint8_t globalFx[29];                     /* the global rack (as a voice's 29 effect bytes) */
    uint8_t output;                           /* the output's dynamics: 0 a limiter, 1 glue (a compressor, then the limiter), 2 off */
    uint8_t levelled;                         /* 1: Internal's copies of factory voices given 0.9.1's levels (evkp_fm1_relevel_internal); 2: and their sustain fixed (0.9.16, evkp_fm1_fix_sustain_internal) */
    uint8_t lastMem, lastK;                   /* the voice to start on again (the firmware keeps it here) */
    uint8_t access;                           /* (0.9.18) EVKP_ACCESS_*: the USB port's use, the large view (was a pad byte, 0) */
} evkp_ui_settings;
enum { EVKP_ACCESS_USBKEYS = 1, EVKP_ACCESS_BIGVIEW = 2 };
enum { EVKP_WAVE_NAME = 10 };              /* (0.9.19) a swapped wave's name, 0-padded (not 0-ended when 10 long) */

typedef struct {
    void* user;
    /* the memories: Internal (the FM1's wide layout, EVKP_VF_WIDE bytes, written by SAVE), Preset 1 and 2 (the
       SY77's layout, read only) */
    uint8_t* images[EVKP_MEMS];
    uint32_t sizes[EVKP_MEMS];
    const uint8_t* rom;                  /* the wave ROM (for the model engines' settings and the wave names' sources) */
    const char* waveNames;               /* (0.9.19) a swapped ROM's names: 124 x EVKP_WAVE_NAME, "" where the built-in name stays */
    uint32_t romBytes;
    /* play this record (header: the memory it came from, for its pan and micro tunings); full: a new voice, not an
       edit of the one playing (notes off, effects reset) */
    void (*voice)(void* user, const uint8_t* header, uint32_t headerSize, const uint8_t* record, int full);
    void (*note)(void* user, int channel, int note, int velocity);   /* velocity 0: off (channel: the part, in multi mode) */
    /* play this multi (its record, 170 bytes, whose parts play voices of image) */
    void (*multi)(void* user, const uint8_t* image, uint32_t imageSize, const uint8_t* record, int full);
    void (*settings)(void* user, const evkp_ui_settings* s);    /* GLO or PLAY changed: apply */
    void (*forget)(void* user);                                 /* (0.9.25) PLAY, Markov: forget what it learned */
    void (*stored)(void* user, int what);                       /* 1: Internal changed (keep it), 16: the settings */
    /* (0.9.17) FLOW's live picture: the output, every second sample, in a ring of EVKP_SCOPE_N (scopeAt: the count
       written so far) */
    const int16_t* scope;
    const volatile uint32_t* scopeAt;
} evkp_ui_host;
enum { EVKP_SCOPE_N = 384 };

typedef struct {
    evkp_ui_host h;
    uint16_t* fb;
    int16_t y0, y1;                      /* the rows fb holds */
    uint32_t ms;
    int8_t dirty;
    int8_t mode;                         /* the screen: HOME, EDIT, FX ... (EVKP_BTN_*) */
    int8_t page[EVKP_BTNS];              /* each screen's page */
    int8_t mem, edited;                  /* the voice: memory and slot, and whether it's been changed */
    int8_t k;
    int8_t el, op, drumKey;              /* EDIT's element (-1 common), operator, drum key */
    int8_t octave;
    int8_t pendingMode;                  /* EDIT page 1: a new voice mode waiting for OCT+ (-1 none) */
    int8_t saveTo, saveCursor;
    int8_t saveEmpty;                    /* SAVE's action: 0 store the voice, 1 empty the slot (0.9.2) */
    char saveName[20];
    int8_t keyDown[EVKP_UI_KEYS];
    uint8_t rec[1376];                   /* the edit buffer: one voice, wide */
    char popup[2][28];
    uint32_t popupUntil;
    uint8_t leds[EVKP_UI_LEDS];
    evkp_ui_settings set;
    int8_t storedFlags;
    int8_t editHeld, editUsed, saveHeld, saveUsed, octHeld;
    uint32_t saveDownAt;
    uint8_t pendingNote[EVKP_UI_KEYS];  /* the note each held key sounded */
    /* multi mode: the multi (memory, slot), its edit buffer, the part the keys play */
    int8_t multi, mmem, mk, part, medited;
    uint8_t mrec[170];
    /* (0.9.17) the battery (evkp_ui_battery: -1 not known), and FLOW's last frame */
    int16_t battery, batteryRaw;
    uint32_t flowAt;
    float scopeGain;
    uint8_t scopeY[200];                 /* the picture's points, taken once a frame (the strips are drawn one by one) */
    int8_t scopeQuiet;
    /* (0.9.18) GLO held: the page in large type; the large view's value on a turn (EVKP_ACCESS_BIGVIEW) */
    int8_t gloHeld, gloUsed, bigHold, bigK;
    int8_t playHeld, playUsed;           /* (0.9.25) PLAY held: its page */
    uint32_t playDownAt;
    uint32_t gloDownAt, bigUntil;
} evkp_ui;

void evkp_ui_init(evkp_ui* ui, const evkp_ui_host* host, uint16_t* fb, const evkp_ui_settings* settings);  /* settings 0: defaults */
void evkp_ui_start(evkp_ui* ui, int mem, int k);                /* the voice to start on */
/* (0.9.22) the page's editor: the edit buffer (rec) changed from outside (bytes 1-1375: the voice plays them at once,
   as a turn of a knob does); stored to internal slot k under its own name; another voice taken into the edit buffer */
void evkp_ui_rec_changed(evkp_ui* ui);
void evkp_ui_store_to(evkp_ui* ui, int k);
void evkp_ui_select(evkp_ui* ui, int mem, int k);
/* (0.9.23) the edit buffer replaced whole (the page's audition: a voice from a file, mode and all), played; the
   multi's edit buffer (mrec) changed, stored to internal multi k, another multi taken in (multi mode) */
void evkp_ui_rec_replaced(evkp_ui* ui);
void evkp_ui_mrec_changed(evkp_ui* ui);
void evkp_ui_store_multi_to(evkp_ui* ui, int k);
/* (0.9.26) the settings' bytes off.. written from outside, applied as the panel does (not the firmware's own bytes) */
int evkp_ui_settings_write(evkp_ui* ui, uint32_t off, const uint8_t* b, uint32_t n);
void evkp_ui_select_multi(evkp_ui* ui, int mem, int k);
void evkp_ui_battery(evkp_ui* ui, int percent, int raw);        /* (0.9.17) the battery for the top bar: percent 0-100 (-1: none shown, 101: on USB power), raw: the ADC's reading (FLOW shows it) */
void evkp_ui_button(evkp_ui* ui, int b, int down);
void evkp_ui_encoder(evkp_ui* ui, int e, int steps);
void evkp_ui_key(evkp_ui* ui, int key, int velocity);           /* key 0-26 (F3-G5 at octave 0), velocity 0: up */
void evkp_ui_master(evkp_ui* ui, int v);                        /* the MASTER pot, 0-127 */
void evkp_ui_tick(evkp_ui* ui, uint32_t ms);
int evkp_ui_draw(evkp_ui* ui);                                   /* redraws into fb if anything changed: 1 if it did */
int evkp_ui_draw_strips(evkp_ui* ui, uint16_t* strip, int rows, void (*emit)(void* user, int y0, int rows, const uint16_t* px), void* user);
int evkp_ui_state(const evkp_ui* ui);                            /* the voice (memory * 64 + slot), for the host to start on it again */
/* a record as the panel edits it (1376 bytes) from one of 720 (the SY77's banks A-C) or 1376 */
void evkp_ui_widen(const uint8_t* record, uint32_t size, uint8_t out[1376]);
void evkp_ui_settings_defaults(evkp_ui_settings* s);
/* an older block (magic 0xE8) brought to this layout in place; 1 if it is one this layout can read now */
int evkp_ui_settings_migrate(evkp_ui_settings* s);
void evkp_ui_message(evkp_ui* ui, const char* title, const char* line, uint32_t ms);   /* a popup from the host */
#endif
