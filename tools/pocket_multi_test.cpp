// pocket_multi_test: multi mode, the pocket engine against Evenkeel's, on each disk's own song.
// For every multi in the bank: the disk's song (its first SECONDS) played through that multi, by both engines, through
// the multi's effects (POCKET_DRY=1: dry).
// Evenkeel's side is 16 of its synths with the multi's part settings, mixed as its PartRack mixes them (half, the
// part's volume, controllers 7 and 11, squared); the pocket's is one synth in multi mode, its 16 parts sharing the
// 16 + 16 element voices. Both take each event at the start of the 128-sample block it falls in, as the bench does.
// Writes, for the bench:
//   OUTDIR/multi/NN.wav        Evenkeel's take (the full wave folder), NN = the multi's number in the bank (1-based)
//   OUTDIR/songs/K.json        the song's events, for disk K (0-based, in the order given): [[seconds, channel,
//                              kind, a, b], ...], kind 0 note on, 1 note off, 2 controller, 3 bend, 4 pressure
//   OUTDIR/multis.json         per multi: disk, song, level differences, load, most element voices at once, parts
// usage: pocket_multi_test POCKET.ekpr POCKET_WAVS FULL_WAVES BANK.ekpb OUTDIR SECONDS DISK [DISK ...]
//   (POCKET_MULTI_FM1=1 also writes the pocket's take as NN-fm1.wav)
#include "FmEngine.h"
#include "Effects.h"
#include "evkp_fx.h"
#include "PocketVoice.h"
#include "SongPlayer.h"
#include "Utf8Path.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {
const bool gFx = std::getenv("POCKET_DRY") == nullptr;

struct Ev { size_t at; int ch, kind, a, b; };      // at: sample; kind as in the json

double db(double x) { return 10 * std::log10(x + 1e-20); }
float squared(int v) { const float x = std::clamp(v, 0, 127) / 127.f; return x * x; }

std::vector<Ev> songEvents(const evk::DiskImage& d, double seconds, size_t& total) {
    const int sr = 44100;
    evk::SongPlayer player; player.setSong(&d.song); player.play();
    total = size_t(seconds * sr) / 128 * 128;
    std::vector<Ev> out;
    std::vector<evk::SeqEvent> ev;
    for (size_t p = 0; p < total; p += 128) {
        ev.clear();
        player.process(128, sr, d.song.tempoGuess, ev);
        for (auto& e : ev) {
            int kind = -1, a = e.a, b = e.b;
            switch (e.kind) {
                case evk::SeqEvent::NoteOn: kind = e.b > 0 ? 0 : 1; break;
                case evk::SeqEvent::NoteOff: kind = 1; break;
                case evk::SeqEvent::Control: kind = 2; break;
                case evk::SeqEvent::Bend: kind = 3; a = (e.b << 7) | e.a; b = 0; break;
                case evk::SeqEvent::Aftertouch: kind = 4; break;
                case evk::SeqEvent::AllOff: kind = 2; a = 120; b = 0; break;     // (Evenkeel's parts cut at once)
                default: break;
            }
            if (kind >= 0) out.push_back({ p, e.channel & 15, kind, a, b });
        }
    }
    total += size_t(2 * sr);         // (and 2 s more, with no new events)
    return out;
}

void writeWav16(const std::string& path, const std::vector<float>& L, const std::vector<float>& R) {
    std::ofstream o(evk::u8path(path), std::ios::binary);
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) o.put(char((v >> (8 * i)) & 255)); };
    auto u16 = [&](unsigned v) { o.put(char(v & 255)); o.put(char((v >> 8) & 255)); };
    const uint32_t data = uint32_t(L.size() * 4);
    o.write("RIFF", 4); u32(36 + data); o.write("WAVEfmt ", 8); u32(16); u16(1); u16(2); u32(44100); u32(44100 * 4); u16(4); u16(16);
    o.write("data", 4); u32(data);
    for (size_t i = 0; i < L.size(); ++i)
        for (float v : { L[i], R[i] }) u16(unsigned(uint16_t(int16_t(std::clamp(std::lround(double(v) * 32767.0), -32767L, 32767L)))));
}

