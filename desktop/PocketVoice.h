// Evenkeel - voices for the pocket engine (pocket/evkp.h): an SY77 voice as the pocket engine's bytes, and banks of them.
//
// A bank file: "EKPB" u16 version u16 voices u16 voiceBytes u16 multis, then the voices (evkp_voice, byte for byte: it
// is all bytes, so it lays out the same for every compiler), then the multis (evkp_multi; version 2 on). Plain C++.
#pragma once
#include "VoiceFileDisk.h"
#include "evkp.h"
#include <cstdint>
#include <string>
#include <vector>

namespace evk::pocket {

// The voice as the pocket engine plays it. `notes` (if given) says what it leaves out (beyond what the engine never
// does: the mod matrix, portamento, micro tuning, the voice's effects).
evkp_voice toPocket(const Voice& v, std::string* notes = nullptr);

// A multi as the pocket engine plays it. bankIndex: for each of the disk's voices, where it is in the bank (-1: not
// there). Parts on card or preset voices are off (the bank has the disk's own voices only); `notes` says which.
evkp_multi toPocketMulti(const Multi& m, const std::vector<int>& bankIndex, std::string* notes = nullptr);

std::vector<uint8_t> makeBank(const std::vector<evkp_voice>& voices, const std::vector<evkp_multi>& multis = {});
bool readBank(const std::vector<uint8_t>& bytes, std::vector<evkp_voice>& voices, std::vector<evkp_multi>* multis = nullptr);

} // namespace evk::pocket
