// pocket_test: the pocket wave ROM (core/PocketRom) - its codec, its resampler, and that a ROM built from the
// stand-in waves fits its budget, unpacks, and keeps each wave's loop and level.
#include "PocketRom.h"
#include <cmath>
#include <algorithm>
#include <cstdio>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

int main() {
    using namespace evk::pocket;
    const double pi = 3.14159265358979323846;
    // the codec: a 440 Hz sine at -6 dB comes back within about -30 dB
    {
        AdpcmState e, d; double err = 0, sig = 0;
        for (int i = 0; i < 22050; ++i) {
            const float x = 0.5f * float(std::sin(2 * pi * 440 * i / 22050.0));
            const float y = adpcmDecode(adpcmEncode(x, e), d);
            if (i > 100) { err += double(y - x) * (y - x); sig += double(x) * x; }
        }
        const double snr = 10 * std::log10(sig / err);
        std::printf("ADPCM: sine at -6 dB, SNR %.1f dB\n", snr);
        CHECK(snr > 25, "ADPCM SNR %.1f dB", snr);
    }
    // the resampler: 1 kHz at 44.1 kHz to 22.05 kHz keeps its level; 15 kHz is filtered out
    {
        for (double f : { 1000.0, 15000.0 }) {
            std::vector<float> x(44100);
            for (size_t i = 0; i < x.size(); ++i) x[i] = float(std::sin(2 * pi * f * double(i) / 44100.0));
            const auto y = resample(x, 0.5);
            double ss = 0; for (size_t i = 2000; i < y.size() - 2000; ++i) ss += double(y[i]) * y[i];
            const double db = 10 * std::log10(ss / double(y.size() - 4000) * 2 + 1e-30);
            std::printf("resample %5.0f Hz to 22.05 kHz: %.1f dB\n", f, db);
            if (f < 5000) CHECK(std::abs(db) < 0.3, "passband %.2f dB", db); else CHECK(db < -60, "stopband %.1f dB", db);
        }
    }
    // a whole ROM from the stand-ins
    evk::WaveBank bank;
    for (int kb : { 128, 256, -256 }) {          // -256: 256 KB, three recordings allowed for the Strings wave (26)
        Settings s; s.budgetBytes = std::abs(kb) * 1024;
        if (kb < 0) { s.zones = 3; s.zoneWaves = { 26 }; }
        std::vector<WaveInfo> info;
        const auto rom = build(bank, s, &info);
        std::vector<evk::WaveZone> zones; std::vector<int> numbers;
        const bool ok = decode(rom, zones, numbers, false);
        std::printf("%d KB budget: %zu bytes, %zu waves\n", kb, rom.size(), zones.size());
        CHECK(ok, "it doesn't unpack");
        CHECK(int(rom.size()) <= s.budgetBytes, "%zu bytes over a %d budget", rom.size(), s.budgetBytes);
        // (the stand-in waves have one recording each, so the extra recordings come only from a folder of them)
        CHECK(zones.size() >= 124, "%zu recordings, fewer than the 124 waves", zones.size());
        int loops = 0;
        for (size_t k = 0; k < zones.size() && k < info.size(); ++k) {
            const auto& z = zones[k];
            CHECK(int(z.data.size()) == info[k].samples, "wave %d: %zu samples, not %d", numbers[k], z.data.size(), info[k].samples);
            if (z.loopStart >= 0) {
                ++loops;
                CHECK(z.loopEnd > z.loopStart + 15 && z.loopEnd == int(z.data.size()), "wave %d: loop %d-%d", numbers[k], z.loopStart, z.loopEnd);
                // the jump from the loop's end to its start is no bigger than the steps around it
                const float jump = std::abs(z.data[size_t(z.loopStart)] - z.data[size_t(z.loopEnd - 1)]);
                float step = 1e-4f;
                for (int i = z.loopStart; i < z.loopEnd - 1; ++i) step = std::max(step, std::abs(z.data[size_t(i + 1)] - z.data[size_t(i)]));
                CHECK(jump <= step * 1.5f, "wave %d: loop jump %.3f against steps of %.3f", numbers[k], jump, step);
            }
            // the level comes back: RMS within 2 dB of the stand-in's
            // (against the recording it kept, over the time it kept)
            const evk::WaveSet* set = numbers[k] > 112 ? bank.card(numbers[k] - 113) : bank.preset(numbers[k] - 1);
            const evk::WaveZone* src = &set->zones.front();
            for (auto& c : set->zones) if (std::abs(c.rootNote - z.rootNote) < std::abs(src->rootNote - z.rootNote)) src = &c;
            // (at the rate it was given: what the lower rate leaves out is the bargain, not a fault; and the first 80%,
            // before any fade)
            auto ref = resample(src->data, z.rate / src->rate);
            // (an attack longer than its share is cut and joined to the original loop: compare the same pieces)
            const int srcLoop = src->loopStart >= 0 ? int(src->loopStart * z.rate / src->rate) : -1;
            if (z.loopStart >= 0 && srcLoop > z.loopStart + 2 && srcLoop < int(ref.size())) {
                std::vector<float> joined(ref.begin(), ref.begin() + z.loopStart);
                joined.insert(joined.end(), ref.begin() + srcLoop, ref.end());
                ref = std::move(joined);
            }
            const size_t keep = std::min(ref.size(), z.data.size()) * 8 / 10;
            double sIn = 0, sOut = 0;
            for (size_t i = 0; i < keep; ++i) { sIn += double(ref[i]) * ref[i]; sOut += double(z.data[i]) * z.data[i]; }
            const double rIn = std::sqrt(sIn / double(std::max<size_t>(1, keep))), rOut = std::sqrt(sOut / double(std::max<size_t>(1, keep)));
            if (rIn > 0.01) CHECK(std::abs(20 * std::log10(rOut / rIn)) < 2.0, "wave %d: level %.1f dB off", numbers[k], 20 * std::log10(rOut / rIn));
        }
        std::printf("  %d looped\n", loops);
    }
    if (fails) { std::printf("%d pocket ROM checks failed\n", fails); return 1; }
    std::printf("all pocket ROM tests passed\n");
    return 0;
}