// Evenkeel's side
void renderCpp(const evk::DiskImage& d, const evk::Multi& m, const evkp_multi& pm, const evk::WaveBank& bank,
               const std::vector<Ev>& ev, size_t total, std::vector<float>& L, std::vector<float>& R) {
    const int sr = 44100;
    std::vector<std::unique_ptr<evk::FmSynth>> syn(16);
    std::vector<evk::Voice> voices(16);
    float vol[16], cc7[16], cc11[16];
    int shift[16];
    for (int c = 0; c < 16; ++c) {
        vol[c] = 0.5f * squared(pm.parts[c].volume); cc7[c] = cc11[c] = 1.f; shift[c] = pm.parts[c].noteShift;
        const auto& mp = m.parts[c];
        if (pm.parts[c].voice == 0xFFFF || !(pm.parts[c].outputs & 3)) continue;
        voices[size_t(c)] = d.voices[size_t(mp.voiceNumber - 1)];
        auto& v = voices[size_t(c)];
        // dry: one output pair, as the pocket mixes it: every element that is heard to group 1. With the effects: to
        // the part's output groups (an element the voice switches off stays off, as on the FM1)
        const bool o1 = gFx ? (pm.parts[c].outputs & 1) != 0 : true, o2 = gFx && (pm.parts[c].outputs & 2) != 0;
        for (auto& e : v.elements) if (e.sw.out1 || e.sw.out2) { e.sw.out1 = o1; e.sw.out2 = o2; }
        for (auto& k : v.drumKeys) if (k.out1 || k.out2) { k.out1 = o1; k.out2 = o2; }
        syn[size_t(c)] = std::make_unique<evk::FmSynth>();
        auto& s = *syn[size_t(c)];
        s.setSampleRate(sr); s.setWaveBank(&bank); s.setChannelVolumeHandledOutside(true);
        s.setVoice(&v);
        s.setPartTuning(pm.parts[c].tune * 1.171875f);
        s.setStaticPan(pm.parts[c].pan == 0 ? -999 : std::clamp(int(pm.parts[c].pan) - 32, -31, 31));
    }
    L.assign(total, 0.f); R.assign(total, 0.f);
    std::vector<float> g(4 * 128), sum(4 * 128), o(4 * 128);
    evk::EffectRack rack; rack.prepare(sr, 128); rack.set(m.effects);
    size_t next = 0;
    for (size_t p = 0; p < total; p += 128) {
        const int n = int(std::min<size_t>(128, total - p));
        std::fill(sum.begin(), sum.end(), 0.f);
        for (; next < ev.size() && ev[next].at < p + size_t(n); ++next) {
            const Ev& e = ev[next];
            auto* s = syn[size_t(e.ch)].get();
            if (e.kind == 2 && e.a == 7) cc7[e.ch] = squared(e.b);
            if (e.kind == 2 && e.a == 11) cc11[e.ch] = squared(e.b);
            if (!s) continue;
            const int note = std::clamp(e.a + shift[e.ch], 0, 127);
            switch (e.kind) {
                case 0: s->noteOn(note, e.b); break;
                case 1: s->noteOff(note); break;
                case 2: if (e.a == 120) s->allNotesOff(); else s->controller(e.a, e.b); break;
                case 3: s->pitchBend(e.a); break;
                case 4: s->channelPressure(e.a); break;
            }
        }
        for (int c = 0; c < 16; ++c) {
            if (!syn[size_t(c)]) continue;
            std::fill(g.begin(), g.end(), 0.f);
            float* bus[4] = { g.data(), g.data() + 128, g.data() + 256, g.data() + 384 };
            syn[size_t(c)]->render(bus, n);
            const float k = vol[c] * cc7[c] * cc11[c];
            for (size_t i = 0; i < 4 * 128; ++i) sum[i] += g[i] * k;
        }
        float* bus[4] = { sum.data(), sum.data() + 128, sum.data() + 256, sum.data() + 384 };
        if (gFx) {
            rack.process(bus, o.data(), o.data() + 128, o.data() + 256, o.data() + 384, n);
            for (int i = 0; i < n; ++i) { L[p + size_t(i)] = o[size_t(i)] + o[size_t(256 + i)]; R[p + size_t(i)] = o[size_t(128 + i)] + o[size_t(384 + i)]; }
        } else for (int i = 0; i < n; ++i) { L[p + size_t(i)] = bus[0][i]; R[p + size_t(i)] = bus[1][i]; }
    }
}

