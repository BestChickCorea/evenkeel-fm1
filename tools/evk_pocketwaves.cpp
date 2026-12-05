// evk_pocketwaves: writes pocket/evkp_waves.inc, the SY77's 16 operator waves (core/WaveTables.h) as 16-bit tables for
// the pocket engine. Run it again if the waves in WaveTables.h change.  usage: evk_pocketwaves OUT.inc
#include "WaveTables.h"
#include <cmath>
#include <cstdio>
int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: %s OUT.inc\n", argv[0]); return 1; }
    FILE* f = std::fopen(argv[1], "w");
    if (!f) return 1;
    std::fprintf(f, "/* The SY77's 16 operator waves, 512 points each, full scale 32767 (made by tools/evk_pocketwaves from\n"
                    " * core/WaveTables.h; don't edit) */\nstatic const int16_t evkp_waves[%d][%d] = {\n", evk::kNumWaves, evk::kWaveLen);
    for (int w = 0; w < evk::kNumWaves; ++w) {
        std::fprintf(f, "{");
        for (int i = 0; i < evk::kWaveLen; ++i) {
            const long v = std::lround(double(evk::kWaves[w][i]) * 32767.0);
            std::fprintf(f, "%ld%s%s", v < -32767 ? -32767 : v > 32767 ? 32767 : v, i + 1 < evk::kWaveLen ? "," : "", i % 24 == 23 ? "\n" : "");
        }
        std::fprintf(f, "}%s\n", w + 1 < evk::kNumWaves ? "," : "");
    }
    std::fprintf(f, "};\n");
    std::fclose(f);
    return 0;
}
