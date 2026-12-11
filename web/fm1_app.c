/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the firmware as the emulator page runs it (web/build_emu.sh): engine/evkp_fm1.c, the same
 * instrument the device runs (firmware/main.c), with the page as its hardware: it passes the buttons, encoders,
 * keys and MIDI in, shows the screen and lights, plays the sound, and keeps what the device keeps in flash (the
 * internal memory, the settings, the patterns). */
#include "../engine/evkp_fm1.h"

#define EXPORT(name) __attribute__((export_name(#name)))

static evkp_fm1 fm1;
static uint16_t fb[EVKP_UI_W * EVKP_UI_H];
static uint8_t rom[640 * 1024];
static uint8_t internal[EVKP_VF_WIDE], preset1[EVKP_VF_IMAGE], preset2[EVKP_VF_IMAGE];
static uint8_t* const images[EVKP_MEMS] = {internal, preset1, preset2};
static const uint32_t sizes[EVKP_MEMS] = {EVKP_VF_WIDE, EVKP_VF_IMAGE, EVKP_VF_IMAGE};
static evkp_ui_settings util;

EXPORT(rom_buffer) uint8_t* rom_buffer(void) { return rom; }
EXPORT(rom_capacity) int rom_capacity(void) { return (int)sizeof rom; }
EXPORT(image_buffer) uint8_t* image_buffer(int i) { return i >= 0 && i < EVKP_MEMS ? images[i] : 0; }
EXPORT(image_bytes) int image_bytes(int i) { return i >= 0 && i < EVKP_MEMS ? (int)sizes[i] : 0; }
EXPORT(widen) void widen(int i) { if (i == 0) evkp_fm1_widen_internal(internal); }
EXPORT(empty_slots) void empty_slots(int i, int from, int n) { if (i == 0) evkp_fm1_empty_slots(internal, from, n); }
EXPORT(util_buffer) uint8_t* util_buffer(void) { return (uint8_t*)&util; }
EXPORT(util_apply) void util_apply(void) { evkp_fm1_settings(&fm1, &util); }
/* (0.9.2, once) a kept Internal's copies of factory voices to the factory voices' 0.9.1 levels (as the device) */
EXPORT(relevel) int relevel(void)
{
    if (fm1.ui.set.levelled >= 2) return 0;
    const uint8_t* const pre[2] = {preset1, preset2};
    const uint32_t presz[2] = {EVKP_VF_IMAGE, EVKP_VF_IMAGE};
    int n = 0;
    if (!fm1.ui.set.levelled) n = evkp_fm1_relevel_internal(internal, EVKP_VF_WIDE, pre, presz);
    n += evkp_fm1_fix_sustain_internal(internal, EVKP_VF_WIDE, pre, presz);    /* (0.9.16, once) */
    fm1.ui.set.levelled = 2; evkp_fm1_settings(&fm1, &fm1.ui.set);
    return n;
}
/* the sequencer's patterns (kept by the page as the device keeps them in flash) */
EXPORT(song_buffer) uint8_t* song_buffer(void) { return (uint8_t*)&fm1.song; }
EXPORT(song_bytes) int song_bytes(void) { return (int)sizeof fm1.song; }
EXPORT(song_loaded) void song_loaded(void) { if (!evkp_seq_song_valid(&fm1.song)) evkp_seq_song_init(&fm1.song); }
EXPORT(left) float* left(void) { return fm1.outL; }
EXPORT(right) float* right(void) { return fm1.outR; }
EXPORT(init) void init(float sr, int bytes)
{
    evkp_fm1_init(&fm1, sr, bytes > 0 ? rom : 0, (uint32_t)(bytes > 0 ? bytes : 0), images, sizes, fb);
    util = fm1.ui.set;
}
EXPORT(ui_start) void ui_start(int state) { evkp_fm1_start(&fm1, state); }
EXPORT(ui_button) void ui_button(int b, int down) { evkp_ui_button(&fm1.ui, b, down); }
EXPORT(ui_encoder) void ui_encoder(int e, int steps) { evkp_ui_encoder(&fm1.ui, e, steps); }
EXPORT(ui_key) void ui_key(int k, int v) { evkp_ui_key(&fm1.ui, k, v); }
EXPORT(ui_master) void ui_master(int v) { evkp_ui_master(&fm1.ui, v); }
EXPORT(ui_frame) int ui_frame(int ms) { evkp_ui_tick(&fm1.ui, (uint32_t)ms); return evkp_ui_draw(&fm1.ui); }
EXPORT(ui_fb) uint16_t* ui_fb(void) { return fb; }
EXPORT(ui_leds) uint8_t* ui_leds(void) { return fm1.ui.leds; }
EXPORT(ui_stored) int ui_stored(void) { const int s = fm1.ui.storedFlags; fm1.ui.storedFlags = 0; if (s & 16) util = fm1.ui.set; return s; }
EXPORT(ui_state) int ui_state(void) { return evkp_ui_state(&fm1.ui); }
EXPORT(edit_buffer) uint8_t* edit_buffer(void) { return fm1.ui.rec; }   /* (for tests) */
EXPORT(ui_mode) int ui_mode(void) { return fm1.ui.mode; }
EXPORT(midi_in) void midi_in(int st, int d1, int d2) { evkp_fm1_midi(&fm1, st, d1, d2); }
EXPORT(render) void render(int n) { evkp_fm1_render(&fm1, n); }
