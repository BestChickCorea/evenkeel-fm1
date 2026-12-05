/* make_bank OUT.ekpb IMAGE...: the voices (64 an image) and multis (16 an image) of SY77 memory images as a bank
 * (EKPB 3) for the web bench: "EKPB" 3 0, u16 voices, u16 voice size, u16 multis, then the evkp_voice and evkp_multi
 * structs as the engine holds them (the same layout in wasm32 and here: checked by size) */
#include <stdio.h>
#include <string.h>
#include "../engine/evkp_vf.h"
static uint8_t img[0x10400];
static evkp_voice v[256]; static evkp_multi mu[64];
int main(int argc, char** argv)
{
    int nv = 0, nm = 0;
    for (int a = 2; a < argc; ++a) {
        FILE* f = fopen(argv[a], "rb"); if (!f) return 1; memset(img, 0, sizeof img); fread(img, 1, sizeof img, f); fclose(f);
        for (int k = 0; k < 64; ++k) if (evkp_vf_voice(img, 0xFE00, k, &v[nv])) ++nv;
        for (int k = 0; k < 16; ++k) {
            if (!evkp_vf_multi(img, 0xFE00, k, &mu[nm])) continue;
            for (int p = 0; p < 16; ++p) if (mu[nm].parts[p].voice != 0xFFFF) mu[nm].parts[p].voice = (uint16_t)(mu[nm].parts[p].voice + (a - 2) * 64);
            ++nm;
        }
    }
    FILE* f = fopen(argv[1], "wb");
    uint8_t h[12] = { 'E', 'K', 'P', 'B', 3, 0, (uint8_t)nv, (uint8_t)(nv >> 8), (uint8_t)sizeof(evkp_voice), (uint8_t)(sizeof(evkp_voice) >> 8), (uint8_t)nm, (uint8_t)(nm >> 8) };
    fwrite(h, 1, 12, f); fwrite(v, sizeof *v, (size_t)nv, f); fwrite(mu, sizeof *mu, (size_t)nm, f); fclose(f);
    printf("%d voices (%zu bytes each), %d multis (%zu)\n", nv, sizeof(evkp_voice), nm, sizeof(evkp_multi));
    return 0;
}
