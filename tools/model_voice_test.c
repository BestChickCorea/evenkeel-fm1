/* model_voice_test IMAGE.J01 ROM.ekpr OUTDIR: each model wave played by a sample element of the engine (a 1-element
 * voice taken from the disk, its wave swapped for the model, its EG made plain), C3 C4 C5 held 1.2 s, 0.6 s release;
 * OUTDIR/Mnn.wav and the level of each; and the same through two notes of the disk's voice 8 with its wave swapped. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../engine/evkp_vf.h"
static uint8_t img[0x10400], rom[65536];
static evkp_synth s;
static void wav(const char* fn, const float* L, const float* R, int n)
{
    FILE* f = fopen(fn, "wb"); int sr = 44100, bytes = n * 4;
    fwrite("RIFF", 1, 4, f); int v = 36 + bytes; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v = 16; fwrite(&v, 4, 1, f); short a = 1, ch = 2, bits = 16; fwrite(&a, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&sr, 4, 1, f); v = sr * 4; fwrite(&v, 4, 1, f); a = 4; fwrite(&a, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (int i = 0; i < n; ++i) { float x[2] = { L[i], R[i] }; for (int c = 0; c < 2; ++c) { float y = x[c] * 32767.f; y = y > 32767 ? 32767 : y < -32768 ? -32768 : y; short q = (short)y; fwrite(&q, 2, 1, f); } }
    fclose(f);
}
static float L[44100 * 8], R[44100 * 8];
static int play(evkp_voice* v, const int* notes, int nn, int chord)
{
    evkp_init(&s, 44100.f, rom, sizeof rom);
    evkp_set_voice(&s, v);
    int at = 0;
    const int hold = 52920, rel = 26460;
    for (int k = 0; k < nn; ++k) {
        if (!chord || k == 0) for (int j = chord ? 0 : k; j < (chord ? nn : k + 1); ++j) evkp_note_on(&s, notes[j], 100);
        for (int b = 0; b < hold; b += 128) { evkp_render(&s, L + at, R + at, 128); at += 128; }
        for (int j = chord ? 0 : k; j < (chord ? nn : k + 1); ++j) evkp_note_off(&s, notes[j]);
        for (int b = 0; b < rel; b += 128) { evkp_render(&s, L + at, R + at, 128); at += 128; }
        if (chord) break;
    }
    return at;
}
int main(int argc, char** argv)
{
    FILE* f = fopen(argv[1], "rb"); fread(img, 1, sizeof img, f); fclose(f);
    f = fopen(argv[2], "rb"); size_t rn = fread(rom, 1, sizeof rom, f); fclose(f); (void)rn;
    static evkp_voice base, v;
    evkp_vf_voice(img, 0xFE00, 36, &base);                  /* Ah Choir: one sample element */
    evkp_element* e = &base.elements[0];
    for (int i = 0; i < 4; ++i) { e->ops[0].R[i] = 63; e->ops[0].L[i] = 63; }
    e->ops[0].RR[0] = e->ops[0].RR[1] = 45; e->ops[0].RL[0] = e->ops[0].RL[1] = 0;
    const int notes[3] = { 48, 60, 72 };
    char fn[600];
    for (int m = 0; m < 32; ++m) {
        v = base; v.elements[0].wmSource = 3; v.elements[0].wmWave = (uint8_t)m;
        const int n = play(&v, notes, 3, 0);
        double sq = 0; float pk = 0; int bad = 0;
        for (int i = 0; i < n; ++i) { if (!isfinite(L[i])) bad = 1; sq += L[i] * L[i]; if (fabsf(L[i]) > pk) pk = fabsf(L[i]); }
        snprintf(fn, sizeof fn, "%s/M%02d.wav", argv[3], m + 1); wav(fn, L, R, n);
        printf("M%02d rms %6.1f dB peak %.3f %s\n", m + 1, 10 * log10(sq / n + 1e-20), pk, bad ? "NaN" : "");
    }
    /* an FM element with a model under it: Dyno E.Pno's sample element on the tonewheel, a chord */
    evkp_vf_voice(img, 0xFE00, 8, &v);
    for (int k = 0; k < v.numElements; ++k) if (v.elements[k].type == EVKP_WM) { v.elements[k].wmSource = 3; v.elements[k].wmWave = 6; }
    const int chord[3] = { 60, 64, 67 };
    const int n = play(&v, chord, 3, 1);
    snprintf(fn, sizeof fn, "%s/epiano_on_tonewheel.wav", argv[3]); wav(fn, L, R, n);
    return 0;
}
