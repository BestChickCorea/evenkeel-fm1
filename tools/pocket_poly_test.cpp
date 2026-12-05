// pocket_poly_test: the SY77's polyphony in the pocket engine. 16 FM + 16 sample element voices at most; a note
// beyond that takes the oldest note's voices (released ones first), which fade out instead of clicking.
// usage: pocket_poly_test POCKET.ekpr BANK.ekpb
#include "PocketVoice.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

static void run(const char* what, const evkp_voice& v, const std::vector<uint8_t>& rom, int notes, int expectFm, int expectWm) {
    auto s = std::make_unique<evkp_synth>();
    evkp_init(s.get(), 44100.f, rom.data(), uint32_t(rom.size()));
    evkp_set_voice(s.get(), &v);
    static float L[128], R[128];
    float prev = 0, worstJump = 0, typical = 0;
    for (int k = 0; k < notes; ++k) {
        evkp_note_on(s.get(), 36 + 2 * k, 100);
        for (int b = 0; b < 8; ++b) {
            evkp_render(s.get(), L, R, 128);
            for (int i = 0; i < 128; ++i) {
                const float j = std::fabs(L[i] - prev); prev = L[i];
                if (j > worstJump) worstJump = j;
                typical += std::fabs(L[i]);
            }
        }
    }
    for (int b = 0; b < 4; ++b) evkp_render(s.get(), L, R, 128);     // the stolen ones finish fading
    int fm = 0, wm = 0;
    evkp_active_elements(s.get(), &fm, &wm);
    std::printf("%-30s %2d notes held: %2d FM + %2d sample element voices (expected %d + %d)\n", what, notes, fm, wm, expectFm, expectWm);
    CHECK(fm == expectFm && wm == expectWm, "%s: %d + %d", what, fm, wm);
}

int main(int argc, char** argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: %s POCKET.ekpr BANK.ekpb\n", argv[0]); return 1; }
    std::ifstream rf(argv[1], std::ios::binary); std::vector<uint8_t> rom((std::istreambuf_iterator<char>(rf)), {});
    std::ifstream bf(argv[2], std::ios::binary); std::vector<uint8_t> bb((std::istreambuf_iterator<char>(bf)), {});
    std::vector<evkp_voice> vs; evk::pocket::readBank(bb, vs);
    const evkp_voice *four = nullptr, *oneFm = nullptr, *oneWm = nullptr, *pair = nullptr;
    for (auto& v : vs) {
        if (v.isDrumSet || v.mono) continue;
        int f = 0, a = 0;
        for (int e = 0; e < v.numElements; ++e) {
            const auto& el = v.elements[e];
            if (el.noteLo > 36 || el.noteHi < 100 || el.velLo > 100 || el.velHi < 100) { f = a = -99; break; }   // whole keyboard only
            (el.type ? a : f)++;
        }
        if (f == 2 && a == 2 && !four) four = &v;
        if (f == 1 && a == 0 && !oneFm) oneFm = &v;
        if (f == 0 && a == 1 && !oneWm) oneWm = &v;
        if (f == 1 && a == 1 && !pair) pair = &v;
    }
    if (four) run((std::string("2FM+2WM ") + four->name).c_str(), *four, rom, 12, 16, 16);
    if (pair) run((std::string("1FM+1WM ") + pair->name).c_str(), *pair, rom, 20, 16, 16);
    if (oneFm) run((std::string("1FM ") + oneFm->name).c_str(), *oneFm, rom, 20, 16, 0);
    if (oneWm) run((std::string("1WM ") + oneWm->name).c_str(), *oneWm, rom, 20, 0, 16);
    if (oneFm) run((std::string("1FM, 6 notes ") + oneFm->name).c_str(), *oneFm, rom, 6, 6, 0);
    CHECK(four && pair && oneFm && oneWm, "the bank lacks a voice of every kind");
    if (fails) { std::printf("%d polyphony checks failed\n", fails); return 1; }
    std::printf("all polyphony checks passed\n");
    return 0;
}
