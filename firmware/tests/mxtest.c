#include "evkp_fm1.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>
static evkp_fm1 fm1; static uint16_t fb[EVKP_UI_W * EVKP_UI_H];
static uint8_t rom[640*1024], internal[EVKP_VF_WIDE], p1[EVKP_VF_IMAGE], p2[EVKP_VF_IMAGE];
static uint8_t* const images[EVKP_MEMS] = {internal, p1, p2};
static const uint32_t sizes[EVKP_MEMS] = {EVKP_VF_WIDE, EVKP_VF_IMAGE, EVKP_VF_IMAGE};
static int rd(const char* f, uint8_t* b, int cap) { FILE* h = fopen(f, "rb"); if (!h) return -1; int n = (int)fread(b, 1, cap, h); fclose(h); return n; }
static int fails;
#define OK(c, w) do { int _c = (c); printf("%-64s %s\n", w, _c ? "ok" : "FAIL"); fails += !_c; } while (0)
static double rmsBlocks(int blocks) { double e = 0; int n = 0; for (int b = 0; b < blocks; b++) { evkp_fm1_render(&fm1, 128); for (int i = 0; i < 128; i++) { e += fm1.outL[i] * fm1.outL[i]; n++; } } return sqrt(e / n); }
static void route(uint8_t* b, int k, int src, int dest, int amount, int curve, int smooth, int el, int op)
{ uint8_t* x = b + 2 + 4 * k; x[0] = (uint8_t)(src | curve << 5); x[1] = (uint8_t)(dest | smooth << 4); x[2] = (uint8_t)(int8_t)amount; x[3] = (uint8_t)(el | op << 3); }
static void apply(void) { evkp_mx_seal(fm1.ui.rec, 1376); evkp_ui_rec_changed(&fm1.ui); }
int main(int c, char** v) {
  (void)c;
  int rb = rd(v[1], rom, sizeof rom); rd(v[2], internal, sizeof internal); rd(v[3], p1, sizeof p1); rd(v[4], p2, sizeof p2);
  evkp_fm1_init(&fm1, 44117.f, rom, rb, images, sizes, fb);
  evkp_fm1_start(&fm1, 9);                       /* Internal A10: an organ-ish sustained voice? */
  evkp_ui_select(&fm1.ui, 1, 11);                /* Preset 1 A12 Lounge Org: steady sustain */
  printf("voice: %.10s mode %d\n", fm1.ui.rec + 1, fm1.ui.rec[0]);
  uint8_t* rec = fm1.ui.rec;
  OK(evkp_mx_at(rec, 1376) == 1216 && !evkp_mx_valid(rec, 1376), "a factory voice: no matrix");
  OK(!fm1.voice.mx.on, "the engine's voice: matrix off");
  evkp_mx_init(rec, 1376);
  OK(evkp_mx_valid(rec, 1376), "an empty matrix put in: valid");
  /* garbage: no matrix */
  rec[1216 + 5] ^= 0x40; OK(!evkp_mx_valid(rec, 1376), "a changed byte without the seal: not valid"); rec[1216 + 5] ^= 0x40;
  /* lane A at 1/8, steps +100 -100 alternating, to element level */
  uint8_t* b = rec + 1216;
  route(b, 0, EVKP_MXS_LANEA, EVKP_MXD_LEVEL, 100, 0, 0, 0, 0);
  b[20] = 1; b[21] = 8;                          /* length 2, 1/8 */
  b[22] = 100; b[23] = (uint8_t)(int8_t)-100;
  apply();
  OK(fm1.voice.mx.on && fm1.voice.mx.r[0].src == EVKP_MXS_LANEA && fm1.voice.mx.lane[0].len == 2, "read back: lane A to level, 2 steps");
  evkp_set_tempo(&fm1.synth, 120.f); evkp_set_beat(&fm1.synth, 0, 0.f);
  evkp_fm1_midi(&fm1, 0x90, 60, 100); rmsBlocks(86);     /* settle 0.25 s */
  /* 1/8 at 120 = 250 ms = 86 blocks of 128: loud, quiet, loud, quiet (+24 dB and -24 dB: 48 dB apart) */
  double lv[8]; evkp_set_beat(&fm1.synth, 0, 0.f);
  for (int i = 0; i < 8; i++) { rmsBlocks(20); lv[i] = rmsBlocks(46); rmsBlocks(20); }
  printf("  eighths' levels:"); for (int i = 0; i < 8; i++) printf(" %.4f", lv[i]); printf("\n");
  int alt = 1; for (int i = 0; i < 7; i++) alt &= (i % 2 == 0) ? lv[i] > lv[i + 1] * 30 : lv[i + 1] > lv[i] * 30;
  OK(alt, "lane A steps the level every eighth, about 48 dB apart");
  evkp_fm1_midi(&fm1, 0x80, 60, 0); rmsBlocks(400);
  /* the tempo follows: at 60 bpm an eighth is 500 ms */
  evkp_set_tempo(&fm1.synth, 60.f); evkp_set_beat(&fm1.synth, 0, 0.f);
  evkp_fm1_midi(&fm1, 0x90, 60, 100);
  double a1 = (rmsBlocks(20), rmsBlocks(130)), a2 = (rmsBlocks(40), rmsBlocks(130));
  printf("  at 60 bpm: %.4f then %.4f\n", a1, a2);
  OK(a1 > a2 * 30, "at 60 bpm the first eighth is still loud at 350 ms, the second quiet");
  evkp_fm1_midi(&fm1, 0x80, 60, 0); rmsBlocks(400); evkp_set_tempo(&fm1.synth, 120.f);
  /* velocity to level, -100: soft notes louder than without, hard ones quieter */
  evkp_mx_init(rec, 1376); route(rec + 1216, 0, EVKP_MXS_VEL, EVKP_MXD_LEVEL, -100, 0, 0, 0, 0); apply();
  evkp_fm1_midi(&fm1, 0x90, 60, 127); rmsBlocks(40); double hard = rmsBlocks(40); evkp_fm1_midi(&fm1, 0x80, 60, 0); rmsBlocks(400);
  evkp_mx_init(rec, 1376); apply();
  evkp_fm1_midi(&fm1, 0x90, 60, 127); rmsBlocks(40); double plain = rmsBlocks(40); evkp_fm1_midi(&fm1, 0x80, 60, 0); rmsBlocks(400);
  printf("  velocity 127: with velocity -> level -100 %.4f, without %.4f\n", hard, plain);
  OK(hard < plain * 0.1, "velocity to level: a hard note 24 dB down");
  OK(!fm1.voice.mx.on, "an empty matrix (nothing routed): off");
  /* mod wheel to cutoff with smoothing: the change glides */
  /* the cost: 4 routes (a tempo LFO to pitch, lane B to cutoff, the wheel to level, random to pan) on 8 notes */
  evkp_mx_init(rec, 1376); b = rec + 1216;
  route(b, 0, EVKP_MXS_TLFO1, EVKP_MXD_PITCH, 10, 0, 0, 0, 0);
  route(b, 1, EVKP_MXS_LANEB, EVKP_MXD_CUTOFF, 50, 3, 4, 0, 0);
  route(b, 2, EVKP_MXS_WHEEL, EVKP_MXD_LEVEL, -50, 0, 0, 0, 0);
  route(b, 3, EVKP_MXS_RANDOM, EVKP_MXD_PAN, 60, 0, 0, 0, 0);
  for (int j = 0; j < 16; j++) b[40 + j] = (uint8_t)(int8_t)(j * 12 - 90);
  const int keys[8] = {48, 52, 55, 60, 64, 67, 72, 76};
  double t[2];
  for (int pass = 0; pass < 2; pass++) {
    if (pass) apply(); else { uint8_t keep[57]; memcpy(keep, b, 57); evkp_mx_init(rec, 1376); apply(); memcpy(b, keep, 57); }
    for (int i = 0; i < 8; i++) evkp_fm1_midi(&fm1, 0x90, keys[i], 100);
    clock_t t0 = clock(); rmsBlocks(3000); t[pass] = (double)(clock() - t0) / CLOCKS_PER_SEC;
    for (int i = 0; i < 8; i++) evkp_fm1_midi(&fm1, 0x80, keys[i], 0); rmsBlocks(600);
  }
  printf("  8 notes for 8.7 s: %.3f s without a matrix, %.3f s with 4 busy routes (%+.1f%%: the cutoff moving wakes the filters)\n", t[0], t[1], 100 * (t[1] / t[0] - 1));
  /* the matrix's own work: 4 routes to the level by tiny amounts (nothing else in the sound changes how it's made) */
  evkp_mx_init(rec, 1376); b = rec + 1216;
  route(b, 0, EVKP_MXS_TLFO1, EVKP_MXD_LEVEL, 1, 0, 0, 0, 0); route(b, 1, EVKP_MXS_LANEB, EVKP_MXD_LEVEL, 1, 3, 4, 0, 0);
  route(b, 2, EVKP_MXS_TLFO2, EVKP_MXD_LEVEL, 1, 0, 0, 0, 0); route(b, 3, EVKP_MXS_RANDOM, EVKP_MXD_LEVEL, 1, 0, 0, 0, 0);
  double best[2] = {1e9, 1e9};
  for (int rep = 0; rep < 5; rep++) for (int pass = 0; pass < 2; pass++) {
    if (pass) apply(); else { uint8_t keep[57]; memcpy(keep, b, 57); evkp_mx_init(rec, 1376); apply(); memcpy(b, keep, 57); }
    for (int i = 0; i < 8; i++) evkp_fm1_midi(&fm1, 0x90, keys[i], 100);
    clock_t t0 = clock(); rmsBlocks(3000); const double d = (double)(clock() - t0) / CLOCKS_PER_SEC; if (d < best[pass]) best[pass] = d;
    for (int i = 0; i < 8; i++) evkp_fm1_midi(&fm1, 0x80, keys[i], 0); rmsBlocks(600);
  }
  printf("  the matrix's own work, best of 5: %.3f s without, %.3f s with 4 routes (%+.1f%%)\n", best[0], best[1], 100 * (best[1] / best[0] - 1));
  OK(best[1] < best[0] * 1.05, "4 routes' own work on 8 notes: under 5% more time");
  /* MIDI clock at 100 bpm: a tick every 25 ms (1103 samples), the beat and PLAY follow */
  { uint32_t ms = 1000; int carry = 0;
    evkp_fm1_clock(&fm1, 0xFA, ms);
    for (int t = 0; t < 24 * 8; t++) {
      evkp_fm1_clock(&fm1, 0xF8, ms);
      int n = 1103 + carry; while (n >= 128) { evkp_fm1_render(&fm1, 128); n -= 128; } carry = n; ms += 25; evkp_fm1_clock(&fm1, 0, ms);
    }
    printf("  clock: tempo %.2f bpm, PLAY %.2f, beat %.3f (ticks say %.3f)\n", fm1.clkBpm, fm1.arp.bpm, (fm1.synth.beatW + (double)fm1.synth.beatF), fm1.clkTicks / 24.0);
    OK(fabsf(fm1.clkBpm - 100.f) < 1.f && fabsf(fm1.arp.bpm - 100.f) < 1.f && fabsf(fm1.synth.bps * 60.f - 100.f) < 1.f, "MIDI clock at 100 bpm: the beat's tempo and PLAY's follow");
    OK(fabs((fm1.synth.beatW + (double)fm1.synth.beatF) - fm1.clkTicks / 24.0) < 0.1, "the beat where the ticks put it");
    for (int k = 0; k < 30; k++) { rmsBlocks(8); ms += 25; evkp_fm1_clock(&fm1, 0, ms); }
    OK(fm1.clkBpm == 0.f && fabsf(fm1.synth.bps * 60.f - (float)(fm1.settings.arpBpm ? fm1.settings.arpBpm : 120)) < 0.01f, "the clock gone: PLAY's tempo again");
  }
  /* 4FM mono: the short block at 1354 */
  static uint8_t r4[1376]; memset(r4, 0, sizeof r4); r4[0] = 2;
  OK(evkp_mx_at(r4, 1376) == 1354 && evkp_mx_len(r4, 1376) == 21, "4FM mono: 21 bytes at 1354");
  evkp_mx_init(r4, 1376); route(r4 + 1354, 0, EVKP_MXS_TLFO2, EVKP_MXD_CUTOFF, 40, 0, 0, 0, 0); evkp_mx_seal(r4, 1376);
  evkp_matrix m; OK(evkp_mx_read(r4, 1376, &m) && m.r[0].src == EVKP_MXS_TLFO2 && m.lane[0].len == 16, "4FM mono: its routes read, its lanes the empty ones");
  r4[0] = 10; OK(evkp_mx_at(r4, 1376) < 0, "a drum set: none");
  return fails ? 1 : (puts("all ok"), 0);
}
