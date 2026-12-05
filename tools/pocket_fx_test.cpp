// pocket_fx_test: the FM1's effects (engine/evkp_fx) against Evenkeel's (core/Effects), the same sound into both.
// Every distinct effect setting on the disks (voices and multis), and every type on its own at middling settings:
// a test sound (two chords and a noise burst, each output group its own, 1.2 s) and its tail (6 s), at 44.1 kHz.
// For each: the level difference overall and in the tail, the largest 50 ms gap, and which reverb units ran at half
// the rate. Exit 1 if any setting is more than 1.5 dB off overall.
// usage: pocket_fx_test DISK.T0x [DISK.T0x ...] [--wav DIR] [--light]   (DIR: both renders of each setting, for listening)
#include "Effects.h"
#include "VoiceFileDisk.h"
#include "Utf8Path.h"
#include "evkp_fx.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include <xmmintrin.h>
#include <pmmintrin.h>

namespace {
int gQuality = EVKP_FX_FULL;     // --light: the FM1 rack at Light (its level held to Evenkeel's as Full's is)
constexpr int kSr = 44100, kBlock = 128;
constexpr double kOn = 1.2, kLen = 7.2;

struct Groups { std::vector<float> g[4]; };
Groups testSound() {
    Groups s; const size_t n = size_t(kLen * kSr);
    for (auto& v : s.g) v.assign(n, 0.f);
    const double f1[3] = { 220.0, 277.18, 329.63 }, f2[3] = { 110.0, 164.81, 440.0 };
    uint32_t rng = 1;
    for (size_t i = 0; i < size_t(kOn * kSr); ++i) {
        const double t = double(i) / kSr, env = std::exp(-t * 1.5) * std::min(1.0, t * 200);
        double a = 0, b = 0, c = 0, d = 0;
        for (int k = 0; k < 3; ++k) {
            const double p1 = std::fmod(f1[k] * t, 1.0), p2 = std::fmod(f2[k] * t * 1.003, 1.0);
            a += 2 * p1 - 1; b += 2 * std::fmod(f1[k] * 1.004 * t, 1.0) - 1;
            c += 2 * p2 - 1; d += std::sin(2 * M_PI * f2[k] * t);
        }
        rng = rng * 1664525u + 1013904223u;
        // (a burst of noise rolled off above 5 kHz, like most played sounds: white noise would be half above 11 kHz,
        // where the half-rate units stop)
        static double lp = 0;
        lp += 0.51 * (((t > 0.6 && t < 0.65) ? (double(rng >> 8) / 8388608.0 - 1.0) * 0.9 : 0) - lp);
        const double noise = lp;
        s.g[0][i] = float(0.08 * env * a + noise); s.g[1][i] = float(0.08 * env * b + noise);
        s.g[2][i] = float(0.08 * env * c); s.g[3][i] = float(0.08 * env * d);
    }
    return s;
}

void renderEvk(const uint8_t* b, const Groups& in, std::vector<float>& L, std::vector<float>& R) {
    evk::EffectRack rack; rack.prepare(kSr, kBlock); rack.set(evk::decodeEffects(b));
    const size_t n = in.g[0].size();
    L.assign(n, 0.f); R.assign(n, 0.f);
    std::vector<float> o(4 * kBlock);
    for (size_t p = 0; p < n; p += kBlock) {
        const int m = int(std::min<size_t>(kBlock, n - p));
        const float* g[4] = { in.g[0].data() + p, in.g[1].data() + p, in.g[2].data() + p, in.g[3].data() + p };
        rack.process(g, o.data(), o.data() + kBlock, o.data() + 2 * kBlock, o.data() + 3 * kBlock, m);
        for (int i = 0; i < m; ++i) { L[p + size_t(i)] = o[size_t(i)] + o[size_t(2 * kBlock + i)]; R[p + size_t(i)] = o[size_t(kBlock + i)] + o[size_t(3 * kBlock + i)]; }
    }
}
double gSeconds = 0;
void renderFm1(const uint8_t* b, const Groups& in, std::vector<float>& L, std::vector<float>& R, int half[2]) {
    static evkp_fx fx;
    evkp_fx_init(&fx, float(kSr)); evkp_fx_quality(&fx, gQuality); evkp_fx_set(&fx, b);
    half[0] = evkp_fx_unit_half(&fx, 0); half[1] = evkp_fx_unit_half(&fx, 1);
    const size_t n = in.g[0].size();
    L.assign(n, 0.f); R.assign(n, 0.f);
    if (std::getenv("FX_FTZ")) { _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON); _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON); }
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t p = 0; p < n; p += kBlock) {
        const int m = int(std::min<size_t>(kBlock, n - p));
        const float* g[4] = { in.g[0].data() + p, in.g[1].data() + p, in.g[2].data() + p, in.g[3].data() + p };
        evkp_fx_process(&fx, g, L.data() + p, R.data() + p, m);
    }
    // compared as heard, so without the half-rate units' 0.7 ms: moved back by it
    const size_t lat = size_t(evkp_fx_latency(&fx));
    if (lat) { L.erase(L.begin(), L.begin() + long(lat)); R.erase(R.begin(), R.begin() + long(lat)); L.resize(n, 0.f); R.resize(n, 0.f); }
    gSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_OFF); _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_OFF);
}
double db(double e) { return 10 * std::log10(e + 1e-20); }
double energy(const std::vector<float>& L, const std::vector<float>& R, size_t from, size_t to) {
    double e = 0; for (size_t i = from; i < to && i < L.size(); ++i) e += double(L[i]) * L[i] + double(R[i]) * R[i]; return e;
}
double worstGap(const std::vector<float>& L1, const std::vector<float>& R1, const std::vector<float>& L2, const std::vector<float>& R2) {
    const size_t w = 2205;
    std::vector<double> a, b; double peak = 0;
    for (size_t p = 0; p + w <= L1.size(); p += w) { a.push_back(energy(L1, R1, p, p + w)); b.push_back(energy(L2, R2, p, p + w)); peak = std::max(peak, a.back()); }
    double worst = 0;
    for (size_t k = 0; k < a.size(); ++k) if (a[k] > peak * 1e-4) worst = std::max(worst, std::abs(db(a[k]) - db(b[k])));
    return worst;
}
void writeWav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R) {
    std::ofstream o(evk::u8path(path), std::ios::binary);
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) o.put(char((v >> (8 * i)) & 255)); };
    auto u16 = [&](unsigned v) { o.put(char(v & 255)); o.put(char((v >> 8) & 255)); };
    const uint32_t data = uint32_t(L.size() * 4);
    o.write("RIFF", 4); u32(36 + data); o.write("WAVEfmt ", 8); u32(16); u16(1); u16(2); u32(kSr); u32(kSr * 4); u16(4); u16(16);
    o.write("data", 4); u32(data);
    for (size_t i = 0; i < L.size(); ++i)
        for (float v : { L[i], R[i] }) u16(unsigned(uint16_t(int16_t(std::clamp(std::lround(double(v) * 32767.0), -32767L, 32767L)))));
}
std::string describe(const uint8_t* b) {
    const auto e = evk::decodeEffects(b);
    std::string s = "mode " + std::to_string(e.mode) + ": ";
    for (int u = 0; u < 2; ++u) s += evk::fxTypeName(false, e.mod[u].type) + " / ";
    for (int u = 0; u < 2; ++u) s += evk::fxTypeName(true, e.rev[u].type) + (u ? "" : " / ");
    return s;
}
} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> disks; std::string wavDir;
    std::vector<std::vector<uint8_t>> only;      // --bytes HEX: just these settings (58 hex digits each)
    for (int a = 1; a < argc; ++a) {
        if (!std::strcmp(argv[a], "--wav") && a + 1 < argc) wavDir = argv[++a];
        else if (!std::strcmp(argv[a], "--light")) gQuality = EVKP_FX_LIGHT;
        else if (!std::strcmp(argv[a], "--bytes") && a + 1 < argc) {
            std::vector<uint8_t> v; const char* h = argv[++a];
            for (int i = 0; i < 29 && h[2 * i] && h[2 * i + 1]; ++i) { char t[3] = { h[2 * i], h[2 * i + 1], 0 }; v.push_back(uint8_t(std::strtol(t, nullptr, 16))); }
            v.resize(29, 0); only.push_back(v);
        } else disks.push_back(argv[a]);
    }
    // the settings: every distinct one on the disks (with who uses it), then each type alone
    std::vector<std::vector<uint8_t>> sets; std::vector<std::string> who;
    std::map<std::vector<uint8_t>, size_t> seen;
    auto add = [&](const uint8_t* b, const std::string& name) {
        std::vector<uint8_t> v(b, b + 29); v[0] = uint8_t(std::min<int>(v[0], 3)); v[27] &= 1; v[28] &= 1;
        if (v[0] == 0) return;                            // off: nothing to compare
        auto it = seen.find(v);
        if (it == seen.end()) { seen[v] = sets.size(); sets.push_back(v); who.push_back(name); }
        else if (who[it->second].size() < 60) who[it->second] += ", " + name;
    };
    for (auto& path : disks) {
        evk::DiskImage d; std::string err;
        if (!evk::DiskImage::load(path, d, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        // (the raw records: the effect bytes as stored; voice record byte 11, multi record byte 20)
        for (auto& v : d.voices) if (v.decoded) {
            uint8_t b[29]; const auto& e = v.effects;
            b[0] = uint8_t(e.mode);
            for (int u = 0; u < 2; ++u) {
                uint8_t* m = b + 1 + 7 * u; m[0] = uint8_t(e.mod[u].type); m[1] = uint8_t(e.mod[u].balance); m[2] = uint8_t(e.mod[u].level);
                for (int i = 0; i < 4; ++i) m[3 + i] = uint8_t(e.mod[u].p[i]);
                uint8_t* r = b + 15 + 6 * u; r[0] = uint8_t(e.rev[u].type); r[1] = uint8_t(e.rev[u].balance); r[2] = uint8_t(e.rev[u].level);
                for (int i = 0; i < 3; ++i) r[3 + i] = uint8_t(e.rev[u].p[i]);
            }
            b[27] = e.mix1; b[28] = e.mix2;
            add(b, v.name);
        }
        for (auto& m : d.multis) {
            uint8_t b[29]; const auto& e = m.effects;
            b[0] = uint8_t(e.mode);
            for (int u = 0; u < 2; ++u) {
                uint8_t* q = b + 1 + 7 * u; q[0] = uint8_t(e.mod[u].type); q[1] = uint8_t(e.mod[u].balance); q[2] = uint8_t(e.mod[u].level);
                for (int i = 0; i < 4; ++i) q[3 + i] = uint8_t(e.mod[u].p[i]);
                uint8_t* r = b + 15 + 6 * u; r[0] = uint8_t(e.rev[u].type); r[1] = uint8_t(e.rev[u].balance); r[2] = uint8_t(e.rev[u].level);
                for (int i = 0; i < 3; ++i) r[3 + i] = uint8_t(e.rev[u].p[i]);
            }
            b[27] = e.mix1; b[28] = e.mix2;
            add(b, "multi " + m.name);
        }
    }
    if (!only.empty()) { sets = only; who.assign(only.size(), "given"); seen.clear(); }
    const size_t fromDisks = sets.size();
    // each type alone: the unit in group 1's chain (mode 1), balance 50, level 100, parameters in the middle of
    // their range, and the delays and rooms at their largest (so the half-rate rule is exercised)
    for (int rev = 0; rev < 2 && only.empty(); ++rev)
        for (int t = 1; t < evk::fxTypeCount(rev); ++t) {
            uint8_t b[29] = { 1 };
            uint8_t* u = rev ? b + 15 : b + 1;
            u[0] = uint8_t(t); u[1] = 50; u[2] = 100;
            for (int i = 0; i < (rev ? 3 : 4); ++i) {
                const int mx = evk::fxParamMax(rev, t, i);
                const std::string name = evk::fxParamName(rev, t, i);
                const bool big = name.find("elay") != std::string::npos || name.find("Room") != std::string::npos;
                u[3 + i] = uint8_t(mx >= 127 ? 0 : big ? mx : mx / 2);
            }
            sets.emplace_back(b, b + 29);
            who.push_back(std::string("type alone: ") + evk::fxTypeName(rev, t));
        }

    const Groups in = testSound();
    const size_t tail = size_t(kOn * kSr);
    int bad = 0; double worstAll = 0, sumAbs = 0;
    std::vector<float> eL, eR, fL, fR;
    for (size_t k = 0; k < sets.size(); ++k) {
        const uint8_t* b = sets[k].data();
        int half[2];
        renderEvk(b, in, eL, eR);
        renderFm1(b, in, fL, fR, half);
        const double all = db(energy(fL, fR, 0, fL.size())) - db(energy(eL, eR, 0, eL.size()));
        const double eTail = energy(eL, eR, tail, eL.size()), fTail = energy(fL, fR, tail, fL.size());
        const double tl = eTail > energy(eL, eR, 0, eL.size()) * 1e-4 ? db(fTail) - db(eTail) : 0.0;
        const double gap = worstGap(eL, eR, fL, fR);
        sumAbs += std::abs(all); worstAll = std::max(worstAll, std::abs(all));
        if (std::abs(all) > 1.5) ++bad;
        if (std::getenv("FX_HEX")) { for (int i = 0; i < 29; ++i) std::printf("%02x", b[i]); std::printf(" "); }
        std::printf("%3zu %s  overall %+5.2f dB  tail %+5.2f dB  worst 50 ms %4.1f dB%s%s   [%s]\n", k + 1, describe(b).c_str(), all, tl, gap,
                    half[0] ? "  Rev1 half" : "", half[1] ? "  Rev2 half" : "", who[k].c_str());
        if (!wavDir.empty()) {
            char nm[32]; std::snprintf(nm, sizeof nm, "%03zu", k + 1);
            writeWav(wavDir + "/" + nm + "-evk.wav", eL, eR); writeWav(wavDir + "/" + nm + "-fm1.wav", fL, fR);
        }
    }
    std::printf("%zu settings (%zu from the disks): mean |overall| %.2f dB, worst %.2f dB, %d over 1.5 dB; FM1 effects %.0f ns a sample here\n",
                sets.size(), fromDisks, sumAbs / double(sets.size()), worstAll, bad, gSeconds * 1e9 / (double(sets.size()) * kLen * kSr));
    std::printf("memory: %zu bytes of effects state\n", sizeof(evkp_fx));
    return bad ? 1 : 0;
}
