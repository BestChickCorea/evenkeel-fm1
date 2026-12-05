// evk_pocketbank: the voices and multis of SY77 disks as a pocket bank (desktop/PocketVoice.h), for the pocket engine
// and its browser page. Voices that are the same as one already in (same name, same data) go in once; a disk's
// multis follow its voices (those with at least one part playing a voice from the disk).
// usage: evk_pocketbank OUT.ekpb DISK.T0x [DISK.T0x ...]
#include "PocketVoice.h"
#include "Utf8Path.h"
#include <cstdio>
#include <cstring>
#include <fstream>

int main(int argc, char** argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: %s OUT.ekpb DISK [DISK ...]\n", argv[0]); return 1; }
    std::vector<evkp_voice> voices;
    std::vector<evkp_multi> multis;
    for (int a = 2; a < argc; ++a) {
        evk::DiskImage d; std::string err;
        if (!evk::DiskImage::load(argv[a], d, err)) { std::fprintf(stderr, "%s: %s\n", argv[a], err.c_str()); return 1; }
        int added = 0;
        std::vector<int> where(d.voices.size(), -1);     // each of the disk's voices in the bank
        for (size_t k = 0; k < d.voices.size(); ++k) {
            const auto& v = d.voices[k];
            if (!v.decoded) continue;
            std::string notes;
            const evkp_voice p = evk::pocket::toPocket(v, &notes);
            int at = -1;
            for (size_t q = 0; q < voices.size(); ++q) if (std::memcmp(&voices[q], &p, sizeof p) == 0) { at = int(q); break; }
            if (at < 0) {
                at = int(voices.size()); voices.push_back(p); ++added;
                if (!notes.empty()) std::printf("  %-10s leaves out: %s\n", v.name.c_str(), notes.c_str());
            }
            where[k] = at;
        }
        int multisAdded = 0;
        for (auto& m : d.multis) {
            std::string notes;
            const evkp_multi pm = evk::pocket::toPocketMulti(m, where, &notes);
            bool any = false;
            for (auto& p : pm.parts) any |= p.voice != 0xFFFF && (p.outputs & 3);
            if (!any) continue;
            bool dup = false;                              // the same multi again (another disk's copy) goes in once
            for (auto& q : multis) if (std::memcmp(&q, &pm, sizeof pm) == 0) { dup = true; break; }
            if (dup) continue;
            multis.push_back(pm); ++multisAdded;
        }
        std::printf("%s: %d voices, %d multis\n", argv[a], added, multisAdded);
    }
    const auto bytes = evk::pocket::makeBank(voices, multis);
    std::ofstream o(evk::u8path(argv[1]), std::ios::binary);
    o.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    std::printf("%s: %zu voices, %zu multis, %zu bytes\n", argv[1], voices.size(), multis.size(), bytes.size());
    return o ? 0 : 1;
}