// the pocket's side
void renderC(const evkp_multi& pm, const std::vector<evkp_voice>& voices, const std::vector<uint8_t>& rom,
             const std::vector<Ev>& ev, size_t total, std::vector<float>& L, std::vector<float>& R,
             double& loadAvg, double& loadPeak, int& peakFm, int& peakWm, int& steals, int& tails) {
    auto s = std::make_unique<evkp_synth>();
    evkp_init(s.get(), 44100.f, rom.data(), uint32_t(rom.size()));
    evkp_set_multi(s.get(), &pm, voices.data(), int(voices.size()));
    auto fx = std::make_unique<evkp_fx>();
    evkp_fx_init(fx.get(), 44100.f); evkp_fx_set(fx.get(), pm.fx);
    std::vector<float> g(4 * 128);
    L.assign(total, 0.f); R.assign(total, 0.f);
    size_t next = 0;
    loadAvg = loadPeak = 0; peakFm = peakWm = 0; steals = tails = 0;
    int blocks = 0;
    for (size_t p = 0; p < total; p += 128) {
        const int n = int(std::min<size_t>(128, total - p));
        for (; next < ev.size() && ev[next].at < p + size_t(n); ++next) {
            const Ev& e = ev[next];
            switch (e.kind) {
                case 0: evkp_midi_note_on(s.get(), e.ch, e.a, e.b); break;
                case 1: evkp_midi_note_off(s.get(), e.ch, e.a); break;
                case 2: evkp_midi_controller(s.get(), e.ch, e.a, e.b); break;
                case 3: evkp_midi_pitch_bend(s.get(), e.ch, e.a); break;
                case 4: evkp_midi_pressure(s.get(), e.ch, e.a); break;
            }
        }
        if (gFx) {
            float* const gp[4] = { g.data(), g.data() + 128, g.data() + 256, g.data() + 384 };
            evkp_render_groups(s.get(), gp, n);
            evkp_fx_process(fx.get(), gp, L.data() + p, R.data() + p, n);
        } else evkp_render(s.get(), L.data() + p, R.data() + p, n);
        evkp_stats st; evkp_take_stats(s.get(), &st);
        const double l = evkp_load(&st, 44100.f) + (gFx ? evkp_effects_load(evkp_fx_ns(fx.get())) : 0.0);
        loadAvg += l; loadPeak = std::max(loadPeak, l); ++blocks; steals += int(st.steals); tails += int(st.tailsCut);
        int f = 0, a = 0; evkp_active_elements(s.get(), &f, &a);
        peakFm = std::max(peakFm, f); peakWm = std::max(peakWm, a);
    }
    if (blocks) loadAvg /= blocks;
    const size_t lat = gFx ? size_t(evkp_fx_latency(fx.get())) : 0;
    if (lat) { L.erase(L.begin(), L.begin() + long(lat)); R.erase(R.begin(), R.begin() + long(lat)); L.resize(total, 0.f); R.resize(total, 0.f); }
}

double worstGap(const std::vector<float>& L1, const std::vector<float>& R1, const std::vector<float>& L2, const std::vector<float>& R2) {
    const size_t w = 2205, n = std::min(L1.size(), L2.size());
    std::vector<double> a, b; double peak = 0;
    for (size_t p = 0; p + w <= n; p += w) {
        double s1 = 0, s2 = 0;
        for (size_t i = p; i < p + w; ++i) { s1 += double(L1[i]) * L1[i] + double(R1[i]) * R1[i]; s2 += double(L2[i]) * L2[i] + double(R2[i]) * R2[i]; }
        a.push_back(s1); b.push_back(s2); peak = std::max(peak, s1);
    }
    double worst = 0;
    for (size_t k = 0; k < a.size(); ++k) if (a[k] > peak * 1e-4) worst = std::max(worst, std::abs(db(a[k]) - db(b[k])));
    return worst;
}
double energy(const std::vector<float>& L, const std::vector<float>& R) { double e = 0; for (size_t i = 0; i < L.size(); ++i) e += double(L[i]) * L[i] + double(R[i]) * R[i]; return e; }
std::string jsonText(const std::string& s) { std::string o = "\""; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if (unsigned(c) >= 32) o += c; } return o + "\""; }

} // namespace

