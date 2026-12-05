// fac_fit: one factory voice of our own, aimed at a recording of the SY77's preset of the same kind.
//
// What comes from Yamaha's preset (the dump): its structure only, as decided: the voice mode (which elements, mono or
// poly), each FM element's algorithm (the operator wiring), each sample element's wave and filter types, each
// element's key and velocity range and output groups, and the effect routing and unit types. Every value (levels,
// frequencies, envelopes, filters, LFOs, effect settings) starts from Evenkeel's own fresh elements and is then tuned,
// here, until the voice sounds like the recording. No value is read from the dump.
//
// How it tunes: the voice plays the recording's own phrase in Evenkeel's engine on the FM1's waves; the two are
// compared as log-mel spectrograms (48 bands, 20 ms steps, both channels), and a separable CMA-ES (an evolution
// strategy) moves the values, two renders at a time.
//
// usage: fac_fit DUMP.syx SLOT(0-63) REC_PREFIX WAVE_FOLDER OUT_PREFIX [--evals N] [--seed S] [--name "Name"]
//   REC_PREFIX.wav / .ev from prep.py; OUT_PREFIX.syx (the voice, as SysEx), OUT_PREFIX.wav (its render),
//   OUT_PREFIX.txt (the values and how close it got). Also renders Yamaha's own voice in Evenkeel as a yardstick
//   (how close Evenkeel itself gets to the recording: the best a fit could hope for), OUT_PREFIX-ref.wav.
#include "FmAlgorithms.h"
#include "FmEngine.h"
#include "WmWaves.h"
#include "Effects.h"
#include "evkp_fx.h"
#include "EvenkeelBank.h"
#include "SysEx.h"
#include "VoiceFileDisk.h"
#include "Utf8Path.h"
#include "VoiceJobs.h"
#include "VoiceParams.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace evk;

