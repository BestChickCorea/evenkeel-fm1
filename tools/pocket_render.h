// The test phrase and the two renderers (Evenkeel's engine, and the pocket engine) shared by the pocket tools. The
// browser test page plays the same phrase the same way (events at the start of the 128-sample block they fall in).
// A non-drum voice: an arpeggio C2 E2 G2 C3 E3 G3 C4 at 0.3 s, then C2 G2 C3 E3 held 2.3-4.1 s, 5.6 s in all.
// A drum set: keys 36-59 at 0.2 s, 4.8 s + 1 s.
// With the effects (the default; POCKET_DRY=1 for without), both engines play through the voice's own effects, each
// element to its own output groups, and the render runs kFxTail longer for the effects' tails.
#pragma once
#include "FmEngine.h"
#include "PocketVoice.h"
#include "Effects.h"
#include "evkp_fx.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <vector>

namespace pocketqa {

inline bool gFx = std::getenv("POCKET_DRY") == nullptr;
constexpr double kFxTail = 2.5;
// the voice's effects as Evenkeel decoded them, in the 29 bytes the FM1 keeps
inline evk::EffectSettings fxOf(const evkp_voice& v) { return evk::decodeEffects(v.fx); }

struct Ev { double t; int note; bool on; };
inline std::vector<Ev> phrase(bool drums, double& end) {
    std::vector<Ev> ev;
    if (drums) {
        for (int k = 0; k < 24; ++k) { ev.push_back({ 0.2 * k, 36 + k, true }); ev.push_back({ 0.2 * k + 0.15, 36 + k, false }); }
        end = 24 * 0.2 + 1.0;
    } else {
        const int arp[] = { 48, 52, 55, 60, 64, 67, 72 };
        for (int k = 0; k < 7; ++k) { ev.push_back({ 0.3 * k, arp[k], true }); ev.push_back({ 0.3 * k + 0.27, arp[k], false }); }
        for (int n : { 48, 55, 60, 64 }) { ev.push_back({ 2.3, n, true }); ev.push_back({ 4.1, n, false }); }
        end = 5.6;
    }
    std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
    return ev;
}

inline void renderCpp(const evk::Voice& voice, const evk::WaveBank& bank, std::vector<float>& L, std::vector<float>& R) {
    const int sr = 44100;
    // dry, the pocket mixes both output groups into one pair: every element that is heard goes to group 1 here, once;
    // with the effects each goes where the voice sends it
    evk::Voice v = voice;
    if (!gFx) {
        for (auto& e : v.elements) if (e.sw.out1 || e.sw.out2) { e.sw.out1 = true; e.sw.out2 = false; }
        for (auto& k : v.drumKeys) if (k.out1 || k.out2) { k.out1 = true; k.out2 = false; }
    }
    evk::EffectRack rack; rack.prepare(sr, 128); rack.set(v.effects);
    std::vector<float> o(4 * 128);
    if (const char* only = std::getenv("EVKP_ONLY"))               // one element alone (for finding a difference)
        for (size_t i = 0; i < v.elements.size(); ++i) if (int(i) != std::atoi(only)) { v.elements[i].sw.noteLo = 127; v.elements[i].sw.noteHi = 0; }
    evk::FmSynth synth; synth.setSampleRate(sr); synth.setWaveBank(&bank); synth.setVoice(&v);
    double end; const auto ev = phrase(v.isDrumSet, end);
    const size_t total = size_t((end + (gFx ? kFxTail : 0.0)) * sr);
    L.assign(total, 0.f); R.assign(total, 0.f);
    std::vector<float> g(4 * 128);
    size_t next = 0;
    for (size_t p = 0; p < total; p += 128) {
        const int n = int(std::min<size_t>(128, total - p));
        while (next < ev.size() && size_t(ev[next].t * sr) < p + size_t(n)) {
            if (ev[next].on) synth.noteOn(ev[next].note, 100); else synth.noteOff(ev[next].note);
            ++next;
        }
        std::fill(g.begin(), g.end(), 0.f);
        float* bus[4] = { g.data(), g.data() + 128, g.data() + 256, g.data() + 384 };
        synth.render(bus, n);
        if (gFx) {
            rack.process(bus, o.data(), o.data() + 128, o.data() + 256, o.data() + 384, n);
            for (int i = 0; i < n; ++i) { L[p + size_t(i)] = o[size_t(i)] + o[size_t(256 + i)]; R[p + size_t(i)] = o[size_t(128 + i)] + o[size_t(384 + i)]; }
        } else for (int i = 0; i < n; ++i) { L[p + size_t(i)] = bus[0][i]; R[p + size_t(i)] = bus[1][i]; }
    }
}

inline bool gSavings = true;
inline evkp_stats gStats{};
inline double gSeconds = 0;
inline float gFxNs = 0;       // what the voice's effects cost (evkp_fx_ns), for the load model
// blockLoads: the load model's figure for each 128-sample block; peakFm/peakWm: the most element voices at once
inline void renderC(const evkp_voice& v, const std::vector<uint8_t>& rom, std::vector<float>& L, std::vector<float>& R,
                    std::vector<float>* blockLoads = nullptr, int* peakFm = nullptr, int* peakWm = nullptr) {
    const int sr = 44100;
    gStats = evkp_stats{};
    auto s = std::make_unique<evkp_synth>();
    evkp_init(s.get(), float(sr), rom.data(), uint32_t(rom.size()));
    evkp_set_savings(s.get(), gSavings ? 1 : 0);
    evkp_voice vv = v;
    if (const char* only = std::getenv("EVKP_ONLY"))
        for (int i = 0; i < vv.numElements; ++i) if (i != std::atoi(only)) { vv.elements[i].noteLo = 127; vv.elements[i].noteHi = 0; }
    evkp_set_voice(s.get(), &vv);
    auto fx = std::make_unique<evkp_fx>();
    evkp_fx_init(fx.get(), float(sr)); evkp_fx_set(fx.get(), vv.fx);
    std::vector<float> g(4 * 128);
    double end; const auto ev = phrase(v.isDrumSet != 0, end);
    const size_t total = size_t((end + (gFx ? kFxTail : 0.0)) * sr);
    L.assign(total, 0.f); R.assign(total, 0.f);
    size_t next = 0;
    for (size_t p = 0; p < total; p += 128) {
        const int n = int(std::min<size_t>(128, total - p));
        while (next < ev.size() && size_t(ev[next].t * sr) < p + size_t(n)) {
            if (ev[next].on) evkp_note_on(s.get(), ev[next].note, 100); else evkp_note_off(s.get(), ev[next].note);
            ++next;
        }
        const auto t0 = std::chrono::steady_clock::now();
        if (gFx) {
            float* const gp[4] = { g.data(), g.data() + 128, g.data() + 256, g.data() + 384 };
            evkp_render_groups(s.get(), gp, n);
            evkp_fx_process(fx.get(), gp, L.data() + p, R.data() + p, n);
        } else evkp_render(s.get(), L.data() + p, R.data() + p, n);
        gSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        evkp_stats bs; evkp_take_stats(s.get(), &bs);
        if (blockLoads) blockLoads->push_back(evkp_load(&bs, 44100.f));
        int fm = 0, wm = 0; evkp_active_elements(s.get(), &fm, &wm);
        if (peakFm) *peakFm = std::max(*peakFm, fm);
        if (peakWm) *peakWm = std::max(*peakWm, wm);
        gStats.samples += bs.samples; gStats.fmElementSamples += bs.fmElementSamples; gStats.operatorSamples += bs.operatorSamples;
        gStats.sampleElementSamples += bs.sampleElementSamples; gStats.filterSamples += bs.filterSamples;
    }
    // (the half-rate effect units' 0.7 ms taken out, so the two line up)
    const size_t lat = gFx ? size_t(evkp_fx_latency(fx.get())) : 0;
    if (lat) { L.erase(L.begin(), L.begin() + long(lat)); R.erase(R.begin(), R.begin() + long(lat)); L.resize(total, 0.f); R.resize(total, 0.f); }
    gFxNs = gFx ? evkp_fx_ns(fx.get()) : 0.f;
}


} // namespace pocketqa
