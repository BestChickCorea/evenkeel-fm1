// pocket_qa: what the browser test bench needs for its quality test, for every voice of a pocket bank:
//  - Evenkeel's own render of the test phrase (its engine, the full wave ROM, its effects; POCKET_DRY=1: dry), as OUTDIR/ref/NNN.wav, the
//    reference the page plays against the pocket engine;
//  - the voice report, OUTDIR/report.json: the pocket engine against Evenkeel's on the same (pocket) waves, and
//    against Evenkeel as you'd hear it (the full ROM); brightness both ways; the load model's average and peak; the
//    most element voices at once; what the voice uses that the pocket leaves out.
// usage: pocket_qa POCKET.ekpr POCKET_WAVS_DIR FULL_ROM_DIR BANK.ekpb OUTDIR DISK.T0x [DISK.T0x ...]
#include "Utf8Path.h"
#include "pocket_render.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace pocketqa;

namespace {

double db(double x) { return 10 * std::log10(x + 1e-20); }

double energy(const std::vector<float>& L, const std::vector<float>& R) {
    double e = 0; for (size_t i = 0; i < L.size(); ++i) e += double(L[i]) * L[i] + double(R[i]) * R[i]; return e;
}
// the largest gap, in dB, between two renders' 50 ms levels, where the first is within 40 dB of its loudest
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
// brightness: the frequency below which half the energy of the difference signal lies (first-difference weighting
// is enough to rank renders; this is a simple estimate from zero crossings of the mono sum)
double brightnessHz(const std::vector<float>& L, const std::vector<float>& R) {
    double num = 0, den = 0;
    for (size_t i = 1; i < L.size(); ++i) {
        const double x = L[i] + R[i], x0 = L[i - 1] + R[i - 1];
        num += (x - x0) * (x - x0); den += x * x;
    }
    if (den <= 0) return 0;
    // for a sine, sum (x - x0)^2 / sum x^2 = 4 sin^2(pi f / sr): invert it
    const double r = std::min(4.0, num / den);
    return std::asin(std::sqrt(r) / 2) * 44100.0 / 3.14159265358979;
}
std::string jsonText(const std::string& s) {
    std::string o = "\"";
    for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if (unsigned(c) >= 32) o += c; }
    return o + "\"";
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

} // namespace