namespace {

constexpr int kSr = 24000, kFrame = 1024, kHop = 480, kBands = 48;

// ------------------------------------------------------------------ audio in and out
bool readWav16(const std::string& path, std::vector<float>& L, std::vector<float>& R) {
    std::ifstream f(u8path(path), std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
    if (b.size() < 44) return false;
    size_t p = 12;
    while (p + 8 <= b.size()) {
        const uint32_t len = uint32_t(b[p + 4] | b[p + 5] << 8 | b[p + 6] << 16 | uint32_t(b[p + 7]) << 24);
        if (!std::memcmp(&b[p], "data", 4)) {
            const size_t n = std::min<size_t>(len, b.size() - p - 8) / 4;
            L.resize(n); R.resize(n);
            for (size_t i = 0; i < n; ++i) {
                const uint8_t* s = &b[p + 8 + 4 * i];
                L[i] = float(int16_t(s[0] | s[1] << 8)) / 32768.f; R[i] = float(int16_t(s[2] | s[3] << 8)) / 32768.f;
            }
            return true;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}
void writeWav16(const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int sr) {
    std::ofstream o(u8path(path), std::ios::binary);
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) o.put(char((v >> (8 * i)) & 255)); };
    auto u16 = [&](unsigned v) { o.put(char(v & 255)); o.put(char((v >> 8) & 255)); };
    const uint32_t data = uint32_t(L.size() * 4);
    o.write("RIFF", 4); u32(36 + data); o.write("WAVEfmt ", 8); u32(16); u16(1); u16(2); u32(uint32_t(sr)); u32(uint32_t(sr) * 4); u16(4); u16(16);
    o.write("data", 4); u32(data);
    for (size_t i = 0; i < L.size(); ++i)
        for (float v : { L[i], R[i] }) u16(unsigned(uint16_t(int16_t(std::clamp(std::lround(double(v) * 32767.0), -32767L, 32767L)))));
}
struct Ev { double t; int status, d1, d2; };

// ------------------------------------------------------------------ the comparison
struct Mel {
    std::vector<float> window;
    std::vector<std::vector<std::pair<int, float>>> bands;    // per band: (bin, weight)
    Mel() {
        window.resize(kFrame);
        for (int i = 0; i < kFrame; ++i) window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * M_PI * i / kFrame));
        auto mel = [](double f) { return 2595.0 * std::log10(1 + f / 700.0); };
        auto inv = [](double m) { return 700.0 * (std::pow(10.0, m / 2595.0) - 1); };
        const double lo = mel(40), hi = mel(11000);
        bands.resize(kBands);
        for (int b = 0; b < kBands; ++b) {
            const double f0 = inv(lo + (hi - lo) * b / (kBands + 1)), f1 = inv(lo + (hi - lo) * (b + 1) / (kBands + 1)), f2 = inv(lo + (hi - lo) * (b + 2) / (kBands + 1));
            for (int k = 1; k < kFrame / 2; ++k) {
                const double f = double(k) * kSr / kFrame;
                const double w = f < f0 || f > f2 ? 0 : f < f1 ? (f - f0) / (f1 - f0) : (f2 - f) / (f2 - f1);
                if (w > 0) bands[size_t(b)].push_back({ k, float(w) });
            }
        }
    }
    static void fft(std::vector<std::complex<float>>& X) {
        const size_t N = X.size();
        for (size_t i = 1, j = 0; i < N; ++i) { size_t bit = N >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(X[i], X[j]); }
        for (size_t len = 2; len <= N; len <<= 1) {
            const std::complex<float> wl = std::polar(1.f, float(-2 * M_PI / double(len)));
            for (size_t i = 0; i < N; i += len) { std::complex<float> w(1); for (size_t k = 0; k < len / 2; ++k) { const auto t = X[i + k + len / 2] * w; X[i + k + len / 2] = X[i + k] - t; X[i + k] += t; w *= wl; } }
        }
    }
    // dB per (frame, band), frames x kBands
    std::vector<float> spec(const std::vector<float>& x) const {
        const size_t frames = x.size() > size_t(kFrame) ? (x.size() - kFrame) / kHop + 1 : 0;
        std::vector<float> out(frames * kBands);
        std::vector<std::complex<float>> X(kFrame);
        for (size_t f = 0; f < frames; ++f) {
            for (int i = 0; i < kFrame; ++i) X[size_t(i)] = x[f * kHop + size_t(i)] * window[size_t(i)];
            fft(X);
            for (int b = 0; b < kBands; ++b) {
                double e = 1e-12;
                for (auto& [k, w] : bands[size_t(b)]) e += double(w) * std::norm(X[size_t(k)]);
                out[f * kBands + size_t(b)] = float(10 * std::log10(e));
            }
        }
        return out;
    }
};
struct Target { std::vector<float> L, R; float floorDb = 0; };
Target target(const Mel& mel, const std::vector<float>& L, const std::vector<float>& R) {
    Target t; t.L = mel.spec(L); t.R = mel.spec(R);
    float mx = -300; for (float v : t.L) mx = std::max(mx, v); for (float v : t.R) mx = std::max(mx, v);
    t.floorDb = mx - 70;
    return t;
}
// mean |difference| in dB, both clipped at the recording's loudest less 70 dB
double distance(const Mel& mel, const Target& t, const std::vector<float>& L, const std::vector<float>& R) {
    const auto a = mel.spec(L), b = mel.spec(R);
    const size_t n = std::min(a.size(), t.L.size());
    double s = 0;
    for (size_t i = 0; i < n; ++i) {
        s += std::abs(std::max(a[i], t.floorDb) - std::max(t.L[i], t.floorDb));
        s += std::abs(std::max(b[i], t.floorDb) - std::max(t.R[i], t.floorDb));
    }
    return s / double(2 * std::max<size_t>(1, n));
}

// ------------------------------------------------------------------ playing a voice
// the effects: the FM1's port of Evenkeel's (evkp_fx: within 0.04 dB of it, several times faster), from the voice's
// settings packed as the SY77's 29 bytes
void fxBytes(const EffectSettings& e, uint8_t* b) {
    std::memset(b, 0, 29);
    b[0] = uint8_t(e.mode);
    for (int u = 0; u < 2; ++u) {
        uint8_t* m = b + 1 + 7 * u; m[0] = uint8_t(e.mod[u].type); m[1] = uint8_t(e.mod[u].balance); m[2] = uint8_t(e.mod[u].level);
        for (int i = 0; i < 4; ++i) m[3 + i] = uint8_t(std::clamp(e.mod[u].p[i], 0, 255));
        uint8_t* r = b + 15 + 6 * u; r[0] = uint8_t(e.rev[u].type); r[1] = uint8_t(e.rev[u].balance); r[2] = uint8_t(e.rev[u].level);
        for (int i = 0; i < 3; ++i) r[3 + i] = uint8_t(std::clamp(e.rev[u].p[i], 0, 255));
    }
    b[27] = e.mix1; b[28] = e.mix2;
}
void render(const Voice& v, const WaveBank& waves, const std::vector<Ev>& ev, size_t total, std::vector<float>& L, std::vector<float>& R) {
    FmSynth syn; syn.setSampleRate(kSr); syn.setWaveBank(&waves); syn.setVoice(&v);
    thread_local std::unique_ptr<evkp_fx> fx;
    if (!fx) fx = std::make_unique<evkp_fx>();
    uint8_t fb[29]; fxBytes(v.effects, fb);
    evkp_fx_init(fx.get(), float(kSr)); evkp_fx_set(fx.get(), fb);
    const bool noFx = std::getenv("FAC_NOFX") != nullptr;
    L.assign(total, 0.f); R.assign(total, 0.f);
    std::vector<float> g(4 * 128), o(4 * 128);
    size_t next = 0;
    for (size_t p = 0; p < total; p += 128) {
        const int n = int(std::min<size_t>(128, total - p));
        for (; next < ev.size() && size_t(ev[next].t * kSr) < p + size_t(n); ++next) {
            const Ev& e = ev[next];
            if ((e.status & 0xF0) == 0x90 && e.d2 > 0) syn.noteOn(e.d1, e.d2);
            else if ((e.status & 0xF0) == 0x80 || (e.status & 0xF0) == 0x90) syn.noteOff(e.d1);
        }
        std::fill(g.begin(), g.end(), 0.f);
        float* bus[4] = { g.data(), g.data() + 128, g.data() + 256, g.data() + 384 };
        syn.render(bus, n);
        if (noFx) { for (int i = 0; i < n; ++i) { L[p + size_t(i)] = bus[0][i] + bus[2][i]; R[p + size_t(i)] = bus[1][i] + bus[3][i]; } continue; }
        const float* gp[4] = { bus[0], bus[1], bus[2], bus[3] };
        evkp_fx_process(fx.get(), gp, L.data() + p, R.data() + p, n);
    }
}

