// pocket_engine_test: the pocket engine (pocket/evkp.c) against Evenkeel's own (core/FmEngine), note for note.
// Both play the pocket wave ROM (Evenkeel's engine reads it unpacked, as WAVs), dry, so what differs is the engine.
// For each voice: a phrase (an arpeggio, then a chord held and let go; a drum set: a run over its keys), the level of
// each 50 ms of it, and how far apart the two are. Also checks the bank file round trip.
// usage: pocket_engine_test POCKET.ekpr POCKET_WAVS_DIR DISK.T0x [--wav OUT.wav] [--nosavings] [--xm] ["Voice" ...]   (no voices: all of them)
#include "FmEngine.h"
#include "PocketRom.h"
#include "PocketVoice.h"
#include "StereoWav.h"
#include "pocket_render.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>

namespace {
using namespace pocketqa;

double db(double x) { return 10 * std::log10(x + 1e-20); }

} // namespace

int main(int argc, char** argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: %s POCKET.ekpr POCKET_WAVS_DIR DISK [--wav OUT.wav] [voices]\n", argv[0]); return 1; }
    std::ifstream rf(argv[1], std::ios::binary);
    std::vector<uint8_t> rom((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    auto bank = std::make_unique<evk::WaveBank>();
    std::string rep;
    if (bank->loadFolder(argv[2], rep) < 100) { std::fprintf(stderr, "no pocket waves in %s\n", argv[2]); return 1; }
    evk::DiskImage d; std::string err;
    if (!evk::DiskImage::load(argv[3], d, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::string wavOut;
    bool fit = false, xm = false;
    std::vector<std::string> names;
    for (int i = 4; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--wav") && i + 1 < argc) wavOut = argv[++i];
        else if (!std::strcmp(argv[i], "--nosavings")) gSavings = false;
        else if (!std::strcmp(argv[i], "--fit")) fit = true;
        else if (!std::strcmp(argv[i], "--xm")) xm = true;
        else names.push_back(argv[i]);
    }
    // --xm: the voices with both kinds of element, their sample elements switched to "waveform = FM" (no disk voice
    // here uses it, so this is how it gets tested)
    if (xm) {
        for (auto& v : d.voices) {
            bool f = false, a = false;
            for (auto& e : v.elements) (e.type == evk::Element::Type::WM ? a : f) = true;
            if (!(f && a) || v.isDrumSet) { v.decoded = false; continue; }
            for (auto& e : v.elements) if (e.type == evk::Element::Type::WM) e.wm.source = evk::WmElement::Fm;
        }
    }
    std::vector<const evk::Voice*> voices;
    for (auto& v : d.voices) {
        if (!v.decoded) continue;
        if (names.empty() || std::find(names.begin(), names.end(), v.name) != names.end()) voices.push_back(&v);
    }
    int fails = 0;
    // the bank round trip
    {
        std::vector<evkp_voice> pv;
        for (auto* v : voices) pv.push_back(evk::pocket::toPocket(*v));
        std::vector<evkp_voice> back;
        const bool ok = evk::pocket::readBank(evk::pocket::makeBank(pv), back) && back.size() == pv.size() &&
                        (pv.empty() || std::memcmp(back.data(), pv.data(), pv.size() * sizeof(evkp_voice)) == 0);
        std::printf("bank: %zu voices of %zu bytes, round trip %s\n", pv.size(), sizeof(evkp_voice), ok ? "ok" : "FAILED");
        if (!ok) ++fails;
    }
    std::vector<float> AL, AR;
    double worstVoice = 0;
    struct Row { double fm, ops, wm, flt, ns, samples; };
    std::vector<Row> rows;
    double load = 0, loadSamples = 0, totFm = 0, totOps = 0, totWm = 0, totFlt = 0;
    std::printf("%-11s %8s %8s %8s %8s  %s\n", "voice", "C++ dB", "C dB", "diff", "worst", "left out");
    for (auto* v : voices) {
        std::string notes;
        const evkp_voice pv = evk::pocket::toPocket(*v, &notes);
        std::vector<float> l1, r1, l2, r2;
        renderCpp(*v, *bank, l1, r1);
        gSeconds = 0;
        renderC(pv, rom, l2, r2);
        rows.push_back({ double(gStats.fmElementSamples), double(gStats.operatorSamples), double(gStats.sampleElementSamples),
                         double(gStats.filterSamples), gSeconds * 1e9, double(gStats.samples) });
        load += double(evkp_load(&gStats, 44100.f)) * gStats.samples; loadSamples += gStats.samples;
        totFm += gStats.fmElementSamples; totOps += gStats.operatorSamples; totWm += gStats.sampleElementSamples; totFlt += gStats.filterSamples;
        // level per 50 ms, compared where the C++ is within 40 dB of its loudest
        const size_t w = 2205, n = std::min(l1.size(), l2.size());
        double e1 = 0, e2 = 0, worst = 0, peak = 0;
        std::vector<double> a, b;
        for (size_t p = 0; p + w <= n; p += w) {
            double s1 = 0, s2 = 0;
            for (size_t i = p; i < p + w; ++i) { s1 += double(l1[i]) * l1[i] + double(r1[i]) * r1[i]; s2 += double(l2[i]) * l2[i] + double(r2[i]) * r2[i]; }
            a.push_back(s1); b.push_back(s2); e1 += s1; e2 += s2; peak = std::max(peak, s1);
        }
        size_t worstAt = 0;
        for (size_t k = 0; k < a.size(); ++k) if (a[k] > peak * 1e-4 && std::abs(db(a[k]) - db(b[k])) > worst) { worst = std::abs(db(a[k]) - db(b[k])); worstAt = k; }
        if (std::getenv("EVKP_DETAIL")) {
            std::printf("  worst at %.2f s:", double(worstAt) * 0.05);
            for (size_t k = 0; k < a.size(); k += 2) std::printf(" %.0f/%.0f", db(a[k] / double(w)), db(b[k] / double(w)));
            std::printf("\n");
        }
        const double diff = db(e2) - db(e1);
        std::printf("%-11s %8.1f %8.1f %+8.2f %8.1f  %s\n", v->name.c_str(), db(e1 / double(n)), db(e2 / double(n)), diff, worst, notes.c_str());
        if (e1 > 0) worstVoice = std::max(worstVoice, std::abs(diff));
        if (!wavOut.empty()) {
            AL.insert(AL.end(), l1.begin(), l1.end()); AR.insert(AR.end(), r1.begin(), r1.end());
            AL.resize(AL.size() + 22050, 0.f); AR.resize(AR.size() + 22050, 0.f);
            AL.insert(AL.end(), l2.begin(), l2.end()); AR.insert(AR.end(), r2.begin(), r2.end());
            AL.resize(AL.size() + 44100, 0.f); AR.resize(AR.size() + 44100, 0.f);
        }
    }
    std::printf("largest difference in a voice's overall level: %.2f dB\n", worstVoice);
    std::printf("work (savings %s): FM element-samples %.0f, operators computed %.0f (%.2f of 6 a sample), sample element-samples %.0f, filters run %.0f\n",
                gSavings ? "on" : "off", totFm, totOps, totFm > 0 ? totOps / totFm : 0.0, totWm, totFlt);
    std::printf("load model: average %.1f%% of the FM-1 over the test phrases\n", loadSamples > 0 ? 100 * load / loadSamples : 0.0);
    if (fit) {
        // least squares: ns = a fm + b ops + c wm + d filters (normal equations, 4x4)
        double A[4][5] = {};
        for (auto& r : rows) {
            const double x[4] = { r.fm, r.ops, r.wm, r.flt };
            for (int i = 0; i < 4; ++i) { for (int j = 0; j < 4; ++j) A[i][j] += x[i] * x[j]; A[i][4] += x[i] * r.ns; }
        }
        for (int c = 0; c < 4; ++c) {
            int piv = c; for (int r = c + 1; r < 4; ++r) if (std::abs(A[r][c]) > std::abs(A[piv][c])) piv = r;
            for (int j = 0; j < 5; ++j) std::swap(A[c][j], A[piv][j]);
            for (int r = 0; r < 4; ++r) if (r != c && A[c][c] != 0) { const double f = A[r][c] / A[c][c]; for (int j = 0; j < 5; ++j) A[r][j] -= f * A[c][j]; }
        }
        const double a = A[0][4] / A[0][0], b = A[1][4] / A[1][1], c = A[2][4] / A[2][2], d = A[3][4] / A[3][3];
        std::printf("fit (ns): FM element base %.1f, operator %.1f, sample element %.1f, filter %.1f -> full FM element %.1f\n", a, b, c, d, a + 6 * b + d);
    }
    if (!wavOut.empty()) {
        float pk = 0; for (size_t i = 0; i < AL.size(); ++i) pk = std::max({ pk, std::abs(AL[i]), std::abs(AR[i]) });
        if (pk > 0.89f) for (size_t i = 0; i < AL.size(); ++i) { AL[i] *= 0.89f / pk; AR[i] *= 0.89f / pk; }
        writeStereoWav(wavOut.c_str(), AL, AR, 44100);
    }
    return fails ? 1 : 0;
}
