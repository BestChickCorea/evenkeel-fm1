/* the matrix's panel pages, driven as the FM-1's buttons and knobs drive them; screenshots as PPM */
#include "evkp_fm1.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static evkp_fm1 fm1; static uint16_t fb[EVKP_UI_W * EVKP_UI_H];
static uint8_t rom[640*1024], internal[EVKP_VF_WIDE], p1[EVKP_VF_IMAGE], p2[EVKP_VF_IMAGE];
static uint8_t* const images[EVKP_MEMS] = {internal, p1, p2};
static const uint32_t sizes[EVKP_MEMS] = {EVKP_VF_WIDE, EVKP_VF_IMAGE, EVKP_VF_IMAGE};
static int rd(const char* f, uint8_t* b, int cap) { FILE* h = fopen(f, "rb"); if (!h) return -1; int n = (int)fread(b, 1, cap, h); fclose(h); return n; }
static int fails;
#define OK(c, w) do { int _c = (c); printf("%-64s %s\n", w, _c ? "ok" : "FAIL"); fails += !_c; } while (0)
static void shot(const char* f) { fm1.ui.dirty = 1; evkp_ui_draw(&fm1.ui); FILE* h = fopen(f, "wb"); fprintf(h, "P6 %d %d 255\n", EVKP_UI_W, EVKP_UI_H);
  for (int i = 0; i < EVKP_UI_W * EVKP_UI_H; i++) { uint16_t c = fb[i]; uint8_t px[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3)}; fwrite(px, 1, 3, h); } fclose(h); }
static void press(int b) { evkp_ui_button(&fm1.ui, b, 1); evkp_ui_button(&fm1.ui, b, 0); evkp_ui_tick(&fm1.ui, 0); }
int main(int c, char** v) {
  (void)c;
  int rb = rd(v[1], rom, sizeof rom); rd(v[2], internal, sizeof internal); rd(v[3], p1, sizeof p1); rd(v[4], p2, sizeof p2);
  evkp_fm1_init(&fm1, 44117.f, rom, rb, images, sizes, fb);
  evkp_fm1_start(&fm1, 3);
  evkp_ui_select(&fm1.ui, 1, 11);                /* Preset 1 A12, 2WM */
  press(EVKP_BTN_LFO); shot("/tmp/mx_lfo.ppm");
  press(EVKP_BTN_LFO); shot("/tmp/mx_route1_empty.ppm");
  OK(!evkp_mx_valid(fm1.ui.rec, 1376) && !fm1.ui.edited, "Route 1 seen: nothing written yet");
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K1, 17);   /* Source: Lane A */
  OK(evkp_mx_valid(fm1.ui.rec, 1376) && fm1.ui.edited, "the first turn: the matrix made, the voice edited");
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K2, 3);    /* Destination: Cutoff */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K3, -40);  /* Amount -40 */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K4, 3);    /* Curve: S-curve */
  shot("/tmp/mx_route1.ppm");
  const uint8_t* b = fm1.ui.rec + 1216;
  printf("  route 1 bytes: %02x %02x %02x %02x\n", b[2], b[3], b[4], b[5]);
  OK(fm1.voice.mx.on && fm1.voice.mx.r[0].src == EVKP_MXS_LANEA && fm1.voice.mx.r[0].dest == EVKP_MXD_CUTOFF && fm1.voice.mx.r[0].amount == -40 && fm1.voice.mx.r[0].curve == 3,
     "Route 1: Lane A to cutoff, -40%, S-curve, heard (the engine's voice has it)");
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_SELECT, 1);  /* the route's second page */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K1, 2); evkp_ui_encoder(&fm1.ui, EVKP_ENC_K3, 6);
  OK(fm1.voice.mx.r[0].el == 2 && fm1.voice.mx.r[0].smooth == 6, "its second page: element 2, smooth 100 ms");
  shot("/tmp/mx_route1b.ppm");
  for (int k = 0; k < 4; k++) press(EVKP_BTN_LFO); /* Routes 2-4, then the tempo LFOs */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K1, 3);      /* LFO 1 rate: 4 bars + 3 = ... from 1/4 (5) to 1/8 (8) */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K2, 5);      /* LFO 1 shape: S&H */
  shot("/tmp/mx_tlfo.ppm");
  OK(fm1.voice.mx.lfo[0].div == 8 && fm1.voice.mx.lfo[0].shape == 5, "Tempo LFOs: LFO 1 at 1/8, sample and hold");
  press(EVKP_BTN_LFO);                            /* Lane A */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K1, -12);    /* length 16 -> 4 */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K3, 1);      /* glide on */
  press(EVKP_BTN_LFO);                            /* Lane A steps */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K1, 80);     /* step 1: +80 */
  evkp_ui_encoder(&fm1.ui, EVKP_ENC_K2, -50);    /* step 2: -50 */
  shot("/tmp/mx_lanea.ppm");
  OK(fm1.voice.mx.lane[0].len == 4 && fm1.voice.mx.lane[0].glide && fm1.voice.mx.lane[0].step[0] == 80 && fm1.voice.mx.lane[0].step[1] == -50, "Lane A: 4 steps, glide, +80, -50");
  /* a mode change keeps it: to 4FM mono (no lanes), back to 2WM (the lanes empty again) */
  { static uint8_t a[1376], b2[1376], c2[1376]; memcpy(a, fm1.ui.rec, 1376);
    memset(b2, 0, 1376); b2[0] = 2; evkp_mx_carry(a, b2);
    evkp_matrix m; evkp_mx_read(b2, 1376, &m);
    OK(m.on && m.r[0].src == EVKP_MXS_LANEA && m.lfo[0].shape == 5 && m.lane[0].len == 16, "to 4FM mono: the routes and tempo LFOs kept at 1354, no lanes");
    memset(c2, 0, 1376); c2[0] = 6; evkp_mx_carry(b2, c2); evkp_mx_read(c2, 1376, &m);
    OK(m.on && m.r[0].amount == -40 && m.lane[0].step[0] == 0, "back to 2WM: the routes kept, the lanes empty");
    memset(c2, 0, 1376); c2[0] = 9; evkp_mx_carry(a, c2); evkp_mx_read(c2, 1376, &m);
    OK(m.lane[0].len == 4 && m.lane[0].step[1] == -50, "2WM to 2FM+2WM: everything kept, the lanes too");
    c2[0] = 10; OK(evkp_mx_at(c2, 1376) < 0, "a drum set: no matrix"); }
  return fails ? 1 : (puts("all ok"), 0);
}
