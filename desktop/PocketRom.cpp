#include "PocketRom.h"
#include "Mastering.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace evk::pocket {

namespace {

const int kStep[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
    27086, 29794, 32767 };
const int kIndexAdj[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

constexpr int kHeader = 12, kEntry = 24;

void put16(std::vector<uint8_t>& b, size_t at, unsigned v) { b[at] = uint8_t(v); b[at + 1] = uint8_t(v >> 8); }
void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + size_t(i)] = uint8_t(v >> (8 * i)); }
unsigned get16(const std::vector<uint8_t>& b, size_t at) { return unsigned(b[at]) | unsigned(b[at + 1]) << 8; }
uint32_t get32(const std::vector<uint8_t>& b, size_t at) { uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= uint32_t(b[at + size_t(i)]) << (8 * i); return v; }

double energyAbove(const std::vector<float>& x, double sr, double f) {
    if (f >= sr * 0.49) return 0;
    EqBiquad a, b; a.highPass(sr, f); b.highPass(sr, f);
    double hi = 0, all = 0;
    for (float v : x) { const float y = b.run(a.run(v, 0), 0); hi += double(y) * y; all += double(v) * v; }
    return all > 0 ? hi / all : 0;
}

// The rate a wave needs: the lowest whose band holds all but -30 dB of its energy (a small ROM's bargain: every
// doubling of the rate halves how long the wave can last).
int chooseRate(const std::vector<float>& x, double sr, int maxRate) {
    for (int r : { 11025, 16000, 22050, 32000, 44100 }) {
        if (r >= maxRate) return maxRate;
        if (energyAbove(x, sr, 0.45 * r) < 1e-3) return r;
    }
    return maxRate;
}

// The best loop length near `want` from `start`: the one whose start and end look most alike.
int bestLoop(const std::vector<float>& x, int start, int want, int lo, int hi) {
    const int w = std::min(256, std::max(32, want / 4));
    hi = std::min(hi, int(x.size()) - start - w);
    if (hi <= lo) return std::max(1, std::min(want, int(x.size()) - start));
    double best = -2; int bestL = std::clamp(want, lo, hi);
    for (int L = lo; L <= hi; ++L) {
        double xy = 0, xx = 0, yy = 0;
        for (int i = 0; i < w; ++i) { const double a = x[size_t(start + i)], b = x[size_t(start + L + i)]; xy += a * b; xx += a * a; yy += b * b; }
        const double c = xy / std::sqrt(xx * yy + 1e-20) - 0.2 * std::abs(double(L - want)) / double(std::max(1, want));
        if (c > best) { best = c; bestL = L; }
    }
    return bestL;
}

struct Plan {
    int number = 0; std::string name;
    std::vector<float> x;                 // at `rate`
    int rate = 22050; float root = 60;
    bool looped = false;
    int loopStart = 0, loopLen = 0;       // the original's, at `rate`
    int need = 0, least = 0, given = 0;
    int swellTau = 0; float swellDb = 0;
    std::vector<float> beforeLoop;        // after a splice: what led up to the loop in the original, at its own level  // a cut attack's lost level contour (see the splice below), at `rate`
};

} // namespace

uint8_t adpcmEncode(float x, AdpcmState& st) {
    const int s = std::clamp(int(std::lround(double(x) * 32767.0)), -32768, 32767);
    int diff = s - st.predictor, step = kStep[st.index], code = 0;
    if (diff < 0) { code = 8; diff = -diff; }
    int delta = step >> 3;
    if (diff >= step) { code |= 4; diff -= step; delta += step; }
    step >>= 1; if (diff >= step) { code |= 2; diff -= step; delta += step; }
    step >>= 1; if (diff >= step) { code |= 1; delta += step; }
    st.predictor = std::clamp(st.predictor + ((code & 8) ? -delta : delta), -32768, 32767);
    st.index = std::clamp(st.index + kIndexAdj[code & 7], 0, 88);
    return uint8_t(code);
}

