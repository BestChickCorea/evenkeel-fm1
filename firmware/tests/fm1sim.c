/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* An FM-1 running Evenkeel FM1, simulated on a computer for the install and transfer protocols only: felucca-bsp's
 * update entry (chip/ota.c) and update loader (loader/ldr_core.c), and Evenkeel's page transfers (firmware/evk_page.c),
 * on a 1 MiB flash in memory. SysEx comes and goes as lines of hex on stdin / stdout (F0 .. F7), so a test can drive
 * it as a MIDI port (web/installer/test_install.mjs).
 *
 *   fm1sim FLASH.bin TAIL_LEN TAIL_CRC32 [OUT.bin]     FLASH.bin: the flash at the start (its head gives the chip key)
 *
 * It runs as the app (identity FM-1_7073) until an update commits, then as the loader (ota-FM-1_900) until the
 * write is done, then as the app again. At the end of stdin it writes the flash to OUT.bin (or FLASH.bin). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <unistd.h>

#define FELUCCA_ID "FM-1_7073"
static uint8_t flash[0x100000];
static uint32_t ota_now_ms(void) { struct timeval t; gettimeofday(&t, 0); return (uint32_t)(t.tv_sec * 1000 + t.tv_usec / 1000); }
static void ota_idle(void);
static int ota_erase(uint32_t off) { if (off & 0xFFF) return -8; memset(flash + off, 0xFF, 0x1000); return 0; }
static int ota_prog(uint32_t off, const void* p, uint32_t n) { const uint8_t* s = p; for (uint32_t i = 0; i < n; ++i) flash[off + i] &= s[i]; return 0; }
static int ota_fread(uint32_t off, void* p, uint32_t n) { memcpy(p, flash + off, n); return 0; }
static void ota_show(uint32_t step, int32_t code) { fprintf(stderr, "sim: update step %u code %d\n", step, code); }
static int mode;                                  /* 0 the app, 1 the loader */
static void ota_commit(const uint8_t* parm) { (void)parm; fprintf(stderr, "sim: committed, the loader starts\n"); mode = 1; }
static int ota_wire_send(const uint8_t* p, uint32_t n)
{
    for (uint32_t i = 0; i < n; ++i) printf("%02X", p[i]);
    printf("\n"); fflush(stdout);
    return 0;
}
static uint8_t frame[1024], frame_ready, upgrade_req;
static uint32_t frame_len;
static int ota_frame_get(const uint8_t** p, uint32_t* n) { if (!frame_ready) return 0; *p = frame; *n = frame_len; return 1; }
static void ota_frame_done(void) { frame_ready = 0; }
static int eof;
static void take_line(const char* s)
{
    uint8_t b[2048]; uint32_t n = 0;
    while (s[0] && s[1] && n < sizeof b) { unsigned v; if (sscanf(s, "%2x", &v) != 1) break; b[n++] = (uint8_t)v; s += 2; }
    if (n < 2 || b[0] != 0xF0 || b[n - 1] != 0xF7) return;
    if (n == 6 && b[1] == 0x22 && b[2] == 0x24 && b[3] == 0x35 && b[4] == 0x7F) { upgrade_req = 1; return; }
    if (frame_ready || n - 2 > sizeof frame) return;          /* (one frame at a time, as usb.c) */
    memcpy(frame, b + 1, n - 2); frame_len = n - 2; frame_ready = 1;
}
static void ota_idle(void)
{
    static char line[4200]; static size_t at;
    fd_set fs; struct timeval tv = {0, 1000};
    FD_ZERO(&fs); FD_SET(0, &fs);
    if (eof || select(1, &fs, 0, 0, &tv) <= 0) return;
    char c;
    while (read(0, &c, 1) == 1) {
        if (c == '\n') { line[at] = 0; take_line(line); at = 0; return; }
        if (at < sizeof line - 1) line[at++] = c;
    }
    eof = 1;
}
#include "../bsp/chip/ota.c"