int main(int argc, char** argv) {
    if (argc < 7) { std::fprintf(stderr, "usage: %s POCKET.ekpr POCKET_WAVS FULL_ROM BANK.ekpb OUTDIR DISK [DISK ...]\n", argv[0]); return 1; }
    std::ifstream rf(argv[1], std::ios::binary); std::vector<uint8_t> rom((std::istreambuf_iterator<char>(rf)), {});
    std::string rep;
    auto pocketWaves = std::make_unique<evk::WaveBank>(), fullWaves = std::make_unique<evk::WaveBank>();
    if (pocketWaves->loadFolder(argv[2], rep) < 100 || fullWaves->loadFolder(argv[3], rep) < 100) { std::fprintf(stderr, "wave folders missing\n"); return 1; }
    std::ifstream bf(argv[4], std::ios::binary); std::vector<uint8_t> bb((std::istreambuf_iterator<char>(bf)), {});
    std::vector<evkp_voice> bank;
    if (!evk::pocket::readBank(bb, bank)) { std::fprintf(stderr, "not a pocket bank: %s\n", argv[4]); return 1; }
    const std::string out = argv[5];
    std::filesystem::create_directories(evk::u8path(out + "/ref"));
    std::vector<evk::DiskImage> disks(size_t(argc - 6));
    for (int a = 6; a < argc; ++a) { std::string err; if (!evk::DiskImage::load(argv[a], disks[size_t(a - 6)], err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; } }

    std::ofstream js(evk::u8path(out + "/report.json"));
    js << "[\n";
    for (size_t i = 0; i < bank.size(); ++i) {
        const evk::Voice* src = nullptr; std::string notes;
        for (auto& d : disks) { for (auto& v : d.voices) {
            if (!v.decoded) continue;
            std::string n; const evkp_voice p = evk::pocket::toPocket(v, &n);
            if (std::memcmp(&p, &bank[i], sizeof p) == 0) { src = &v; notes = n; break; }
        } if (src) break; }
        if (!src) { std::fprintf(stderr, "voice %zu (%s) isn't on these disks\n", i + 1, bank[i].name); continue; }
        std::vector<float> fl, fr, pl, pr, cl, cr;
        std::vector<float> loads; int peakFm = 0, peakWm = 0;
        renderCpp(*src, *fullWaves, fl, fr);
        renderCpp(*src, *pocketWaves, pl, pr);
        renderC(bank[i], rom, cl, cr, &loads, &peakFm, &peakWm);
        char name[32]; std::snprintf(name, sizeof name, "%03zu", i + 1);
        writeWav16(out + "/ref/" + name + ".wav", fl, fr);
        if (std::getenv("POCKET_QA_FM1")) writeWav16(out + "/ref/" + name + "-fm1.wav", cl, cr);   // the FM1's own, for a look
        double peak = 0, sum = 0;
        for (size_t k = 0; k < fl.size(); ++k) { peak = std::max({ peak, double(std::abs(fl[k])), double(std::abs(fr[k])) }); sum += double(fl[k]) * fl[k] + double(fr[k]) * fr[k]; }
        const double takeDb = db(sum / double(std::max<size_t>(1, 2 * fl.size()))), peakDb = 20 * std::log10(peak + 1e-12);
        const double eFull = energy(fl, fr), ePocketWaves = energy(pl, pr), eC = energy(cl, cr);
        double loadAvg = 0, loadPeak = 0;
        for (float l : loads) { loadAvg += l; loadPeak = std::max(loadPeak, double(l)); }
        if (!loads.empty()) loadAvg /= double(loads.size());
        std::string kind;
        if (src->isDrumSet) kind = "drum set";
        else {
            int f = 0, a = 0; for (auto& e : src->elements) (e.type == evk::Element::Type::WM ? a : f)++;
            if (f) kind += std::to_string(f) + "FM";
            if (a) kind += (kind.empty() ? "" : "+") + std::to_string(a) + "WM";
        }
        js << (i ? ",\n" : "") << "{\"n\":" << i + 1 << ",\"name\":" << jsonText(src->name) << ",\"kind\":" << jsonText(kind)
           << ",\"engineDb\":" << std::round((db(eC) - db(ePocketWaves)) * 100) / 100
           << ",\"engineWorst\":" << std::round(worstGap(pl, pr, cl, cr) * 10) / 10
           << ",\"heardDb\":" << std::round((db(eC) - db(eFull)) * 100) / 100
           << ",\"heardWorst\":" << std::round(worstGap(fl, fr, cl, cr) * 10) / 10
           << ",\"brightFull\":" << std::lround(brightnessHz(fl, fr)) << ",\"brightPocket\":" << std::lround(brightnessHz(cl, cr))
           << ",\"loadAvg\":" << std::round(loadAvg * 1000) / 1000 << ",\"loadPeak\":" << std::round(loadPeak * 1000) / 1000
           << ",\"takeDb\":" << std::round(takeDb * 10) / 10 << ",\"takePeakDb\":" << std::round(peakDb * 10) / 10
           << ",\"fx\":" << (gFx ? "true" : "false") << ",\"fxLoad\":" << std::round(evkp_effects_load(gFxNs) * 1000) / 1000
           << ",\"peakFm\":" << peakFm << ",\"peakWm\":" << peakWm
           << ",\"leftOut\":" << jsonText(notes) << "}";
        std::printf("%3zu %-10s %-10s engine %+5.2f dB  as heard %+5.2f dB  load %4.1f%% peak %4.1f%%\n", i + 1, src->name.c_str(), kind.c_str(),
                    db(eC) - db(ePocketWaves), db(eC) - db(eFull), loadAvg * 100, loadPeak * 100);
    }
    js << "\n]\n";
    return 0;
}