int main(int argc, char** argv) {
    if (argc < 8) { std::fprintf(stderr, "usage: %s POCKET.ekpr POCKET_WAVS FULL_WAVES BANK.ekpb OUTDIR SECONDS DISK [DISK ...]\n", argv[0]); return 1; }
    std::ifstream rf(argv[1], std::ios::binary); std::vector<uint8_t> rom((std::istreambuf_iterator<char>(rf)), {});
    std::string rep;
    auto pocketWaves = std::make_unique<evk::WaveBank>(), fullWaves = std::make_unique<evk::WaveBank>();
    if (pocketWaves->loadFolder(argv[2], rep) < 100 || fullWaves->loadFolder(argv[3], rep) < 100) { std::fprintf(stderr, "wave folders missing\n"); return 1; }
    std::ifstream bf(argv[4], std::ios::binary); std::vector<uint8_t> bb((std::istreambuf_iterator<char>(bf)), {});
    std::vector<evkp_voice> voices; std::vector<evkp_multi> multis;
    if (!evk::pocket::readBank(bb, voices, &multis)) { std::fprintf(stderr, "not a pocket bank: %s\n", argv[4]); return 1; }
    const std::string out = argv[5];
    const double seconds = std::atof(argv[6]);
    std::filesystem::create_directories(evk::u8path(out + "/multi"));
    std::filesystem::create_directories(evk::u8path(out + "/songs"));
    std::vector<evk::DiskImage> disks(size_t(argc - 7));
    for (int a = 7; a < argc; ++a) { std::string err; if (!evk::DiskImage::load(argv[a], disks[size_t(a - 7)], err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; } }

    // the songs' events, once per disk
    std::vector<std::vector<Ev>> songs(disks.size());
    std::vector<size_t> lengths(disks.size(), 0);
    for (size_t k = 0; k < disks.size(); ++k) {
        if (disks[k].song.empty()) continue;
        songs[k] = songEvents(disks[k], seconds, lengths[k]);
        if (const char* solo = std::getenv("POCKET_MULTI_SOLO")) {      // one part alone (for finding a difference)
            const int c = std::atoi(solo);
            songs[k].erase(std::remove_if(songs[k].begin(), songs[k].end(), [c](const Ev& e) { return e.ch != c; }), songs[k].end());
        }
        std::ofstream js(evk::u8path(out + "/songs/" + std::to_string(k) + ".json"));
        js << "[";
        for (size_t i = 0; i < songs[k].size(); ++i) {
            const Ev& e = songs[k][i];
            char t[24]; std::snprintf(t, sizeof t, "%.5f", double(e.at) / 44100.0);
            js << (i ? "," : "") << "[" << t << "," << e.ch << "," << e.kind << "," << e.a << "," << e.b << "]";
        }
        js << "]\n";
    }

    std::ofstream js(evk::u8path(out + "/multis.json"));
    js << "[\n";
    int written = 0;
    for (size_t mi = 0; mi < multis.size(); ++mi) {
        // the disk and multi it came from: the one whose conversion gives these bytes
        int disk = -1; const evk::Multi* src = nullptr; std::string notes;
        for (size_t k = 0; k < disks.size() && !src; ++k) {
            std::vector<int> where(disks[k].voices.size(), -1);
            for (size_t v = 0; v < disks[k].voices.size(); ++v) {
                if (!disks[k].voices[v].decoded) continue;
                const evkp_voice p = evk::pocket::toPocket(disks[k].voices[v]);
                for (size_t q = 0; q < voices.size(); ++q) if (std::memcmp(&voices[q], &p, sizeof p) == 0) { where[v] = int(q); break; }
            }
            for (auto& m : disks[k].multis) {
                std::string n;
                const evkp_multi pm = evk::pocket::toPocketMulti(m, where, &n);
                if (std::memcmp(&pm, &multis[mi], sizeof pm) == 0) { src = &m; disk = int(k); notes = n; break; }
            }
        }
        if (!src) { std::fprintf(stderr, "multi %zu isn't on these disks\n", mi + 1); continue; }
        const auto& d = disks[size_t(disk)];
        std::string kind;
        int playing = 0;
        for (auto& p : multis[mi].parts) playing += p.voice != 0xFFFF && (p.outputs & 3);
        std::vector<float> fl, fr, pl, pr, cl, cr;
        double loadAvg = 0, loadPeak = 0; int peakFm = 0, peakWm = 0, steals = 0, tails = 0;
        const bool song = !songs[size_t(disk)].empty();
        if (song) {
            renderCpp(d, *src, multis[mi], *fullWaves, songs[size_t(disk)], lengths[size_t(disk)], fl, fr);
            renderCpp(d, *src, multis[mi], *pocketWaves, songs[size_t(disk)], lengths[size_t(disk)], pl, pr);
            renderC(multis[mi], voices, rom, songs[size_t(disk)], lengths[size_t(disk)], cl, cr, loadAvg, loadPeak, peakFm, peakWm, steals, tails);
            char name[32]; std::snprintf(name, sizeof name, "%02zu", mi + 1);
            writeWav16(out + "/multi/" + name + ".wav", fl, fr);
            if (std::getenv("POCKET_MULTI_FM1")) writeWav16(out + "/multi/" + name + "-fm1.wav", cl, cr);
        }
        const double eF = energy(fl, fr), eP = energy(pl, pr), eC = energy(cl, cr);
        double takeDb = -200, peak = 0;
        if (song) { for (size_t i = 0; i < fl.size(); ++i) peak = std::max({ peak, double(std::abs(fl[i])), double(std::abs(fr[i])) }); takeDb = db(eF / double(2 * fl.size())); }
        js << (written++ ? ",\n" : "") << "{\"n\":" << mi + 1 << ",\"name\":" << jsonText(src->name) << ",\"disk\":" << disk
           << ",\"diskName\":" << jsonText(std::filesystem::path(argv[7 + disk]).filename().string()) << ",\"multi\":" << src->number
           << ",\"song\":" << (song ? "true" : "false") << ",\"seconds\":" << seconds
           << ",\"engineDb\":" << (song ? std::round((db(eC) - db(eP)) * 100) / 100 : 0)
           << ",\"engineWorst\":" << (song ? std::round(worstGap(pl, pr, cl, cr) * 10) / 10 : 0)
           << ",\"heardDb\":" << (song ? std::round((db(eC) - db(eF)) * 100) / 100 : 0)
           << ",\"heardWorst\":" << (song ? std::round(worstGap(fl, fr, cl, cr) * 10) / 10 : 0)
           << ",\"loadAvg\":" << std::round(loadAvg * 1000) / 1000 << ",\"loadPeak\":" << std::round(loadPeak * 1000) / 1000
           << ",\"peakFm\":" << peakFm << ",\"peakWm\":" << peakWm << ",\"steals\":" << steals << ",\"tailsCut\":" << tails << ",\"parts\":" << playing
           << ",\"takeDb\":" << std::round(takeDb * 10) / 10 << ",\"takePeakDb\":" << std::round(20 * std::log10(peak + 1e-12) * 10) / 10
           << ",\"leftOut\":" << jsonText(notes) << "}";
        std::printf("%2zu %-20s %s M%-2d engine %+6.2f dB (worst %5.1f)  as heard %+6.2f dB (worst %5.1f)  load %4.1f%% peak %5.1f%%  voices %2d FM %2d sample, %d held notes taken, %d tails cut\n",
                    mi + 1, src->name.c_str(), d.song.empty() ? "-" : "song", src->number, song ? db(eC) - db(eP) : 0.0, song ? worstGap(pl, pr, cl, cr) : 0.0,
                    song ? db(eC) - db(eF) : 0.0, song ? worstGap(fl, fr, cl, cr) : 0.0, loadAvg * 100, loadPeak * 100, peakFm, peakWm, steals, tails);
        std::fflush(stdout);
    }
    js << "\n]\n";
    return 0;
}
