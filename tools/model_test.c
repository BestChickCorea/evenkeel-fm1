/* model_test OUTDIR: each model engine, at a few settings and notes, into raw float files for analysis
 * (OUTDIR/<name>_<note>.f32, 2 s at 44100) */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../engine/evkp_models.h"
typedef struct { const char* name; int type; uint8_t set[12]; } preset;
static const preset P[] = {
    { "pluck_nylon", 0, { 50, 70, 60, 40, 20, 0 } },
    { "pluck_steel", 0, { 100, 90, 25, 25, 60, 0 } },
    { "organ_jazz", 1, { 8, 8, 8, 0, 0, 0, 0, 0, 0, 2, 70, 10 } },
    { "organ_full", 1, { 8, 8, 8, 8, 8, 8, 8, 8, 8, 0, 40, 20 } },
    { "pipes_principal", 1, { 0, 0, 8, 6, 0, 4, 0, 0, 0, 0, 60, 64 } },
    { "modal_marimba", 2, { 0, 70, 60, 30, 40, 64, 0, 0 } },
    { "modal_bell", 2, { 2, 110, 30, 40, 90, 64, 0, 10 } },
    { "modal_glass_bowed", 2, { 3, 100, 40, 30, 60, 64, 50, 0 } },
    { "scan_soft", 3, { 40, 30, 20, 40, 60, 60, 0, 20 } },
    { "formant_a_tenor", 4, { 0, 1, 10, 64, 64, 60, 20 } },
    { "formant_o_bass", 4, { 96, 0, 20, 64, 64, 40, 20 } },
};
int main(int argc, char** argv)
{
    const float sr = 44100.f; static float buf[88200];
    const int notes[3] = { 36, 60, 84 };
    for (unsigned p = 0; p < sizeof P / sizeof *P; ++p)
        for (int k = 0; k < 3; ++k) {
            evkp_model m;
            const float hz = 440.f * powf(2.f, (notes[k] - 69) / 12.f);
            evkp_model_start(&m, P[p].type, P[p].set, sr, hz, 100, 12345u * (unsigned)(k + 1));
            int silentAt = -1;
            for (int i = 0; i < 88200; ++i) { buf[i] = evkp_model_next(&m); if (silentAt < 0 && evkp_model_silent(&m)) silentAt = i; }
            char fn[512]; snprintf(fn, sizeof fn, "%s/%s_%d.f32", argv[1], P[p].name, notes[k]);
            FILE* f = fopen(fn, "wb"); fwrite(buf, 4, 88200, f); fclose(f);
            printf("%s %d silent_at %d\n", P[p].name, notes[k], silentAt);
        }
    printf("sizeof(evkp_model) %zu\n", sizeof(evkp_model));
    return 0;
}