// ------------------------------------------------------------------ what's tuned
struct Knob { int param; int element; int lo, hi; double start; std::string what; };

int pid(const std::string& id) { const int k = findParam(id); if (k < 0) { std::fprintf(stderr, "no parameter %s\n", id.c_str()); std::exit(2); } return k; }
std::string opId(int op, const char* s) { return "op" + std::to_string(op) + s; }

// Values the fit starts from (Evenkeel's own choices for a plain, playable voice), as 0..1 within each knob's range.
void addKnob(std::vector<Knob>& ks, const std::string& id, int el, double start01, int lo = INT32_MIN, int hi = INT32_MIN) {
    const auto& p = allParams()[size_t(pid(id))];
    ks.push_back({ pid(id), el, lo == INT32_MIN ? p.min : lo, hi == INT32_MIN ? p.max : hi, start01, id });
}

std::vector<Knob> knobsFor(const Voice& ours) {
    std::vector<Knob> ks;
    addKnob(ks, "vVolume", 0, 0.85);
    for (size_t e = 0; e < ours.elements.size(); ++e) {
        const Element& el = ours.elements[e];
        const int E = int(e);
        addKnob(ks, "elementLevel", E, 0.85, 40, 127);
        addKnob(ks, "elDetune", E, 0.5);
        if (el.type == Element::Type::FM) {
            const auto carriers = algorithmCarriers(el.fm.algNum);
            for (int op = 1; op <= 6; ++op) {
                const bool carrier = std::find(carriers.begin(), carriers.end(), op) != carriers.end();
                addKnob(ks, opId(op, "Coarse"), E, 1.0 / 15, 0, 15);    // (0 = x0.5, 1 = x1 ...)
                addKnob(ks, opId(op, "Fine"), E, 0.0, 0, 30);
                addKnob(ks, opId(op, "Level"), E, carrier ? 0.9 : 0.55);
                addKnob(ks, opId(op, "Attack"), E, 0.9);
                addKnob(ks, opId(op, "L1"), E, 1.0);
                addKnob(ks, opId(op, "R2"), E, 0.6);
                addKnob(ks, opId(op, "L2"), E, 0.85);
                addKnob(ks, opId(op, "R3"), E, 0.5);
                addKnob(ks, opId(op, "L3"), E, 0.75);
                addKnob(ks, opId(op, "Release"), E, 0.6);
                addKnob(ks, opId(op, "Vel"), E, 0.6);
                addKnob(ks, opId(op, "RateScale"), E, 0.55);
                // a feedback path's amount (the wiring is the algorithm's; how much goes round is ours)
                const Operator& o = el.fm.ops[size_t(6 - op)];
                if (o.src0 >= 6 && o.src0 <= 8) addKnob(ks, opId(op, "In1Lvl"), E, 0.5, 1, 7);
                if (o.src1 >= 6 && o.src1 <= 8) addKnob(ks, opId(op, "In2Lvl"), E, 0.5, 1, 7);
            }
            addKnob(ks, "lfoSpeed", E, 0.35); addKnob(ks, "lfoPmd", E, 0.05); addKnob(ks, "lfoAmd", E, 0.0);
            if (el.fm.filter[0].mode) { addKnob(ks, "f1Cutoff", E, 0.75); addKnob(ks, "f1Level0", E, 0.5); addKnob(ks, "f1Rate1", E, 0.6); addKnob(ks, "f1Level1", E, 0.5); addKnob(ks, "filterVel", E, 0.5); }
            if (el.fm.filter[1].mode) addKnob(ks, "f2Cutoff", E, 0.3);
            if (el.fm.filter[0].mode || el.fm.filter[1].mode) addKnob(ks, "resonance", E, 0.0);
        } else {
            addKnob(ks, "sR1", E, 0.95); addKnob(ks, "sR2", E, 0.5); addKnob(ks, "sL2", E, 0.85);
            addKnob(ks, "sR3", E, 0.4); addKnob(ks, "sL3", E, 0.7); addKnob(ks, "sR4", E, 0.0);
            addKnob(ks, "sRR", E, 0.6); addKnob(ks, "sVel", E, 0.6); addKnob(ks, "sFine", E, 0.5);
            addKnob(ks, "sLfoSpeed", E, 0.35); addKnob(ks, "sLfoPmd", E, 0.05); addKnob(ks, "sLfoAmd", E, 0.0);
            if (el.wm.filter[0].mode) { addKnob(ks, "sf1Cutoff", E, 0.75); addKnob(ks, "sf1Level0", E, 0.5); addKnob(ks, "sf1Rate1", E, 0.6); addKnob(ks, "sf1Level1", E, 0.5); addKnob(ks, "sFilterVel", E, 0.5); }
            if (el.wm.filter[1].mode) addKnob(ks, "sf2Cutoff", E, 0.3);
            if (el.wm.filter[0].mode || el.wm.filter[1].mode) addKnob(ks, "sResonance", E, 0.0);
        }
    }
    // the effects in use: their balance, level and settings (the types and routing are the structure)
    const auto& fx = ours.effects;
    if (fx.mode) {
        for (int u = 0; u < 2; ++u) {
            const std::string m = "mod" + std::to_string(u + 1), r = "rev" + std::to_string(u + 1);
            if (fx.mod[u].type) {
                addKnob(ks, m + "Bal", 0, 0.5); addKnob(ks, m + "Lvl", 0, 1.0, 50, 100);
                for (int i = 0; i < fxParamCount(false, fx.mod[u].type); ++i) addKnob(ks, m + "P" + std::to_string(i + 1), 0, 0.3, 0, fxParamMax(false, fx.mod[u].type, i));
            }
            if (fx.rev[u].type) {
                addKnob(ks, r + "Bal", 0, 0.3); addKnob(ks, r + "Lvl", 0, 1.0, 50, 100);
                for (int i = 0; i < fxParamCount(true, fx.rev[u].type); ++i) addKnob(ks, r + "P" + std::to_string(i + 1), 0, 0.5, 0, fxParamMax(true, fx.rev[u].type, i));
            }
        }
    }
    return ks;
}
int valueOf(const Knob& k, double x) { return k.lo + int(std::lround(std::clamp(x, 0.0, 1.0) * double(k.hi - k.lo))); }
void apply(DiskImage& d, int slot, const std::vector<Knob>& ks, const std::vector<double>& x) {
    for (size_t i = 0; i < ks.size(); ++i) setParam(d, slot, ks[i].element, allParams()[size_t(ks[i].param)], valueOf(ks[i], x[i]));
}

