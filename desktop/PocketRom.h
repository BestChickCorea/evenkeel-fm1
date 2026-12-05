// Evenkeel - a pocket wave ROM: Evenkeel's 124 waves cut down to fit a small device (the M-VAVE FM-1 has 1 MB of
// flash in all, so the waves get a few hundred kilobytes). Each wave keeps one recording (the one nearest the middle of
// the keyboard), at a sample rate that suits it (a bass needs less than a hi-hat), its attack and a short loop
// (crossfaded, at the length where its end best matches its start) or, for a one-shot, as much as its share allows, faded at the end; then
// it's packed 4:1 as IMA ADPCM, the format small chips decode for almost nothing. The bytes are shared out so the
// whole ROM fits the budget: waves that need little give the rest to the ones that need more.
//
// The ROM is one file: a header, a table of waves, then the packed data, all little-endian:
//   "EKPR" u16 version u16 waves u32 totalBytes
//   per wave: u8 number-1 (0..123) u8 flags (1 = looped) u16 rate u8 root i8 level (half dB: the wave
//             is packed at full scale) u16 predictor-at-loop
//             u8 index-at-loop u8 start-index u32 samples u32 loopStart u32 dataOffset (from the file's start) u16 pad
//   data: 4-bit codes, low nibble first. The decoder starts at predictor 0 and the wave's start index, and each
//   time it reaches loopStart (going through, and going round) it takes the stored predictor and index.
// Plain C++, no JUCE.
#pragma once
#include "WmWaves.h"
#include <cstdint>
#include <string>
#include <vector>

namespace evk::pocket {

struct Settings {
    int budgetBytes = 256 * 1024;       // the whole file
    int maxRate = 32000;                // the highest rate a one-shot may keep (hi-hats, cymbals)
    int maxLoopedRate = 22050;          // and a looped wave
    int minLoopCycles = 2;              // a pitched loop is at least this many cycles (and at least minLoopSamples)
    int minLoopSamples = 256;
    // More than one recording a wave: for the waves listed (1-124; empty with zones > 1: every wave), besides the
    // recording nearest the middle (note 64), the ones nearest notes 40 and 86 where the wave has them at least an
    // octave from the middle one. Each plays the keys nearest its own note (split halfway between, as Evenkeel's
    // zones), so a high note isn't the middle recording sped up. Each recording takes its own share of the budget.
    int zones = 1;                      // 1, 2 (middle and high) or 3 (low, middle, high)
    std::vector<int> zoneWaves;
};

struct WaveInfo {                       // what the builder did with each wave (for the report)
    int number = 0;                     // 1-124
    std::string name;
    int rate = 0, samples = 0, loopStart = -1, bytes = 0;
    float rootNote = 60;
    float seconds() const { return rate ? float(samples) / float(rate) : 0.f; }
};

// Builds the ROM from a wave bank (the preset waves 1-112, then the card's 12 drum waves as 113-124).
std::vector<uint8_t> build(const WaveBank& bank, const Settings& s, std::vector<WaveInfo>* info = nullptr);

// Unpacks a ROM into zones (one per wave; index 0..123), as a device would play them. False if it isn't one.
// playSwell: a wave whose attack was cut plays its swell out before looping, as the engine plays it (false: the
// zone as stored).
bool decode(const std::vector<uint8_t>& rom, std::vector<WaveZone>& zones, std::vector<int>& numbers, bool playSwell = true);

// The IMA ADPCM codec (exposed for tests).
struct AdpcmState { int predictor = 0, index = 0; };
uint8_t adpcmEncode(float x, AdpcmState& st);          // x in -1..1
float adpcmDecode(uint8_t code, AdpcmState& st);

// Windowed-sinc resampling (offline quality), `ratio` = new rate / old rate.
std::vector<float> resample(const std::vector<float>& in, double ratio);
std::vector<float> resamplePeriodic(const std::vector<float>& in, int n);     // a loop, round to n samples

} // namespace evk::pocket