/* the loader's part (ldr_core.c), on the same flash */
static int ldr_fread(uint32_t off, void* p, uint32_t n) { return ota_fread(off, p, n); }
static int ldr_erase(uint32_t off) { memset(flash + off, 0xFF, 0x1000); return 0; }
static int ldr_prog(uint32_t off, const void* p, uint32_t n) { return ota_prog(off, p, n); }
static void ldr_record_clear(void) {}
static void ldr_progress(uint32_t done, uint32_t total) { (void)done; (void)total; }
#include "../bsp/loader/ldr_core.c"

/* the page's transfers */
enum { TAIL_AT = 0x93000u, TAIL_END = 0xE0000u };
static uint32_t tail_len, tail_crc;
static uint8_t tail_ok;
static uint8_t internal[96256], settings[64];
static uint32_t crc32(const uint8_t* p, uint32_t n, uint32_t c)
{
    c = ~c;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}
static uint8_t* page_space(int s, uint32_t* len)
{
    switch (s) {
        case 0: *len = sizeof internal; return internal;
        case 1: *len = sizeof settings; return settings;
        default: *len = 0; return 0;
    }
}
static int page_sector(uint32_t at, const uint8_t* buf) { ota_erase(at); return ota_prog(at, buf, 0x1000); }
static void page_tail(int on) { fprintf(stderr, "sim: the tail %s\n", on ? "plays" : "is off"); }
static int page_tail_check(void) { return crc32(flash + TAIL_AT, tail_len, 0) == tail_crc; }
static uint32_t sim_head_crc;                     /* FM1SIM_HEADCRC: the built-in ROM's first part's CRC32 (0.9.19) */
static void page_swap(int on) { fprintf(stderr, "sim: the swapped wave ROM %s\n", on ? "plays" : "is off"); }
static void page_lock(int on) { (void)on; }
static int commits;
static void page_commit(void) { commits++; fprintf(stderr, "sim: commit (internal crc %08x)\n", crc32(internal, sizeof internal, 0)); }
static int sim_flash_ok = 1;                      /* FM1SIM_NOFLASH=1: as an FM-1 whose flash check failed */
#define PAGE_FLASH_OK sim_flash_ok
#define PAGE_FLASH_ID 0x856014u
#define PAGE_FLASH_MODE 0u
static uint32_t sim_split;                        /* FM1SIM_SPLIT: the built-in ROM's first part (0.9.19) */
#define PAGE_SPLIT sim_split
static void sim_load(uint8_t* b) { b[0] = 41; b[1] = 77; b[2] = 16; b[3] = 16; b[4] = 2; b[5] = 3; b[6] = 0; b[7] = (uint8_t)sim_flash_ok; b[8] = 9; b[9] = 30; b[10] = 45; b[11] = 110; b[12] = 220; b[13] = 0x55; b[14] = 1; b[15] = 0xF2; }
#define PAGE_LOAD sim_load
#define PAGE_TAIL_LEN tail_len
#define PAGE_TAIL_CRC tail_crc
#define PAGE_TAIL_PTR (flash + TAIL_AT)
#define PAGE_HEAD_CRC sim_head_crc
/* (0.9.22) the editor (0x7B): an edit buffer, the internal memory's voices taken into it and stored from it */
static int sim_keys;
static uint8_t sim_rec[1376], sim_mrec[170];
/* (0.9.26) the settings (evkp_ui_settings, 64 bytes): the mark, master 100, PLAY's tempo 120 */
static uint8_t sim_set[64] = {0xE9, 0, 0, 13, 4, 0, 0, 1, 1, 1, 0, 100, 0, 3, 1, 0, 120}; static int sim_mem, sim_k, sim_edited, sim_edits, sim_mmem, sim_mk, sim_medited, sim_multi;
static void page_reply(uint32_t cmd, int status, uint32_t a);
static void sim_edit(const uint8_t* b, uint32_t n)
{
    const uint32_t off = n >= 3u ? (uint32_t)(b[1] | b[2] << 8) : 0u;
    if (b[0] == 0) { const uint8_t r[5] = {0, (uint8_t)sim_mem, (uint8_t)sim_k, (uint8_t)sim_edited, (uint8_t)sim_multi}; ota_send_msg(0x7B, r, 5); }
    else if (b[0] == 1 && n >= 4u) { const uint32_t k = b[3] > 48u ? 48u : b[3]; if (off + k > sizeof sim_rec) { page_reply(0x7B, 1, off); return; } ota_send_msg(0x7C, sim_rec + off, k); }
    else if (b[0] == 2 && n >= 4u) { const uint32_t k = n - 3u; if (off < 1u || off + k > sizeof sim_rec || k > 48u) { page_reply(0x7B, 1, off); return; } memcpy(sim_rec + off, b + 3, k); sim_edited = 1; sim_edits++; page_reply(0x7B, 0, off); }
    else if (b[0] == 3 && n >= 2u && b[1] < 64u) { memcpy(internal + 0x2000 + 1376u * b[1], sim_rec, 1376); sim_mem = 0; sim_k = b[1]; sim_edited = 0; page_reply(0x7B, 0, b[1]); }
    else if (b[0] == 4 && n >= 3u && b[1] < 3u && b[2] < 64u) { sim_mem = b[1]; sim_k = b[2]; sim_edited = 0; sim_multi = 0; if (b[1] == 0) memcpy(sim_rec, internal + 0x2000 + 1376u * b[2], 1376); else memset(sim_rec, 0, sizeof sim_rec); page_reply(0x7B, 0, 0); }
    else if (b[0] == 5 && n >= 4u) { const uint32_t k = n - 3u; if (off + k > sizeof sim_rec || k > 48u) { page_reply(0x7B, 1, off); return; } memcpy(sim_rec + off, b + 3, k); page_reply(0x7B, 0, off); }
    else if (b[0] == 6) { sim_edited = 1; sim_edits++; page_reply(0x7B, 0, 0); }
    else if (b[0] == 8) { const uint8_t r[5] = {0, (uint8_t)sim_mmem, (uint8_t)sim_mk, (uint8_t)sim_medited, (uint8_t)sim_multi}; ota_send_msg(0x7B, r, 5); }
    else if (b[0] == 9 && n >= 4u) { const uint32_t k = b[3] > 48u ? 48u : b[3]; if (off + k > sizeof sim_mrec) { page_reply(0x7B, 1, off); return; } ota_send_msg(0x7C, sim_mrec + off, k); }
    else if (b[0] == 10 && n >= 4u) { const uint32_t k = n - 3u; if (off + k > sizeof sim_mrec || k > 48u) { page_reply(0x7B, 1, off); return; } memcpy(sim_mrec + off, b + 3, k); sim_medited = 1; sim_edits++; page_reply(0x7B, 0, off); }
    else if (b[0] == 11 && n >= 2u && b[1] < 16u) { memcpy(internal + 0x1000 + 170u * b[1], sim_mrec, 170); sim_mmem = 0; sim_mk = b[1]; sim_medited = 0; page_reply(0x7B, 0, b[1]); }
    else if (b[0] == 12 && n >= 3u && b[1] < 3u && b[2] < 16u) { sim_mmem = b[1]; sim_mk = b[2]; sim_multi = 1; sim_medited = 0; if (b[1] == 0) memcpy(sim_mrec, internal + 0x1000 + 170u * b[2], 170); else memset(sim_mrec, 0, sizeof sim_mrec); page_reply(0x7B, 0, 0); }
    else if (b[0] == 13 && n >= 2u) { sim_keys = b[1] != 0; page_reply(0x7B, 0, sim_keys);
        if (sim_keys) { const uint8_t on[4] = {0x09, 0x90, 60, 100}; (void)on; fprintf(stderr, "sim: keys to the page\n"); } }
    /* (0.9.26) the settings: read; written (not the mark, the play mode, the multi, the firmware's own 60-63) */
    else if (b[0] == 15 && n >= 4u) { const uint32_t k = b[3] > 48u ? 48u : b[3]; if (off + k > sizeof sim_set) { page_reply(0x7B, 1, off); return; } sim_set[23] = (uint8_t)sim_multi; ota_send_msg(0x7C, sim_set + off, k); }
    else if (b[0] == 16 && n >= 4u) { const uint32_t k = n - 3u; if (off < 1u || k > 48u || off + k > sizeof sim_set) { page_reply(0x7B, 1, off); return; }
        uint8_t keep[64]; memcpy(keep, sim_set, 64); memcpy(sim_set + off, b + 3, k);
        sim_set[23] = keep[23]; sim_set[24] = keep[24]; memcpy(sim_set + 60, keep + 60, 4); sim_edits++; page_reply(0x7B, 0, off); }
    else page_reply(0x7B, 1, 0);
}
#define PAGE_EDIT sim_edit
#include "../evk_page.c"

