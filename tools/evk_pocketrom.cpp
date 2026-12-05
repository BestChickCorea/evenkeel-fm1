// evk_pocketrom: builds the pocket wave ROM (see core/PocketRom.h) from a folder of Evenkeel's wave ROM, says what
// each wave kept, and can unpack it as WAV files and play voices with both, one after the other, to hear the difference.
// usage: evk_pocketrom FULL_ROM_FOLDER OUT.ekpr [--budget KB] [--wavs DIR] [--zones 1|2|3] [--zone-waves 24,26,...]
//                      [--demo DISK.T0x OUT.wav "Voice" "Voice" ...]     (needs --wavs)
#include "FmEngine.h"
#include "Effects.h"
#include "PocketRom.h"
#include "Utf8Path.h"
#include "StereoWav.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>

namespace {

void put16(std::ofstream& o, unsigned v) { o.put(char(v & 255)); o.put(char((v >> 8) & 255)); }
void put32(std::ofstream& o, uint32_t v) { for (int i = 0; i < 4; ++i) o.put(char((v >> (8 * i)) & 255)); }

// 16-bit mono at the zone's own rate, with a sampler chunk (root note, loop)
bool writeZone(const std::string& path, const evk::WaveZone& z) {
    std::ofstream o(evk::u8path(path), std::ios::binary);
    if (!o) return false;
    const uint32_t data = uint32_t(z.data.size() * 2), smpl = z.loopStart >= 0 ? 60 : 36;
    o.write("RIFF", 4); put32(o, 4 + 24 + 8 + data + 8 + smpl); o.write("WAVE", 4);
    o.write("fmt ", 4); put32(o, 16); put16(o, 1); put16(o, 1); put32(o, uint32_t(z.rate)); put32(o, uint32_t(z.rate) * 2); put16(o, 2); put16(o, 16);
    o.write("data", 4); put32(o, data);
    for (float v : z.data) put16(o, unsigned(uint16_t(int16_t(std::clamp(std::lround(double(v) * 32767.0), -32768L, 32767L)))));
    o.write("smpl", 4); put32(o, smpl);
    put32(o, 0); put32(o, 0); put32(o, uint32_t(1e9 / z.rate)); put32(o, uint32_t(std::lround(z.rootNote))); put32(o, 0); put32(o, 0); put32(o, 0);
    put32(o, z.loopStart >= 0 ? 1 : 0); put32(o, 0);
    if (z.loopStart >= 0) { put32(o, 0); put32(o, 0); put32(o, uint32_t(z.loopStart)); put32(o, uint32_t(z.loopEnd - 1)); put32(o, 0); put32(o, 0); }
    return bool(o);
}

// A short phrase: an arpeggio, then a chord held and let go. A drum set gets a run over its keys instead.
void play(const evk::Voice& v, const evk::WaveBank& bank, std::vector<float>& L, std::vector<float>& R) {
    const int sr = 44100;
    evk::FmSynth synth; synth.setSampleRate(sr); synth.setWaveBank(&bank); synth.setVoice(&v);
    evk::EffectRack fx; fx.prepare(sr, 256); fx.set(v.effects);
    struct Ev { double t; int note; bool on; };
    std::vector<Ev> ev;
    double end = 0;
    if (v.isDrumSet) {
        for (int k = 0; k < 24; ++k) { ev.push_back({ 0.2 * k, 36 + k, true }); ev.push_back({ 0.2 * k + 0.15, 36 + k, false }); }
        end = 24 * 0.2 + 1.0;
    } else {
        const int arp[] = { 48, 52, 55, 60, 64, 67, 72 };
        for (int k = 0; k < 7; ++k) { ev.push_back({ 0.3 * k, arp[k], true }); ev.push_back({ 0.3 * k + 0.27, arp[k], false }); }
        for (int n : { 48, 55, 60, 64 }) { ev.push_back({ 2.3, n, true }); ev.push_back({ 4.1, n, false }); }
        end = 5.6;
    }
    std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
    const size_t total = size_t(end * sr), base = L.size();
    L.resize(base + total, 0.f); R.resize(base + total, 0.f);
    std::vector<float> g(4 * 256), o(4 * 256);
    size_t next = 0;
    for (size_t p = 0; p < total; p += 256) {
        const int n = int(std::min<size_t>(256, total - p));
        while (next < ev.size() && size_t(ev[next].t * sr) < p + size_t(n)) {
            if (ev[next].on) synth.noteOn(ev[next].note, 100); else synth.noteOff(ev[next].note);
            ++next;
        }
        std::fill(g.begin(), g.end(), 0.f);
        float* bus[4] = { g.data(), g.data() + 256, g.data() + 512, g.data() + 768 };
        synth.render(bus, n);
        fx.process(bus, o.data(), o.data() + 256, o.data() + 512, o.data() + 768, n);
        for (int i = 0; i < n; ++i) {
            L[base + p + size_t(i)] = o[size_t(i)] + o[size_t(512 + i)];
            R[base + p + size_t(i)] = o[size_t(256 + i)] + o[size_t(768 + i)];
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: %s FULL_ROM_FOLDER OUT.ekpr [--budget KB] [--wavs DIR] [--demo DISK OUT.wav \"Voice\"...]\n", argv[0]); return 1; }
    evk::pocket::Settings s;
    std::string wavs, disk, demoOut;
    std::vector<std::string> voices;
    for (int i = 3; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--budget") && i + 1 < argc) s.budgetBytes = std::atoi(argv[++i]) * 1024;
        else if (!std::strcmp(argv[i], "--wavs") && i + 1 < argc) wavs = argv[++i];
        else if (!std::strcmp(argv[i], "--zones") && i + 1 < argc) s.zones = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--zone-waves") && i + 1 < argc) {      // "24,26,48"
            for (const char* q = argv[++i]; *q; ) { s.zoneWaves.push_back(std::atoi(q)); while (*q && *q != ',') ++q; if (*q) ++q; }
        }
        else if (!std::strcmp(argv[i], "--demo") && i + 2 < argc) { disk = argv[++i]; demoOut = argv[++i]; while (i + 1 < argc && argv[i + 1][0] != '-') voices.push_back(argv[++i]); }
    }
    auto full = std::make_unique<evk::WaveBank>();
    std::string report;
    const int loaded = full->loadFolder(argv[1], report);
    std::printf("full ROM: %d waves from %s\n", loaded, argv[1]);
    if (loaded < 100) { std::fprintf(stderr, "that isn't Evenkeel's wave ROM (%s)\n", report.c_str()); return 1; }

    std::vector<evk::pocket::WaveInfo> info;
    const auto rom = evk::pocket::build(*full, s, &info);
    { std::ofstream o(evk::u8path(argv[2]), std::ios::binary); o.write(reinterpret_cast<const char*>(rom.data()), std::streamsize(rom.size())); }
    double secs = 0;
    for (auto& w : info) {
        std::printf("%3d %-12s %5d Hz  %6.3f s  %s  %6d bytes\n", w.number, w.name.c_str(), w.rate, w.seconds(),
                    w.loopStart >= 0 ? ("loop from " + std::to_string(w.loopStart * 1000 / w.rate) + " ms").c_str() : "one-shot       ", w.bytes);
        secs += w.seconds();
    }
    std::printf("pocket ROM: %zu bytes (%.1f KB of %d KB), %zu waves, %.1f s of sound\n", rom.size(), rom.size() / 1024.0, s.budgetBytes / 1024, info.size(), secs);

    if (wavs.empty()) return 0;
    std::vector<evk::WaveZone> zones; std::vector<int> numbers;
    if (!evk::pocket::decode(rom, zones, numbers)) { std::fprintf(stderr, "couldn't unpack it\n"); return 1; }
    std::filesystem::create_directories(evk::u8path(wavs));
    for (size_t k = 0; k < zones.size(); ++k) {
        char name[64];
        // (a wave with several recordings: one file each, " z2" and on after the first; the root is in the file)
        int nth = 0; for (size_t q = 0; q < k; ++q) nth += numbers[q] == numbers[k];
        char z[16] = ""; if (nth) std::snprintf(z, sizeof z, " z%d", nth + 1);
        if (numbers[k] > evk::WaveBank::kPresets) std::snprintf(name, sizeof name, "c%03d pocket%s.wav", numbers[k] - evk::WaveBank::kPresets, z);
        else std::snprintf(name, sizeof name, "%03d pocket%s.wav", numbers[k], z);
        if (!writeZone(evk::u8str(evk::u8path(wavs) / name), zones[k])) { std::fprintf(stderr, "couldn't write %s\n", name); return 1; }
    }
    std::printf("unpacked into %s\n", wavs.c_str());

    if (disk.empty()) return 0;
    auto pocket = std::make_unique<evk::WaveBank>();
    pocket->loadFolder(wavs, report);
    evk::DiskImage d; std::string err;
    if (!evk::DiskImage::load(disk, d, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::vector<float> L, R;
    for (auto& name : voices) {
        const evk::Voice* v = nullptr;
        for (auto& c : d.voices) if (c.name == name && c.decoded) v = &c;
        if (!v) { std::fprintf(stderr, "no voice \"%s\"\n", name.c_str()); continue; }
        const double t0 = L.size() / 44100.0;
        play(*v, *full, L, R);
        L.resize(L.size() + 22050, 0.f); R.resize(R.size() + 22050, 0.f);
        const double t1 = L.size() / 44100.0;
        play(*v, *pocket, L, R);
        L.resize(L.size() + 44100, 0.f); R.resize(R.size() + 44100, 0.f);
        std::printf("%d:%04.1f  %-10s  full ROM, then pocket at %d:%04.1f\n", int(t0) / 60, std::fmod(t0, 60.0), name.c_str(), int(t1) / 60, std::fmod(t1, 60.0));
    }
    float peak = 0;
    for (size_t i = 0; i < L.size(); ++i) peak = std::max({ peak, std::abs(L[i]), std::abs(R[i]) });
    if (peak > 0.89f) for (size_t i = 0; i < L.size(); ++i) { L[i] *= 0.89f / peak; R[i] *= 0.89f / peak; }
    writeStereoWav(demoOut.c_str(), L, R, 44100);
    std::printf("wrote %s (%.1f s)\n", demoOut.c_str(), L.size() / 44100.0);
    return 0;
}