// ------------------------------------------------------------------ the structure, from Yamaha's voice
bool structure(const DiskImage& yam, int slot, DiskImage& ours, const std::string& name, std::string& why) {
    const Voice& y = yam.voices[size_t(slot)];
    uint8_t* rec = ours.raw.data() + ours.recordOffset(slot);
    if (!changeVoiceMode(rec, ours.recordSize(slot), slot, y.mode, why)) return false;
    ours.reparseVoice(slot);
    for (size_t e = 0; e < y.elements.size(); ++e) {             // every element fresh (Evenkeel's own), then the layout
        initElement(rec, ours.recordSize(slot), slot, int(e), true);
        ours.reparseVoice(slot);
    }
    auto set = [&](const char* id, int el, int v) { setParam(ours, slot, el, allParams()[size_t(pid(id))], v); };
    for (size_t e = 0; e < y.elements.size(); ++e) {
        const Element& ye = y.elements[e];
        const int E = int(e);
        if (ye.type == Element::Type::FM) {
            applyAlgorithm(rec + ours.voices[size_t(slot)].elements[e].blockOffset, ye.fm.algNum);
            ours.reparseVoice(slot);
            set("f1Type", E, ye.fm.filter[0].mode); set("f2Type", E, ye.fm.filter[1].mode);
        } else {
            set("sSource", E, ye.wm.source); set("sWave", E, ye.wm.wave);
            set("sf1Type", E, ye.wm.filter[0].mode); set("sf2Type", E, ye.wm.filter[1].mode);
        }
        set("elNoteLo", E, ye.sw.noteLo); set("elNoteHi", E, ye.sw.noteHi);
        set("elVelLo", E, ye.sw.velLo); set("elVelHi", E, ye.sw.velHi);
        set("elOut1", E, ye.sw.out1); set("elOut2", E, ye.sw.out2);
    }
    const auto& f = y.effects;
    set("fxMode", 0, f.mode); set("fxMix1", 0, f.mix1); set("fxMix2", 0, f.mix2);
    set("mod1Type", 0, f.mod[0].type); set("mod2Type", 0, f.mod[1].type);
    set("rev1Type", 0, f.rev[0].type); set("rev2Type", 0, f.rev[1].type);
    // the name: ours
    const size_t at = ours.recordOffset(slot) + 1;
    for (size_t i = 0; i < 10; ++i) ours.raw[at + i] = uint8_t(i < name.size() ? name[i] : ' ');
    ours.reparseVoice(slot);
    return true;
}