int main(int argc, char** argv)
{
    if (argc < 4) { fprintf(stderr, "usage: fm1sim FLASH.bin TAIL_LEN TAIL_CRC32 [OUT.bin]\n"); return 2; }
    FILE* f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    memset(flash, 0xFF, sizeof flash);
    if (fread(flash, 1, sizeof flash, f) == 0) { fclose(f); return 2; }
    fclose(f);
    if (getenv("FM1SIM_NOFLASH")) sim_flash_ok = 0;
    if (getenv("FM1SIM_SPLIT")) sim_split = (uint32_t)strtoul(getenv("FM1SIM_SPLIT"), 0, 0);
    if (getenv("FM1SIM_HEADCRC")) sim_head_crc = (uint32_t)strtoul(getenv("FM1SIM_HEADCRC"), 0, 0);
    tail_len = (uint32_t)strtoul(argv[2], 0, 0); tail_crc = (uint32_t)strtoul(argv[3], 0, 0);
    for (uint32_t i = 0; i < sizeof internal; ++i) internal[i] = (uint8_t)(i * 7u);
    if (getenv("FM1SIM_INTERNAL")) { FILE* g = fopen(getenv("FM1SIM_INTERNAL"), "rb"); if (g) { if (fread(internal, 1, sizeof internal, g)) {} fclose(g); } }   /* (0.9.22: the librarian's tests) */
    memcpy(sim_rec, internal + 0x2000, sizeof sim_rec); memcpy(sim_mrec, internal + 0x1000, sizeof sim_mrec);
    tail_ok = (uint8_t)page_tail_check();
    if (!tail_ok && swap_valid(flash + TAIL_AT, sim_head_crc)) { page_swapped = 1; tail_ok = 1; }
    while (!eof) {
        ota_idle();
        if (mode == 0) {
            const uint32_t d = ota_service();
            if (d >= 7u && ota_dec[2] >= 0x70u && ota_dec[2] <= 0x7Bu) page_service(d);
            if (upgrade_req) { upgrade_req = 0; ota_session(); }
        } else {
            /* the loader answers as ota-FM-1_900 */
            const uint8_t* p; uint32_t n;
            if (ota_frame_get(&p, &n)) {
                uint8_t dec[64];
                const uint32_t dn = ota_unpack7(p, n, dec, sizeof dec);
                ota_frame_done();
                if (dn == 7 && dec[0] == 0 && dec[1] == 0x59 && dec[2] == 0x11) {
                    static const char ID[] = "ota-FM-1_900";
                    uint8_t id[27] = {0};
                    memcpy(id, ID, sizeof ID - 1);
                    ota_send_msg(0x11, id, sizeof id);
                }
            }
            if (upgrade_req) {
                upgrade_req = 0;
                const int rc = ldr_session();
                fprintf(stderr, "sim: loader session %d\n", rc);
                if (rc == 0) { mode = 0; fprintf(stderr, "sim: restarted as the new app\n"); }
            }
        }
    }
    f = fopen(argc > 4 ? argv[4] : argv[1], "wb");
    if (f) { fwrite(flash, 1, sizeof flash, f); fclose(f); }
    if (getenv("FM1SIM_INTERNAL_OUT")) { FILE* g = fopen(getenv("FM1SIM_INTERNAL_OUT"), "wb"); if (g) { fwrite(internal, 1, sizeof internal, g); fclose(g); } }
    fprintf(stderr, "sim: done (commits %d, edits %d)\n", commits, sim_edits);
    return 0;
}