float adpcmDecode(uint8_t code, AdpcmState& st) {
    const int step = kStep[st.index];
    int delta = step >> 3;
    if (code & 4) delta += step;
    if (code & 2) delta += step >> 1;
    if (code & 1) delta += step >> 2;
    st.predictor = std::clamp(st.predictor + ((code & 8) ? -delta : delta), -32768, 32767);
    st.index = std::clamp(st.index + kIndexAdj[code & 7], 0, 88);
    return float(st.predictor) / 32768.f;
}

std::vector<float> resample(const std::vector<float>& in, double ratio) {
    if (std::abs(ratio - 1) < 1e-9) return in;
    const size_t n = size_t(std::floor(double(in.size()) * ratio));
    std::vector<float> out(n);
    const double cut = std::min(1.0, ratio) * 0.94;           // of the old Nyquist
    const int half = int(std::ceil(24.0 / cut));
    const double pi = 3.14159265358979323846;
    for (size_t i = 0; i < n; ++i) {
        const double t = double(i) / ratio;
        const long c = long(std::floor(t));
        double acc = 0, wsum = 0;
        for (long k = c - half + 1; k <= c + half; ++k) {
            const double d = t - double(k);
            const double w = 0.42 + 0.5 * std::cos(pi * d / half) + 0.08 * std::cos(2 * pi * d / half);   // Blackman
            if (std::abs(d) >= half) continue;
            const double sinc = d == 0 ? 1.0 : std::sin(pi * cut * d) / (pi * cut * d);
            const double h = cut * sinc * w;
            wsum += h;
            if (k >= 0 && k < long(in.size())) acc += h * in[size_t(k)];
        }
        out[i] = float(wsum != 0 ? acc / wsum : acc);
    }
    return out;
}

std::vector<float> resamplePeriodic(const std::vector<float>& in, int n) {
    const size_t m = in.size();
    if (m == 0 || n <= 0) return {};
    if (size_t(n) == m) return in;
    std::vector<float> out(static_cast<size_t>(n), 0.f);
    const double ratio = double(n) / double(m), cut = std::min(1.0, ratio) * 0.94;
    const int half = int(std::ceil(24.0 / cut));
    const double pi = 3.14159265358979323846;
    for (int i = 0; i < n; ++i) {
        const double t = double(i) / ratio;
        const long c = long(std::floor(t));
        double acc = 0, wsum = 0;
        for (long k = c - half + 1; k <= c + half; ++k) {
            const double d = t - double(k);
            if (std::abs(d) >= half) continue;
            const double w = 0.42 + 0.5 * std::cos(pi * d / half) + 0.08 * std::cos(2 * pi * d / half);
            const double h = cut * (d == 0 ? 1.0 : std::sin(pi * cut * d) / (pi * cut * d)) * w;
            wsum += h;
            acc += h * in[size_t(((k % long(m)) + long(m)) % long(m))];
        }
        out[size_t(i)] = float(acc / wsum);
    }
    return out;
}

