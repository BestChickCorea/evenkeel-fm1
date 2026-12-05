// pocket_cost: what each piece of the pocket engine costs on this computer, measured one at a time with made-up
// voices (all operators sounding, some silent, a sample element with and without a filter), for the load model's
// constants in engine/evkp.c.  usage: pocket_cost POCKET.ekpr
#include "evkp.h"
#include "evkp_fx.h"
#include <string>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

static evkp_op sounding() {
    evkp_op o; std::memset(&o, 0, sizeof o);
    for (int i = 0; i < 4; ++i) { o.R[i] = 63; o.L[i] = 63; }
    o.RR[0] = o.RR[1] = 40; o.L0 = 63; o.SLP = 3; o.HT = 63; o.tl = 127; o.fpc = 1; o.shift0 = 4; o.src0 = 1;
    o.bp[0] = 0; o.bp[1] = 42; o.bp[2] = 84; o.bp[3] = 127;
    return o;
}
static evkp_voice voice(int fmOps, bool wm, bool filter) {
    evkp_voice v; std::memset(&v, 0, sizeof v);
    std::strcpy(v.name, "cost"); v.volume = 127; v.numElements = 1; v.bendRange = 2;
    evkp_element& e = v.elements[0];
    e.type = wm ? EVKP_WM : EVKP_FM; e.level = 127; e.noteHi = 127; e.velLo = 1; e.velHi = 127; e.out = 1; e.algNum = 1;
    e.pegR[0] = e.pegR[1] = e.pegR[2] = 63; e.pegRR = 63; e.pegRange = 1; e.panHold = 63; e.panLoop = 3;
    for (int f = 0; f < 2; ++f) { e.filter[f].cutoff = 127; e.filter[f].bp[1] = 42; e.filter[f].bp[2] = 84; e.filter[f].bp[3] = 127; }
    if (filter) { e.filter[0].mode = 1; e.filter[0].cutoff = 64; }
    for (int i = 0; i < 6; ++i) {
        e.ops[i] = sounding();
        if (i >= fmOps) e.ops[i].tl = 0;                       // silent
        e.ops[i].oac0 = (i == 5) ? 1 : 0;                      // the last one carries
    }
    if (wm) { e.wmWave = 25; e.ops[0].wmEg = 1; }           // Strings, looped
    return v;
}
static double nsPerElementSample(const evkp_voice& v, const std::vector<uint8_t>& rom, bool savings) {
    auto s = std::make_unique<evkp_synth>();
    evkp_init(s.get(), 44100.f, rom.data(), uint32_t(rom.size()));
    evkp_set_savings(s.get(), savings);
    evkp_set_voice(s.get(), &v);
    for (int k = 0; k < 8; ++k) evkp_note_on(s.get(), 48 + 3 * k, 100);
    static float L[128], R[128];
    for (int b = 0; b < 50; ++b) evkp_render(s.get(), L, R, 128);
    evkp_stats st; evkp_take_stats(s.get(), &st);
    const int blocks = 44100 * 3 / 128;
    double best = 1e30;
    for (int rep = 0; rep < 9; ++rep) {
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) evkp_render(s.get(), L, R, 128);
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
        evkp_take_stats(s.get(), &st);
        const double per = ns / double(st.fmElementSamples + st.sampleElementSamples);
        if (per < best) best = per;
    }
    return best;
}
// --fx: each effect type alone (Mod 1 or Rev 1 in mode 1), ns a sample, written as engine/evkp_fx_cost.inc. A
// reverb-unit type is timed twice: delays in the middle of their range (the full rate, where it fits) and at their
// largest (half the rate, where they don't fit); the reverbs proper run at half the rate either way.
static double fxNs(const uint8_t* b, int* half) {
    static evkp_fx fx; evkp_fx_init(&fx, 44100.f); evkp_fx_set(&fx, b);
    *half = evkp_fx_unit_half(&fx, 0);
    static float g[4][128], L[128], R[128];
    uint32_t r = 1;
    for (auto& c : g) for (float& x : c) { r = r * 1664525u + 1013904223u; x = float(r >> 8) / 16777216.f - 0.5f; }
    const float* gp[4] = { g[0], g[1], g[2], g[3] };
    for (int k = 0; k < 200; ++k) evkp_fx_process(&fx, gp, L, R, 128);
    double best = 1e30;
    for (int rep = 0; rep < 7; ++rep) {
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 1000; ++k) evkp_fx_process(&fx, gp, L, R, 128);
        best = std::min(best, std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / 128000.0);
    }
    return best;
}
static int fxCosts(const char* out) {
    const uint8_t none[29] = { 1 };
    int h; const double base = fxNs(none, &h);         // the rack itself with every unit Through
    std::string mod = "static const float kCostMod[5] = {0", rev = "static const float kCostRev[41] = {0", revh = "static const float kCostRevHalf[41] = {0";
    char t[32];
    for (int k = 1; k <= 4; ++k) {
        uint8_t b[29] = { 1 }; b[1] = uint8_t(k); b[2] = 50; b[3] = 100; b[4] = 20; b[5] = 50; b[6] = 30; b[7] = 40;
        std::snprintf(t, sizeof t, ", %.0f", std::max(0.0, fxNs(b, &h) - base)); mod += t;
    }
    for (int k = 1; k <= 40; ++k) {
        for (int big = 0; big < 2; ++big) {
            uint8_t b[29] = { 1 }; b[15] = uint8_t(k); b[16] = 50; b[17] = 100;
            b[18] = uint8_t(big ? 75 : 20); b[19] = uint8_t(big ? 75 : 20); b[20] = uint8_t(big ? 38 : 30);
            if (k == 15) { b[18] = uint8_t(big ? 27 : 10); b[19] = 40; b[20] = 0; }
            if (k >= 16 && k <= 21) { b[18] = uint8_t(big ? 27 : 10); b[19] = 14; b[20] = uint8_t(big ? 50 : 10); }
            const double ns = std::max(0.0, fxNs(b, &h) - base);
            std::snprintf(t, sizeof t, ", %.0f", ns);
            if (!big) rev += t; else revh += t;
        }
    }
    std::FILE* f = std::fopen(out, "w");
    if (!f) return 1;
    std::fprintf(f, "/* written by tools/pocket_cost --fx: ns a sample for each effect type on the desktop computer the load model is\n"
                    " * scaled from (each unit alone, less the rack's own %.0f ns); the reverb-unit types twice: at the full rate where\n"
                    " * their delays fit, and at half the rate */\n", base);
    std::fprintf(f, "#define EVKP_FX_RACK_NS %.1ff\n%s};\n%s};\n%s};\n", base, mod.c_str(), rev.c_str(), revh.c_str());
    std::fclose(f);
    std::printf("rack %.0f ns\n%s}\n%s}\n%s}\n", base, mod.c_str(), rev.c_str(), revh.c_str());
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 2 && !std::strcmp(argv[1], "--fx")) return fxCosts(argv[2]);
    if (argc < 2) { std::fprintf(stderr, "usage: %s POCKET.ekpr\n", argv[0]); return 1; }
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), {});
    const double fm6 = nsPerElementSample(voice(6, false, false), rom, true);
    const double fm3 = nsPerElementSample(voice(3, false, false), rom, true);
    const double fm6f = nsPerElementSample(voice(6, false, true), rom, true);
    const double wm = nsPerElementSample(voice(0, true, false), rom, true);
    const double wmf = nsPerElementSample(voice(0, true, true), rom, true);
    const double op = (fm6 - fm3) / 3, base = fm6 - 6 * op, filt = ((fm6f - fm6) + (wmf - wm)) / 2;
    std::printf("FM element, 6 operators: %.1f ns a sample; 3 sounding: %.1f -> an operator %.1f, the element's own %.1f\n", fm6, fm3, op, base);
    std::printf("sample element: %.1f ns; a filter: %.1f ns (FM %.1f, sample %.1f)\n", wm, filt, fm6f - fm6, wmf - wm);
    std::printf("typical FM element (6 operators and a filter): %.1f ns\n", fm6 + filt);
    return 0;
}
