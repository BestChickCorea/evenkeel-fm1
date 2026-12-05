// pocket_vf_test: the FM1 reads the SY77's own memory (engine/evkp_vf.c); this checks that what it makes of every
// voice and multi on the disks is byte for byte what the desktop converter makes (desktop/PocketVoice.cpp, from
// Evenkeel's decoder), and says how much room the SY77 layout takes.
// usage: pocket_vf_test DISK.T0x [DISK ...]
#include "PocketVoice.h"
#include "VoiceFileDisk.h"
#include "evkp_vf.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: %s DISK [DISK ...]\n", argv[0]); return 1; }
    int voices = 0, multis = 0, bad = 0;
    for (int a = 1; a < argc; ++a) {
        evk::DiskImage d; std::string err;
        if (!evk::DiskImage::load(argv[a], d, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        std::ifstream f(argv[a], std::ios::binary);
        const std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)), {});
        std::vector<int> where(64, -1);
        for (int k = 0; k < 64; ++k) {
            evkp_voice c;
            const int ok = evkp_vf_voice(raw.data(), uint32_t(raw.size()), k, &c);
            const auto& v = d.voices[size_t(k)];
            if (!v.decoded) { if (ok) { std::printf("%s voice %d: read here but not by Evenkeel\n", argv[a], k + 1); ++bad; } continue; }
            where[size_t(k)] = k;
            const evkp_voice p = evk::pocket::toPocket(v);
            ++voices;
            if (!ok || std::memcmp(&c, &p, sizeof c) != 0) {
                size_t at = 0; while (at < sizeof c && reinterpret_cast<const uint8_t*>(&c)[at] == reinterpret_cast<const uint8_t*>(&p)[at]) ++at;
                std::printf("%s voice %d %s: differs at byte %zu (%d here, %d desktop)\n", argv[a], k + 1, v.name.c_str(), at,
                            at < sizeof c ? reinterpret_cast<const uint8_t*>(&c)[at] : -1, at < sizeof c ? reinterpret_cast<const uint8_t*>(&p)[at] : -1);
                ++bad;
            }
        }
        for (int k = 0; k < 16; ++k) {
            evkp_multi c;
            evkp_vf_multi(raw.data(), uint32_t(raw.size()), k, &c);
            const evkp_multi p = evk::pocket::toPocketMulti(d.multis[size_t(k)], where);
            ++multis;
            if (std::memcmp(&c, &p, sizeof c) != 0) { std::printf("%s multi %d %s: differs\n", argv[a], k + 1, d.multis[size_t(k)].name.c_str()); ++bad; }
        }
    }
    std::printf("%d voices and %d multis read from the SY77's layout: %s\n", voices, multis, bad ? "DIFFERENCES" : "all the same as the desktop converter");
    std::printf("room: %d bytes for a memory of 64 voices and 16 multis (the engine's own form: %zu bytes a voice)\n", int(EVKP_VF_IMAGE), sizeof(evkp_voice));
    return bad ? 1 : 0;
}