std::vector<uint8_t> build(const WaveBank& bank, const Settings& s, std::vector<WaveInfo>* info) {
    std::vector<Plan> plans;
    for (int w = 0; w < WaveBank::kPresets + WaveBank::kDrumsCardWaves; ++w) {
        const bool card = w >= WaveBank::kPresets;
        const WaveSet* set = card ? bank.card(w - WaveBank::kPresets) : bank.preset(w);
        if (!set || set->zones.empty()) continue;
        // the recording nearest the middle of the keyboard, and where allowed the ones nearest the top and bottom
        std::vector<const WaveZone*> keep;
        auto nearest = [&](double note) { const WaveZone* z = &set->zones.front(); for (auto& c : set->zones) if (std::abs(c.rootNote - note) < std::abs(z->rootNote - note)) z = &c; return z; };
        const WaveZone* mid = nearest(64);
        const bool more = s.zones > 1 && (s.zoneWaves.empty() || std::find(s.zoneWaves.begin(), s.zoneWaves.end(), w + 1) != s.zoneWaves.end());
        if (more && s.zones >= 3) { const WaveZone* lo = nearest(40); if (mid->rootNote - lo->rootNote >= 12) keep.push_back(lo); }
        keep.push_back(mid);
        if (more) { const WaveZone* hi = nearest(86); if (hi->rootNote - mid->rootNote >= 12) keep.push_back(hi); }
        for (const WaveZone* z : keep) {
        Plan p;
        p.number = w + 1;
        p.name = card ? WaveBank::cardName(w - WaveBank::kPresets) : WaveBank::presetName(w);
        p.root = z->rootNote;
        const bool looped = z->loopStart >= 0 && z->loopEnd > z->loopStart;
        p.rate = chooseRate(z->data, z->rate, looped ? s.maxLoopedRate : s.maxRate);   // only one-shots (drums) go higher
        const double ratio = double(p.rate) / z->rate;
        const bool oneCycle = looped && z->loopStart == 0 && z->loopEnd == int(z->data.size());
        if (oneCycle) {
            // a single cycle (or a few) looped whole: resampled round the loop, to a whole number of samples
            p.x = resamplePeriodic(z->data, std::max(8, int(std::lround(double(z->data.size()) * ratio))));
        } else
            p.x = resample(z->data, ratio);
        // a little headroom for the codec, and the silence at the end goes
        int end = int(p.x.size());
        while (end > 1 && std::abs(p.x[size_t(end - 1)]) < 0.001f) --end;
        p.looped = looped;
        if (p.looped) {
            p.loopStart = oneCycle ? 0 : std::clamp(int(z->loopStart * ratio), 0, int(p.x.size()) - 1);
            p.loopLen = oneCycle ? int(p.x.size()) : std::clamp(int((z->loopEnd - z->loopStart) * ratio), 1, int(p.x.size()) - p.loopStart);
            const double period = p.rate / (440.0 * std::pow(2.0, (p.root - 69.0) / 12.0));
            const int minLoop = std::max(s.minLoopSamples, int(std::ceil(s.minLoopCycles * period)));
            const int attack = std::min(p.loopStart, int(0.6 * p.rate));
            p.need = attack + std::min(p.loopLen, int(0.5 * p.rate));
            p.least = std::min(p.need, int(0.01 * p.rate) + minLoop);
        } else {
            p.x.resize(size_t(end));
            p.need = std::min(end, int(2.0 * p.rate));
            p.least = std::min(p.need, int(0.03 * p.rate));
        }
        plans.push_back(std::move(p));
        }
    }
    // share the samples out: everyone gets min(need, max(least, cap)), the cap as high as the budget allows
    const long avail = 2L * (long(s.budgetBytes) - kHeader - (kEntry + 1) * long(plans.size()));   // (+1: a wave's odd last nibble)
    auto used = [&](long cap) { long t = 0; for (auto& p : plans) t += std::min<long>(p.need, std::max<long>(p.least, cap)); return t; };
    long lo = 0, hi = 0;
    for (auto& p : plans) hi = std::max<long>(hi, p.need);
    while (lo < hi) { const long mid = (lo + hi + 1) / 2; if (used(mid) <= avail) lo = mid; else hi = mid - 1; }
    for (auto& p : plans) p.given = int(std::min<long>(p.need, std::max<long>(p.least, lo)));

    std::vector<uint8_t> rom(size_t(kHeader + kEntry * long(plans.size())), 0);
    std::memcpy(rom.data(), "EKPR", 4);
    put16(rom, 4, 1); put16(rom, 6, unsigned(plans.size()));
    if (info) info->clear();
    for (size_t k = 0; k < plans.size(); ++k) {
        auto& p = plans[k];
        std::vector<float> y;
        int loopStart = -1;
        if (p.looped) {
            // a short loop where the attack's share ends, crossfaded so its end runs into its start
            const double period = p.rate / (440.0 * std::pow(2.0, (p.root - 69.0) / 12.0));
            const int minLoop = std::max(s.minLoopSamples, int(std::ceil(s.minLoopCycles * period)));
            int L, S;
            if (p.loopStart + p.loopLen <= p.given) {
                // the original loop fits: keep it (a single cycle stays a single cycle)
                S = p.loopStart; L = p.loopLen;
            } else {
                L = std::max(minLoop, std::min(p.loopLen, std::max(minLoop, p.given / 2)));
                S = std::max(0, p.given - L);
                if (S + L > int(p.x.size())) S = std::max(0, int(p.x.size()) - L);
                if (p.loopStart > S) {
                    // the attack is longer than its share (a slow swell, a long breath): keep its start, then go
                    // straight on into the original loop, so the loop is the wave's sustained sound rather than a
                    // piece of the swell
                    // What the cut takes out is the attack's level contour: the swell from where the kept start
                    // ends to where the loop began. The ROM keeps it as a curve the engine applies as it plays: the
                    // level at the cut (against the loop's), and how fast it closes on the loop's level, as a swell
                    // does (quickly at first, then settling: a one-pole curve, fitted to the original).
                    auto rms = [&](int a, int n) { double e = 0; int c = 0; for (int i = std::max(0, a); i < std::min(a + n, int(p.x.size())); ++i, ++c) e += double(p.x[size_t(i)]) * p.x[size_t(i)]; return c ? std::sqrt(e / c) : 0.0; };
                    const int w = std::max(64, int(0.02 * p.rate));
                    const double atJoin = rms(S - w, 2 * w), atLoop = rms(p.loopStart, std::max(w, std::min(p.loopLen, int(0.2 * p.rate))));
                    if (atJoin > 1e-6 && atLoop > 1e-6) {
                        p.swellDb = float(std::clamp(20.0 * std::log10(atJoin / atLoop), -63.0, 63.0));
                        const double d0 = 1.0 - atJoin / atLoop;
                        // fit ln(d(t)/d0) = -t/tau, d(t) = 1 - level(t)/loop level, where d is still well clear of 0
                        double num = 0, den = 0;
                        for (int t = 0; S + t + w < p.loopStart; t += w / 2) {
                            const double r = (1.0 - rms(S + t - w / 2, w) / atLoop) / d0;
                            if (r > 0.05 && r < 1.0) { num += double(t) * double(t); den += -double(t) * std::log(r); }
                        }
                        const double tau = den > 0 ? num / den : (p.loopStart - S) / 3.0;
                        p.swellTau = int(std::clamp(tau, 64.0, 255.0 * 128.0));
                    }
                    // (the join: the attack's last samples fade into what leads up to the loop, brought down to the
                    // attack's level, since the engine plays the loop at that level at first: no step at the join)
                    const float atJoinGain = p.swellTau > 0 ? float(atJoin / atLoop) : 1.f;
                    std::vector<float> spliced(p.x.begin(), p.x.begin() + S);
                    const int take = std::min(L, int(p.x.size()) - p.loopStart);
                    spliced.insert(spliced.end(), p.x.begin() + p.loopStart, p.x.begin() + p.loopStart + take);
                    const int J = std::min({ S, take, std::max(16, int(0.01 * p.rate)) });
                    for (int i = 0; i < J; ++i) {
                        const float t = float(i + 1) / float(J + 1);
                        spliced[size_t(S - J + i)] = p.x[size_t(S - J + i)] * (1 - t) + p.x[size_t(p.loopStart - J + i)] * atJoinGain * t;
                    }
                    {   // what led up to the original loop, unscaled: the loop's end fades into this (it plays at the
                        // loop's level when it comes round), not into the attack's scaled join
                        const int B = std::min(p.loopStart, std::max(64, int(0.05 * p.rate)));
                        p.beforeLoop.assign(p.x.begin() + (p.loopStart - B), p.x.begin() + p.loopStart);
                    }
                    p.x = std::move(spliced);
                    L = std::min(L, take);
                }
                L = bestLoop(p.x, S, L, std::max(16, int(L * 0.85)), L);      // (never longer: the share is spent)
            }
            L = std::min(L, int(p.x.size()) - S);
            const int X = std::min(L / 3, std::max(16, int(0.02 * p.rate)));
            y.assign(p.x.begin(), p.x.begin() + S + L);
            const int E = S + L;
            // the loop's end fades into what comes just before its start (before the wave's start: the loop's own end)
            const std::vector<float> src(y);
            const int B = int(p.beforeLoop.size());
            for (int i = 0; i < X; ++i) {
                const float t = float(i + 1) / float(X + 1), g1 = std::sqrt(1 - t), g2 = std::sqrt(t);
                float lead;
                if (B >= X) lead = p.beforeLoop[size_t(B - X + i)];
                else { int j = S - X + i; if (j < 0) j += L; lead = src[size_t(j)]; }
                y[size_t(E - X + i)] = src[size_t(E - X + i)] * g1 + lead * g2;
            }
            loopStart = S;
        } else {
            y.assign(p.x.begin(), p.x.begin() + p.given);
            if (p.given < int(p.x.size())) {                        // cut short: fade the last 15%
                const int f = std::max(1, p.given * 15 / 100);
                for (int i = 0; i < f; ++i) y[size_t(p.given - f + i)] *= 0.5f * (1 + std::cos(3.14159265f * float(i + 1) / float(f)));
            }
        }
        // each wave packed at full scale, its level kept in half-dB steps (the bank's levels can run over 1)
        float peak = 1e-6f;
        for (float v : y) peak = std::max(peak, std::abs(v));
        const int gainHalfDb = std::clamp(int(std::ceil(40.0 * std::log10(double(peak) / 0.95))), -120, 120);
        const float toFull = float(std::pow(10.0, -gainHalfDb / 40.0));
        for (auto& v : y) v *= toFull;
        // pack. The decoder starts at predictor 0 with the step index that suits the wave's first samples (so a hard
        // attack isn't smeared while the codec catches up), and takes a stored state each time it reaches the loop's
        // start: the state the loop leaves it in, found by running round the loop once first, so going round again
        // is as clean as going through.
        auto encode = [&](size_t from, size_t to, AdpcmState& st, bool write) {
            for (size_t i = from; i < to; ++i) {
                const uint8_t c = adpcmEncode(std::clamp(y[i], -1.f, 1.f), st);
                if (write) rom[rom.size() - (y.size() + 1) / 2 + i / 2] |= (i & 1) ? uint8_t(c << 4) : c;
            }
        };
        const size_t at = rom.size();
        rom.resize(at + (y.size() + 1) / 2, 0);
        int startIndex = 0; double bestErr = 1e30;
        for (int idx = 0; idx <= 88; ++idx) {
            AdpcmState t; t.index = idx; double err = 0;
            for (size_t i = 0; i < std::min<size_t>(y.size(), 64); ++i) { adpcmEncode(y[i], t); err += std::pow(double(t.predictor) / 32768.0 - y[i], 2); }
            if (err < bestErr) { bestErr = err; startIndex = idx; }
        }
        AdpcmState st, atLoop;
        st.index = startIndex;
        const size_t S = loopStart >= 0 ? size_t(loopStart) : y.size();
        encode(0, S, st, true);
        if (loopStart >= 0) {
            atLoop = st;
            encode(S, y.size(), atLoop, false);            // once round, to learn the state the loop ends in
            AdpcmState round = atLoop;
            encode(S, y.size(), round, true);
        }
        const size_t e = size_t(kHeader + kEntry * long(k));
        rom[e] = uint8_t(p.number - 1); rom[e + 1] = loopStart >= 0 ? 1 : 0;
        put16(rom, e + 2, unsigned(p.rate)); rom[e + 4] = uint8_t(std::clamp(int(std::lround(p.root)), 0, 127)); rom[e + 5] = uint8_t(int8_t(gainHalfDb));
        put16(rom, e + 6, unsigned(uint16_t(int16_t(atLoop.predictor)))); rom[e + 8] = uint8_t(atLoop.index); rom[e + 9] = uint8_t(startIndex);
        put32(rom, e + 10, uint32_t(y.size())); put32(rom, e + 14, uint32_t(std::max(0, loopStart))); put32(rom, e + 18, uint32_t(at));
        if (loopStart >= 0 && p.swellTau > 0 && std::abs(p.swellDb) >= 0.5f) {
            // the swell: its time constant in 128-sample steps, its start level in half dB against the loop's
            rom[e + 22] = uint8_t(std::clamp((p.swellTau + 64) / 128, 1, 255));
            rom[e + 23] = uint8_t(int8_t(std::clamp(int(std::lround(p.swellDb * 2)), -127, 127)));
        }
        if (info) {
            WaveInfo wi; wi.number = p.number; wi.name = p.name; wi.rate = p.rate; wi.samples = int(y.size());
            wi.loopStart = loopStart; wi.bytes = int((y.size() + 1) / 2) + kEntry; wi.rootNote = p.root;
            info->push_back(wi);
        }
    }
    put32(rom, 8, uint32_t(rom.size()));
    return rom;
}