// A drum set: Yamaha's layout (which wave on which key, its source, output groups and choke group; the effect routing
// and types), every key's level, pitch and pan ours, tuned key by key against the recording (which plays each key in
// turn).
bool drumStructure(const DiskImage& yam, int slot, DiskImage& ours, const std::string& name, std::string& why) {
    const Voice& y = yam.voices[size_t(slot)];
    uint8_t* rec = ours.raw.data() + ours.recordOffset(slot);
    if (!changeVoiceMode(rec, ours.recordSize(slot), slot, 10, why)) return false;
    ours.reparseVoice(slot);
    auto set = [&](const char* id, int el, int v) { setParam(ours, slot, el, allParams()[size_t(pid(id))], v); };
    for (size_t k = 0; k < y.drumKeys.size() && k < 61; ++k) {
        const DrumKey& d = y.drumKeys[k];
        const int K = int(k);
        set("dSource", K, d.source); set("dWave", K, d.wave); set("dOut1", K, d.out1); set("dOut2", K, d.out2); set("dAlt", K, d.alternate);
        set("dLevel", K, 100); set("dShift", K, 0); set("dFine", K, 0); set("dPan", K, 0);    // ours: plain, then tuned
    }
    set("vVolume", 0, 127);                 // (the keys' levels are tuned under the full voice volume)
    const auto& f = y.effects;
    set("fxMode", 0, f.mode); set("fxMix1", 0, f.mix1); set("fxMix2", 0, f.mix2);
    set("mod1Type", 0, f.mod[0].type); set("mod2Type", 0, f.mod[1].type);
    set("rev1Type", 0, f.rev[0].type); set("rev2Type", 0, f.rev[1].type);
    const size_t at = ours.recordOffset(slot) + 1;
    for (size_t i = 0; i < 10; ++i) ours.raw[at + i] = uint8_t(i < name.size() ? name[i] : ' ');
    ours.reparseVoice(slot);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 6) { std::fprintf(stderr, "usage: %s DUMP.syx SLOT REC_PREFIX WAVE_FOLDER OUT_PREFIX [--evals N] [--seed S] [--name NAME]\n", argv[0]); return 1; }
    const int slot = std::atoi(argv[2]);
    const std::string rec = argv[3], out = argv[5];
    int evals = 4000; unsigned seed = 1; std::string name = "Fit";
    for (int a = 6; a < argc; ++a) {
        if (!std::strcmp(argv[a], "--evals") && a + 1 < argc) evals = std::atoi(argv[++a]);
        else if (!std::strcmp(argv[a], "--seed") && a + 1 < argc) seed = unsigned(std::atoi(argv[++a]));
        else if (!std::strcmp(argv[a], "--name") && a + 1 < argc) name = argv[++a];
    }
    // Yamaha's voice (for its structure, and the yardstick render)
    DiskImage yam; std::string err;
    { const auto img = bank::make(); if (!DiskImage::parse(img, yam, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; } }
    { std::ifstream f(u8path(argv[1]), std::ios::binary); std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), {});
      std::vector<std::string> problems; auto vs = parseVoiceDumps(b, &yam, problems); storeVoices(yam, vs); }
    const Voice& y = yam.voices[size_t(slot)];
    std::printf("structure from %s: %s (%s)\n", y.name.c_str(), y.modeName.c_str(), y.isDrumSet ? "drum set" : "voice");
    // ours
    DiskImage ours;
    { const auto img = bank::make(); DiskImage::parse(img, ours, err); }
    if (!(y.isDrumSet ? drumStructure(yam, slot, ours, name, err) : structure(yam, slot, ours, name, err))) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    // the recording, its phrase, the waves
    std::vector<float> rl, rr;
    if (!readWav16(rec + ".wav", rl, rr)) { std::fprintf(stderr, "no %s.wav\n", rec.c_str()); return 1; }
    std::vector<Ev> ev;
    { std::ifstream f(u8path(rec + ".ev")); Ev e; while (f >> e.t >> e.status >> e.d1 >> e.d2) ev.push_back(e); }
    WaveBank waves; std::string rep;
    if (waves.loadFolder(argv[4], rep) < 100) { std::fprintf(stderr, "wave folder?\n"); return 1; }
    const Mel mel;
    const Target tgt = target(mel, rl, rr);
    const size_t total = rl.size();
    // the yardstick: Yamaha's own voice in Evenkeel on the same waves
    std::vector<float> yl, yr;
    render(y, waves, ev, total, yl, yr);
    const double yard = distance(mel, tgt, yl, yr);
    if (std::getenv("FAC_TIME")) {
        auto t0 = std::chrono::steady_clock::now(); for (int i = 0; i < 5; ++i) render(y, waves, ev, total, yl, yr);
        auto t1 = std::chrono::steady_clock::now(); for (int i = 0; i < 5; ++i) distance(mel, tgt, yl, yr);
        auto t2 = std::chrono::steady_clock::now();
        std::printf("render %.0f ms, compare %.0f ms\n", std::chrono::duration<double, std::milli>(t1 - t0).count() / 5, std::chrono::duration<double, std::milli>(t2 - t1).count() / 5);
    }
    writeWav16(out + "-ref.wav", yl, yr, kSr);
    std::printf("yardstick (Yamaha's voice in Evenkeel, on these waves): %.2f dB\n", yard);

    if (y.isDrumSet) {
        // key by key, dry, on the first 120 ms after each key's note (before the next key and most of the reverb).
        // Pass 1: pitch and pan, by the sound's shape (each try brought to the recording's level first). Pass 2: the
        // keys' levels against one another, from the recording's (the loudest key at full level); the voice volume
        // and the effects then set the whole kit's level in the fit that follows.
        auto set = [&](const char* id, int k, int v) { setParam(ours, slot, k, allParams()[size_t(pid(id))], v); };
        struct KeyFit { int K, note, vel; double eRec; size_t a, len; Target kt; };
        std::vector<KeyFit> keys;
        for (const Ev& on : ev) {
            if ((on.status & 0xF0) != 0x90 || on.d2 == 0 || on.d1 < 36 || on.d1 > 96) continue;
            const int K = on.d1 - 36;
            const DrumKey& dk = ours.voices[size_t(slot)].drumKeys[size_t(K)];
            if (!(dk.out1 || dk.out2)) continue;
            const size_t a = size_t(on.t * kSr), len = size_t(0.12 * kSr) + kFrame;
            if (a + len > rl.size()) continue;
            std::vector<float> sl(rl.begin() + long(a), rl.begin() + long(a + len)), sr2(rr.begin() + long(a), rr.begin() + long(a + len));
            double eRec = 0; for (size_t i = 0; i < len; ++i) eRec += double(sl[i]) * sl[i] + double(sr2[i]) * sr2[i];
            if (eRec < 1e-7) { set("dOut1", K, 0); set("dOut2", K, 0); continue; }   // silent on the recording: off
            keys.push_back({ K, on.d1, on.d2, eRec, a, len, target(mel, sl, sr2) });
        }
        auto renderKey = [&](const KeyFit& k, std::vector<float>& L, std::vector<float>& R) {
            Voice v = ours.voices[size_t(slot)]; v.effects.mode = 0;
            std::vector<Ev> one = { { 0.0, 0x90, k.note, k.vel }, { 0.10, 0x80, k.note, 0 } };
            render(v, waves, one, k.len, L, R);
            double e = 0; for (size_t i = 0; i < k.len; ++i) e += double(L[i]) * L[i] + double(R[i]) * R[i];
            return e;
        };
        auto shapeDistance = [&](const KeyFit& k) {          // at the recording's level
            std::vector<float> L, R; const double e = renderKey(k, L, R);
            const float g = float(std::sqrt(k.eRec / std::max(e, 1e-12)));
            for (size_t i = 0; i < k.len; ++i) { L[i] *= g; R[i] *= g; }
            return distance(mel, k.kt, L, R);
        };
        std::vector<double> e127(keys.size());
        for (size_t i = 0; i < keys.size(); ++i) {
            const KeyFit& k = keys[i];
            set("dLevel", k.K, 127); set("dPan", k.K, 0); set("dFine", k.K, 0);
            int bs = 0; double bd = 1e30;
            // (a little against moving far from the wave's own pitch: where our wave is simply a different drum from the
            // recording's, no shift fixes it, and a kick two octaves down is worse than a kick that differs)
            for (int sh = -12; sh <= 12; ++sh) { set("dShift", k.K, sh); const double d = shapeDistance(k) + 0.15 * std::abs(sh); if (d < bd) { bd = d; bs = sh; } }
            set("dShift", k.K, bs);
            int bf = 0;
            for (int fi = -48; fi <= 48; fi += 8) { set("dFine", k.K, fi); const double d = shapeDistance(k) + 0.15 * std::abs(bs) + 0.002 * std::abs(fi); if (d < bd) { bd = d; bf = fi; } }
            set("dFine", k.K, bf);
            int bp = 0;
            for (int pn = -31; pn <= 31; pn += 4) { set("dPan", k.K, pn); const double d = shapeDistance(k) + 0.15 * std::abs(bs) + 0.002 * std::abs(bf); if (d < bd) { bd = d; bp = pn; } }
            set("dPan", k.K, bp);
            std::vector<float> L, R; e127[i] = renderKey(k, L, R);
            std::printf("  key %d: shift %+d, fine %+d, pan %+d (shape %.1f dB)\n", k.note, bs, bf, bp, bd);
        }
        double s = 1e30;                                     // the most the kit can be brought up, key by key
        for (size_t i = 0; i < keys.size(); ++i) s = std::min(s, e127[i] / keys[i].eRec);
        for (size_t i = 0; i < keys.size(); ++i) {
            const KeyFit& k = keys[i];
            const double want = keys[i].eRec * s;
            int lo = 0, hi = 127;                            // energy rises with the level: the step nearest
            while (lo < hi) { const int mid = (lo + hi) / 2; set("dLevel", k.K, mid); std::vector<float> L, R; if (renderKey(k, L, R) < want) lo = mid + 1; else hi = mid; }
            set("dLevel", k.K, lo);
        }
        const int fitted = int(keys.size());
        std::printf("%d keys tuned\n", fitted);
    }

    // ---- sep-CMA-ES over the knobs, in 0..1
    std::vector<Knob> ks = knobsFor(ours.voices[size_t(slot)]);
    const int n = int(ks.size());
    std::vector<double> m(static_cast<size_t>(n)), C(static_cast<size_t>(n), 1.0), ps(static_cast<size_t>(n), 0.0), pc(static_cast<size_t>(n), 0.0);
    for (int i = 0; i < n; ++i) m[size_t(i)] = ks[size_t(i)].start;
    double sigma = 0.25;
    const int lambda = 4 + int(3 * std::log(double(n))), mu = lambda / 2;
    std::vector<double> w(static_cast<size_t>(mu));
    { double s = 0; for (int i = 0; i < mu; ++i) { w[size_t(i)] = std::log(mu + 0.5) - std::log(i + 1.0); s += w[size_t(i)]; } for (auto& x : w) x /= s; }
    double mueff = 0; for (double x : w) mueff += x * x; mueff = 1 / mueff;
    const double cs = (mueff + 2) / (n + mueff + 5), ds = 1 + 2 * std::max(0.0, std::sqrt((mueff - 1) / (n + 1)) - 1) + cs;
    const double cc = (4 + mueff / n) / (n + 4 + 2 * mueff / n);
    const double c1 = (n + 2) / 3.0 * 2 / ((n + 1.3) * (n + 1.3) + mueff), cmu = std::min(1 - c1, (n + 2) / 3.0 * 2 * (mueff - 2 + 1 / mueff) / ((n + 2) * (n + 2) + mueff));
    const double chiN = std::sqrt(double(n)) * (1 - 1.0 / (4 * n) + 1.0 / (21.0 * n * n));
    std::mt19937 rng(seed); std::normal_distribution<double> N01;
    // workers: each with its own copy of the image
    const int threads = std::max(1u, std::thread::hardware_concurrency());
    std::vector<DiskImage> img(static_cast<size_t>(threads), ours);
    auto score = [&](int t, const std::vector<double>& x) {
        apply(img[size_t(t)], slot, ks, x);
        std::vector<float> L, R;
        render(img[size_t(t)].voices[size_t(slot)], waves, ev, total, L, R);
        return distance(mel, tgt, L, R);
    };
    std::vector<double> best = m; double bestScore = score(0, m);
    std::printf("%d values to tune; start %.2f dB; %d renders a step, %d threads\n", n, bestScore, lambda, threads);
    int used = 1, gen = 0;
    while (used + lambda <= evals) {
        std::vector<std::vector<double>> z(static_cast<size_t>(lambda), std::vector<double>(static_cast<size_t>(n))), x = z;
        for (int k = 0; k < lambda; ++k)
            for (int i = 0; i < n; ++i) { z[size_t(k)][size_t(i)] = N01(rng); x[size_t(k)][size_t(i)] = m[size_t(i)] + sigma * std::sqrt(C[size_t(i)]) * z[size_t(k)][size_t(i)]; }
        std::vector<double> f(static_cast<size_t>(lambda));
        std::atomic<int> next{0};
        std::vector<std::thread> pool;
        for (int t = 0; t < threads; ++t) pool.emplace_back([&, t] { for (int k; (k = next++) < lambda;) {
            std::vector<double> xc = x[size_t(k)]; for (auto& v : xc) v = std::clamp(v, 0.0, 1.0);
            f[size_t(k)] = score(t, xc); } });
        for (auto& th : pool) th.join();
        used += lambda; ++gen;
        std::vector<int> idx(static_cast<size_t>(lambda)); for (int k = 0; k < lambda; ++k) idx[size_t(k)] = k;
        std::sort(idx.begin(), idx.end(), [&](int a, int b) { return f[size_t(a)] < f[size_t(b)]; });
        if (f[size_t(idx[0])] < bestScore) { bestScore = f[size_t(idx[0])]; best = x[size_t(idx[0])]; for (auto& v : best) v = std::clamp(v, 0.0, 1.0); }
        std::vector<double> mold = m, zw(static_cast<size_t>(n), 0.0);
        for (int i = 0; i < n; ++i) { double s = 0, sz = 0; for (int j = 0; j < mu; ++j) { s += w[size_t(j)] * x[size_t(idx[size_t(j)])][size_t(i)]; sz += w[size_t(j)] * z[size_t(idx[size_t(j)])][size_t(i)]; } m[size_t(i)] = std::clamp(s, -0.2, 1.2); zw[size_t(i)] = sz; }
        double psn = 0;
        for (int i = 0; i < n; ++i) { ps[size_t(i)] = (1 - cs) * ps[size_t(i)] + std::sqrt(cs * (2 - cs) * mueff) * zw[size_t(i)]; psn += ps[size_t(i)] * ps[size_t(i)]; }
        psn = std::sqrt(psn);
        const bool hs = psn / std::sqrt(1 - std::pow(1 - cs, 2.0 * gen)) < (1.4 + 2.0 / (n + 1)) * chiN;
        for (int i = 0; i < n; ++i) {
            pc[size_t(i)] = (1 - cc) * pc[size_t(i)] + (hs ? std::sqrt(cc * (2 - cc) * mueff) * (m[size_t(i)] - mold[size_t(i)]) / sigma : 0);
            double rank = 0; for (int j = 0; j < mu; ++j) { const double y2 = (x[size_t(idx[size_t(j)])][size_t(i)] - mold[size_t(i)]) / sigma; rank += w[size_t(j)] * y2 * y2; }
            const double c1s = c1 * (n + 2) / 3.0, cmus = std::min(1 - c1s, cmu * (n + 2) / 3.0);   // the separable form's faster rates
            C[size_t(i)] = (1 - c1s - cmus) * C[size_t(i)] + c1s * pc[size_t(i)] * pc[size_t(i)] + cmus * rank;
        }
        sigma *= std::exp((cs / ds) * (psn / chiN - 1));
        sigma = std::clamp(sigma, 1e-4, 0.5);
        if (gen % 20 == 0) { std::printf("  step %4d  renders %5d  best %.2f dB  sigma %.3f\n", gen, used, bestScore, sigma); std::fflush(stdout); }
    }
    // the result
    apply(ours, slot, ks, best);
    std::vector<float> L, R;
    render(ours.voices[size_t(slot)], waves, ev, total, L, R);
    const double fin = distance(mel, tgt, L, R);
    writeWav16(out + ".wav", L, R, kSr);
    std::vector<uint8_t> syx; std::string why;
    voiceToSysEx(ours, slot, false, syx, why);
    { std::ofstream o(u8path(out + ".syx"), std::ios::binary); o.write(reinterpret_cast<const char*>(syx.data()), std::streamsize(syx.size())); }
    std::ofstream t(u8path(out + ".txt"));
    t << "voice " << name << " (" << y.modeName << "), structure from preset slot " << slot << "\n";
    t << "distance " << fin << " dB (yardstick " << yard << " dB, start of the fit " << ")\n";
    for (size_t i = 0; i < ks.size(); ++i) t << ks[i].what << " el" << ks[i].element << " = " << valueOf(ks[i], best[i]) << "\n";
    std::printf("done: %.2f dB after %d renders (yardstick %.2f dB) -> %s.syx\n", fin, used, yard, out.c_str());
    return 0;
}
