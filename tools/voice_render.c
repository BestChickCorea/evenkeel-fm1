/* voice_render IMAGE ROM INDEX NOTE OUT.wav: one voice of an SY77 image, one note 1.5 s held + 1 s, dry
 * (DRIVE=0-127 CRUSH=0-7 TAP=0-2 SRC WAVE in the environment: on its sample elements) */
#include <stdio.h>
#include <stdlib.h>
#include "../engine/evkp_vf.h"
static uint8_t img[0x10400], rom[2 << 20];
static evkp_synth s; static evkp_voice v; static float L[44100 * 3], R[44100 * 3];
int main(int c, char** a)
{
    FILE* f = fopen(a[1], "rb"); fread(img, 1, sizeof img, f); fclose(f);
    f = fopen(a[2], "rb"); size_t rn = fread(rom, 1, sizeof rom, f); fclose(f);
    if (!evkp_vf_voice(img, 0xFE00, atoi(a[3]), &v)) { puts("no voice"); return 1; }
    for (int e = 0; e < v.numElements; ++e)                       /* DRIVE CRUSH TAP: character on every sample element */
        if (v.elements[e].type == EVKP_WM) {
            if (getenv("DRIVE")) v.elements[e].drive = (uint8_t)atoi(getenv("DRIVE"));
            if (getenv("CRUSH")) v.elements[e].crush = (uint8_t)atoi(getenv("CRUSH"));
            if (getenv("TAP")) v.elements[e].tap = (uint8_t)atoi(getenv("TAP"));
            if (getenv("SRC")) v.elements[e].wmSource = (int8_t)atoi(getenv("SRC"));
            if (getenv("WAVE")) v.elements[e].wmWave = (uint8_t)atoi(getenv("WAVE"));
        }
    evkp_init(&s, 44100.f, rom, (uint32_t)rn); evkp_set_voice(&s, &v);
    int n = 0, note = atoi(a[4]);
    evkp_note_on(&s, note, 100);
    for (; n < 66150; n += 128) evkp_render(&s, L + n, R + n, 128);
    evkp_note_off(&s, note);
    for (; n < 110250; n += 128) evkp_render(&s, L + n, R + n, 128);
    f = fopen(a[5], "wb"); int sr = 44100, bytes = n * 4, x;
    fwrite("RIFF", 1, 4, f); x = 36 + bytes; fwrite(&x, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); x = 16; fwrite(&x, 4, 1, f);
    short h[2] = { 1, 2 }; fwrite(h, 2, 2, f); fwrite(&sr, 4, 1, f); x = sr * 4; fwrite(&x, 4, 1, f); h[0] = 4; h[1] = 16; fwrite(h, 2, 2, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (int i = 0; i < n; ++i) { float q[2] = { L[i], R[i] }; for (int k = 0; k < 2; ++k) { float y = q[k] * 32767.f; y = y > 32767 ? 32767 : y < -32768 ? -32768 : y; short z = (short)y; fwrite(&z, 2, 1, f); } }
    fclose(f); return 0;
}