bool decode(const std::vector<uint8_t>& rom, std::vector<WaveZone>& zones, std::vector<int>& numbers, bool playSwell) {
    zones.clear(); numbers.clear();
    if (rom.size() < size_t(kHeader) || std::memcmp(rom.data(), "EKPR", 4) != 0) return false;
    const int n = int(get16(rom, 6));
    if (rom.size() < size_t(kHeader + kEntry * n)) return false;
    for (int k = 0; k < n; ++k) {
        const size_t e = size_t(kHeader + kEntry * k);
        const bool looped = rom[e + 1] & 1;
        WaveZone z;
        z.rate = get16(rom, e + 2);
        z.rootNote = rom[e + 4];
        const uint32_t samples = get32(rom, e + 10), loopStart = get32(rom, e + 14), off = get32(rom, e + 18);
        if (off + (samples + 1) / 2 > rom.size()) return false;
        AdpcmState st, atLoop;
        st.index = std::min<int>(rom[e + 9], 88);
        atLoop.predictor = int16_t(get16(rom, e + 6)); atLoop.index = std::min<int>(rom[e + 8], 88);
        const float gain = float(std::pow(10.0, int8_t(rom[e + 5]) / 40.0));
        z.data.resize(samples);
        for (uint32_t i = 0; i < samples; ++i) {
            if (looped && i == loopStart) st = atLoop;
            const uint8_t b = rom[off + i / 2];
            z.data[i] = gain * adpcmDecode((i & 1) ? uint8_t(b >> 4) : uint8_t(b & 15), st);
        }
        if (looped && playSwell && rom[e + 22]) {
            // a swell: play it out (the loop repeated under the ramp), then loop as before, so the zone sounds as
            // the engine plays it
            const double tau = rom[e + 22] * 128.0, d0 = 1.0 - std::pow(10.0, int8_t(rom[e + 23]) / 40.0);
            const int T = int(std::ceil(tau * std::log(std::max(1e-3, std::abs(d0)) / 1e-3))), L = int(samples - loopStart);
            const int rounds = (T + L - 1) / L;
            std::vector<float> out(z.data.begin(), z.data.begin() + loopStart);
            for (int r = 0, t = 0; r < rounds; ++r)
                for (int i = 0; i < L; ++i, ++t)
                    out.push_back(z.data[size_t(loopStart) + size_t(i)] * float(t < T ? 1.0 - d0 * std::exp(-double(t) / tau) : 1.0));
            const int newLoop = int(out.size());
            out.insert(out.end(), z.data.begin() + loopStart, z.data.end());
            z.data = std::move(out);
            z.loopStart = newLoop; z.loopEnd = int(z.data.size());
        } else if (looped) { z.loopStart = int(loopStart); z.loopEnd = int(samples); }
        numbers.push_back(rom[e] + 1);
        zones.push_back(std::move(z));
    }
    return true;
}

} // namespace evk::pocket
