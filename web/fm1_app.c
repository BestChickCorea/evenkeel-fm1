/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the firmware as the emulator page runs it (web/build_emu.sh): engine/evkp_fm1.c, the same
 * instrument the device runs (firmware/main.c), with the page as its hardware: it passes the buttons, encoders,
 * keys and MIDI in, shows the screen and lights, plays the sound, and keeps what the device keeps in flash (the
 * internal memory, the settings). */
#include "../engine/evkp_fm1.h"

#define EXPORT(name) __attribute__((export_name(#name)))

static evkp_fm1 fm1;
static uint16_t fb[EVKP_UI_W * EVKP_UI_H];
static uint8_t rom[640 * 1024];
static uint8_t internal[EVKP_VF_WIDE], preset1[EVKP_VF_IMAGE], preset2[EVKP_VF_IMAGE];
static uint8_t* const images[EVKP_MEMS] = {internal, preset1, preset2};
static const uint32_t sizes[EVKP_MEMS] = {EVKP_VF_WIDE, EVKP_VF_IMAGE, EVKP_VF_IMAGE};
static evkp_ui_settings util;
static void link_note(int st, int d1, int d2);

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
EXPORT(left) float* left(void) { return fm1.outL; }
EXPORT(right) float* right(void) { return fm1.outR; }
EXPORT(init) void init(float sr, int bytes)
{
    evkp_fm1_init(&fm1, sr, bytes > 0 ? rom : 0, (uint32_t)(bytes > 0 ? bytes : 0), images, sizes, fb);
    util = fm1.ui.set;
    fm1.noteOut = link_note;                      /* (0.9.29) the panel's notes to the page's sequencer, when it asks */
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

/* ---------------------------------------------------------------- (0.9.29) the page's link
 * The installer page's tools (Library, Edit, Sequencer) on the emulator page talk to this firmware as they talk to an
 * FM-1 over USB: the same SysEx, answered by the firmware's own code: felucca-bsp's update framing (chip/ota.c, its
 * identity and frames), the page's transfers (firmware/evk_page.c) and its editor (firmware/evk_edit.c), on this
 * instrument's state. What needs the FM-1's flash (installing, the sounds, your own waves) is refused. */
#ifndef EVK_VERSION
#define EVK_VERSION 0, 9, 30
#endif
#define FELUCCA_ID "FM-1_7073"
static uint8_t link_in[2048], link_out[8192], link_frame[1024], link_ready;
static uint32_t link_out_n, link_frame_n;
static int ota_wire_send(const uint8_t* p, uint32_t n)
{
    if (link_out_n + n > sizeof link_out) return -1;
    for (uint32_t i = 0; i < n; ++i) link_out[link_out_n + i] = p[i];
    link_out_n += n;
    return 0;
}
static int ota_frame_get(const uint8_t** p, uint32_t* n) { if (!link_ready) return 0; *p = link_frame; *n = link_frame_n; return 1; }
static void ota_frame_done(void) { link_ready = 0; }
static uint32_t ota_now_ms(void) { return 0; }
static void ota_idle(void) {}
static int ota_erase(uint32_t off) { (void)off; return -1; }
static int ota_prog(uint32_t off, const void* p, uint32_t n) { (void)off; (void)p; (void)n; return -1; }
static int ota_fread(uint32_t off, void* p, uint32_t n) { (void)off; (void)p; (void)n; return -1; }
static void ota_show(uint32_t step, int32_t code) { (void)step; (void)code; }
static void ota_commit(const uint8_t* parm) { (void)parm; }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"   /* (its install sessions: not here) */
#include "../firmware/bsp/chip/ota.c"
#pragma clang diagnostic pop

enum { TAIL_AT = 0x93000u, TAIL_END = 0xE0000u };
static uint8_t tail_ok = 1;                       /* (the emulator has every wave) */
static uint32_t crc32(const uint8_t* p, uint32_t n, uint32_t c)
{
    c = ~c;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}
static uint8_t* page_space(int s, uint32_t* len)
{
    switch (s) {
        case 0: *len = EVKP_VF_WIDE; return internal;
        case 1: *len = sizeof fm1.ui.set; return (uint8_t*)&fm1.ui.set;
        default: *len = 0; return 0;
    }
}
static int page_sector(uint32_t at, const uint8_t* buf) { (void)at; (void)buf; return -1; }
static void page_tail(int on) { (void)on; }
static int page_tail_check(void) { return 1; }
static void page_swap(int on) { (void)on; }
static void page_lock(int on) { (void)on; }
static void page_commit(void)                     /* as the device: kept (the page saves them) and played */
{
    evkp_fm1_settings(&fm1, &fm1.ui.set);
    fm1.ui.storedFlags |= 1 | 16;
    evkp_fm1_start(&fm1, evkp_ui_state(&fm1.ui));
}
static void link_load(uint8_t* b) { b[7] = 1; }   /* (no load figures here; the flash is fine) */
#define PAGE_LOAD link_load
#define PAGE_FLASH_OK 1                   /* (so Store and Send work; a write to the flash itself fails: page_sector) */
#define PAGE_FLASH_ID 0u
#define PAGE_FLASH_MODE 0u
#define PAGE_SPLIT 0u
#define PAGE_TAIL_LEN 0u
#define PAGE_TAIL_CRC 0u
#define PAGE_TAIL_PTR link_frame
#define PAGE_HEAD_CRC 0u
static uint8_t keys_out;
static uint32_t keys_out_link;
static uint32_t midi_out_link(void) { return 0; }
static void page_reply(uint32_t cmd, int status, uint32_t a);
#include "../firmware/evk_edit.c"
#define PAGE_EDIT page_edit
#include "../firmware/evk_page.c"

EXPORT(link_buffer) uint8_t* link_buffer(void) { return link_in; }
/* one SysEx message (F0 .. F7, n bytes) from the page; -> the bytes of the replies (whole messages, F0 .. F7) */
EXPORT(link_rx) int link_rx(int n)
{
    link_out_n = 0;
    if (n < 2 || link_in[0] != 0xF0 || link_in[n - 1] != 0xF7 || (uint32_t)n - 2u > sizeof link_frame) return 0;
    for (int i = 0; i < n - 2; ++i) link_frame[i] = link_in[1 + i];
    link_frame_n = (uint32_t)n - 2u; link_ready = 1;
    const uint32_t d = ota_service();
    if (d >= 7u && ota_dec[2] >= 0x70u && ota_dec[2] <= 0x7Bu) page_service(d);
    link_ready = 0;
    return (int)link_out_n;
}
EXPORT(link_reply) uint8_t* link_reply(void) { return link_out; }
EXPORT(link_keys) int link_keys(void) { return keys_out; }
/* (0.9.29) the notes played on the panel, while the page asks for them (op 13), as the device sends them over USB:
   gathered here, taken with each frame */
static uint8_t link_notes_buf[384];
static uint32_t link_notes_n;
static void link_note(int st, int d1, int d2)
{
    if (!keys_out || link_notes_n + 3u > sizeof link_notes_buf) return;
    link_notes_buf[link_notes_n++] = (uint8_t)st; link_notes_buf[link_notes_n++] = (uint8_t)(d1 & 127); link_notes_buf[link_notes_n++] = (uint8_t)(d2 & 127);
}
EXPORT(link_notes) uint8_t* link_notes(void) { return link_notes_buf; }
EXPORT(link_notes_take) int link_notes_take(void) { const int n = (int)link_notes_n; link_notes_n = 0; return n; }
