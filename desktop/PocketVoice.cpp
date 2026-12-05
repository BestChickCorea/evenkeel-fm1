#include "PocketVoice.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace evk::pocket {

namespace {

int8_t s8(int v) { return int8_t(std::clamp(v, -128, 127)); }
uint8_t u8(int v) { return uint8_t(std::clamp(v, 0, 255)); }

evkp_op fromOperator(const Operator& o) {
    evkp_op p;
    std::memset(&p, 0, sizeof p);
    for (int i = 0; i < 4; ++i) { p.R[i] = s8(o.R[i]); p.L[i] = s8(o.L[i]); p.bp[i] = u8(o.bp[i]); p.egos[i] = s8(o.egos[i]); }
    for (int i = 0; i < 2; ++i) { p.RR[i] = s8(o.RR[i]); p.RL[i] = s8(o.RL[i]); }
    p.L0 = s8(o.L0); p.SLP = s8(o.SLP); p.HT = s8(o.HT); p.RS = s8(o.RS); p.FAMS = s8(o.FAMS); p.VSON = s8(o.VSON);
    p.src0 = s8(o.src0); p.src1 = s8(o.src1); p.dst = s8(o.dst); p.oac0 = s8(o.oac0); p.oac1 = s8(o.oac1);
    p.shift0 = s8(o.shift0); p.shift1 = s8(o.shift1); p.cor = s8(o.cor); p.pwave = s8(o.pwave); p.fmlpms = s8(o.fmlpms);
    p.pes = s8(o.pes); p.fpm = s8(o.fpm); p.koe = s8(o.koe); p.phase = s8(o.phase); p.fpd = s8(o.fpd); p.tl = s8(o.tl);
    p.rvsw = s8(o.rvsw); p.fpc = s8(o.fpc); p.fpf = s8(o.fpf); p.wmEg = o.wmEg ? 1 : 0;
    return p;
}

// a sample element's amplitude EG on operator slot 0, as FmEngine.cpp's ampEgOperator
Operator ampEgOperator(const WmElement& a) {
    Operator o;
    o.op = 6;
    const bool holdMode = a.egMode == 1;
    o.L0 = holdMode ? 63 : 0;
    o.HT = holdMode ? a.R[0] : 63;
    o.R[0] = holdMode ? 63 : a.R[0]; o.R[1] = a.R[1]; o.R[2] = a.R[2]; o.R[3] = a.R[3];
    o.L[0] = 63; o.L[1] = a.L2; o.L[2] = a.L3; o.L[3] = 0;
    o.RR[0] = o.RR[1] = a.RR; o.RL[0] = o.RL[1] = 0;
    o.SLP = 3;
    o.RS = a.rateScale; o.VSON = a.velSens; o.rvsw = a.rateVel;
    o.FAMS = a.ams > 0 ? a.ams : 0;
    o.fmlpms = a.pms; o.pes = 1;
    o.tl = 127;
    o.wmEg = true;
    for (int i = 0; i < 4; ++i) { o.bp[i] = a.bp[i]; o.egos[i] = a.os[i]; }
    return o;
}

evkp_filter fromFilter(const FilterParams& f) {
    evkp_filter p;
    std::memset(&p, 0, sizeof p);
    p.mode = s8(f.mode); p.cutoff = s8(f.cutoff); p.control = s8(f.control); p.rateScale = s8(f.rateScale);
    for (int i = 0; i < 4; ++i) { p.R[i] = s8(f.R[i]); p.bp[i] = u8(f.bp[i]); p.os[i] = s8(f.os[i]); }
    for (int i = 0; i < 2; ++i) { p.RR[i] = s8(f.RR[i]); p.RL[i] = s8(f.RL[i]); }
    for (int i = 0; i < 5; ++i) p.L[i] = s8(f.L[i]);
    return p;
}

// the modulation fields every element has in the same place (an WM element's own, as wmShadow in FmEngine.cpp)
template <class E> void modulation(evkp_element& p, const E& e, int pegRange) {
    for (int i = 0; i < 3; ++i) p.pegR[i] = s8(e.pegR[i]);
    p.pegRR = s8(e.pegRR);
    for (int i = 0; i < 4; ++i) p.pegL[i] = s8(e.pegL[i]);
    p.pegRL = s8(e.pegRL); p.pegRange = s8(pegRange); p.pegRateScale = s8(e.pegRateScale); p.pegVelSw = s8(e.pegVelSw);
    p.lfoSpeed = s8(e.lfoSpeed); p.lfoDelay = s8(e.lfoDelay); p.lfoPmd = s8(e.lfoPmd); p.lfoAmd = s8(e.lfoAmd);
    p.lfoFmd = s8(e.lfoFmd); p.lfoWave = s8(e.lfoWave); p.lfoPhase = s8(e.lfoPhase);
    p.filter[0] = fromFilter(e.filter[0]); p.filter[1] = fromFilter(e.filter[1]);
    p.resonance = s8(e.resonance); p.filterVelSens = s8(e.filterVelSens); p.filterLfoSens = s8(e.filterLfoSens);
}

// the 29 bytes back from Evenkeel's decoded effects (the same bytes evkp_vf copies)
void fromEffects(uint8_t* b, const EffectSettings& e) {
    b[0] = uint8_t(e.mode);
    for (int u = 0; u < 2; ++u) {
        uint8_t* m = b + 1 + 7 * u;
        m[0] = u8(e.mod[u].type); m[1] = u8(e.mod[u].balance); m[2] = u8(e.mod[u].level);
        for (int i = 0; i < 4; ++i) m[3 + i] = u8(e.mod[u].p[i]);
        uint8_t* r = b + 15 + 6 * u;
        r[0] = u8(e.rev[u].type); r[1] = u8(e.rev[u].balance); r[2] = u8(e.rev[u].level);
        for (int i = 0; i < 3; ++i) r[3 + i] = u8(e.rev[u].p[i]);
    }
    b[27] = e.mix1 ? 1 : 0; b[28] = e.mix2 ? 1 : 0;
}

} // namespace

evkp_voice toPocket(const Voice& v, std::string* notes) {
    evkp_voice p;
    std::memset(&p, 0, sizeof p);
    std::strncpy(p.name, v.name.c_str(), sizeof p.name - 1);
    p.isDrumSet = v.isDrumSet ? 1 : 0;
    p.mono = v.isMono() ? 1 : 0;
    p.volume = s8(v.volume);
    const VoiceControllers& c = v.controllers;
    p.bendRange = s8(c.bendRange); p.aftertouchBend = s8(c.aftertouchBend); p.randomPitch = s8(c.randomPitch);
    p.volumeLowLimit = s8(c.volumeLowLimit);
    p.pitchModAssign = u8(c.pitchModAssign); p.pitchModDepth = u8(c.pitchModDepth);
    p.ampModAssign = u8(c.ampModAssign); p.ampModDepth = u8(c.ampModDepth);
    p.filterModAssign = u8(c.filterModAssign); p.filterModDepth = u8(c.filterModDepth);
    p.cutoffAssign = u8(c.cutoffAssign); p.cutoffDepth = u8(c.cutoffDepth);
    p.egBiasAssign = u8(c.egBiasAssign); p.egBiasDepth = u8(c.egBiasDepth);
    p.panLfoAssign = u8(c.panLfoAssign); p.panLfoDepth = u8(c.panLfoDepth);
    p.panBiasAssign = u8(c.panBiasAssign); p.panBiasDepth = u8(c.panBiasDepth);
    p.volumeAssign = u8(c.volumeAssign);
    p.portamentoTime = s8(c.portamentoTime); p.portamentoMode = s8(c.portamentoMode);
    for (int n = 0; n < 128; ++n) {
        const long d = std::lround((double(v.micro[n]) - n) * 1000.0);   /* thousandths of a semitone (tenths of a cent) */
        p.micro[n] = int16_t(std::clamp(d, -32000L, 32000L));
        if (p.micro[n]) p.hasMicro = 1;
    }
    std::string left;
    if (v.isDrumSet) {
        for (size_t k = 0; k < v.drumKeys.size() && k < size_t(EVKP_DRUMKEYS); ++k) {
            const DrumKey& d = v.drumKeys[k];
            evkp_drumkey& q = p.keys[k];
            q.source = s8(d.source); q.wave = u8(d.wave); q.level = s8(d.level); q.fine = s8(d.fine);
            q.noteShift = s8(d.noteShift); q.pan = s8(d.pan);
            q.flags = uint8_t((d.out1 ? 1 : 0) | (d.out2 ? 2 : 0) | (d.alternate ? 4 : 0));
        }
    } else {
        p.numElements = s8(int(std::min<size_t>(v.elements.size(), EVKP_MAX_ELEMENTS)));
        for (int i = 0; i < p.numElements; ++i) {
            const Element& e = v.elements[size_t(i)];
            evkp_element& q = p.elements[i];
            q.type = e.type == Element::Type::WM ? EVKP_WM : EVKP_FM;
            q.level = s8(e.sw.level); q.detune = s8(e.sw.detune); q.noteShift = s8(e.sw.noteShift);
            q.noteLo = u8(e.sw.noteLo); q.noteHi = u8(e.sw.noteHi); q.velLo = u8(e.sw.velLo); q.velHi = u8(e.sw.velHi);
            q.out = s8((e.sw.out1 ? 1 : 0) | (e.sw.out2 ? 2 : 0));
            q.microTuning = e.sw.microTuning ? 1 : 0;
            q.panSource = s8(e.pan.source); q.panDepth = s8(e.pan.depth); q.panHold = s8(e.pan.hold); q.panLoop = s8(e.pan.loop);
            for (int k = 0; k < 4; ++k) q.panR[k] = s8(e.pan.R[k]);
            for (int k = 0; k < 2; ++k) { q.panRR[k] = s8(e.pan.RR[k]); q.panRL[k] = s8(e.pan.RL[k]); }
            for (int k = 0; k < 5; ++k) q.panL[k] = s8(e.pan.L[k]);
            if (q.type == EVKP_FM) {
                const FmElement& a = e.fm;
                q.algNum = s8(a.algNum);
                modulation(q, a, a.pegRange);
                q.subWave = s8(a.subWave); q.subSpeed = s8(a.subSpeed); q.subMode = s8(a.subMode); q.subTime = s8(a.subTime);
                q.subPmd = s8(a.subPmd);
                for (int k = 0; k < 6; ++k) q.ops[k] = fromOperator(a.ops[k]);
            } else {
                const WmElement& a = e.wm;
                modulation(q, a, std::max(a.pegRange, 1));
                q.wmSource = s8(a.source); q.wmWave = u8(a.wave); q.wmFixedPitch = s8(a.fixedPitch);
                q.wmFixedNote = s8(a.fixedNote); q.wmFine = s8(a.fine); q.wmAms = s8(a.ams);
                q.ops[0] = fromOperator(ampEgOperator(a));
                for (int k = 1; k < 6; ++k) { Operator z; z.op = 6 - k; z.tl = 0; q.ops[k] = fromOperator(z); }
            }
        }
        if (v.elements.size() > size_t(EVKP_MAX_ELEMENTS)) left += "elements past the fourth; ";
    }
    fromEffects(p.fx, v.effects);
    if (notes) *notes = left;
    return p;
}

evkp_multi toPocketMulti(const Multi& m, const std::vector<int>& bankIndex, std::string* notes) {
    evkp_multi out;
    std::memset(&out, 0, sizeof out);
    std::string name = m.name;
    std::memcpy(out.name, name.c_str(), std::min<size_t>(name.size(), sizeof out.name));
    static const char* where[] = { "internal", "card", "preset 1", "preset 2" };
    for (int c = 0; c < 16; ++c) {
        const MultiPart& mp = m.parts[c];
        evkp_multipart& p = out.parts[c];
        p.voice = 0xFFFF;
        if (mp.memory == MultiPart::Internal && mp.voiceNumber >= 1 && mp.voiceNumber <= int(bankIndex.size()) && bankIndex[size_t(mp.voiceNumber - 1)] >= 0)
            p.voice = uint16_t(bankIndex[size_t(mp.voiceNumber - 1)]);
        else if (notes && mp.memory != MultiPart::Internal)
            *notes += "part " + std::to_string(c + 1) + ": " + where[std::clamp(mp.memory, 0, 3)] + " voice " + std::to_string(mp.voiceNumber) + "; ";
        p.volume = uint8_t(std::clamp(mp.volume, 0, 127));
        p.pan = uint8_t(std::clamp(mp.panRaw, 0, 63));
        p.tune = int8_t(std::clamp(mp.tune, -128, 127));
        p.noteShift = int8_t(std::clamp(mp.noteShift, -64, 63));
        p.outputs = uint8_t((mp.out1 ? 1 : 0) | (mp.out2 ? 2 : 0));
    }
    fromEffects(out.fx, m.effects);
    return out;
}

std::vector<uint8_t> makeBank(const std::vector<evkp_voice>& voices, const std::vector<evkp_multi>& multis) {
    std::vector<uint8_t> b(12, 0);
    std::memcpy(b.data(), "EKPB", 4);
    b[4] = 3; b[6] = uint8_t(voices.size()); b[7] = uint8_t(voices.size() >> 8);
    b[8] = uint8_t(sizeof(evkp_voice)); b[9] = uint8_t(sizeof(evkp_voice) >> 8);
    b[10] = uint8_t(multis.size()); b[11] = uint8_t(multis.size() >> 8);
    for (auto& v : voices) { const auto* p = reinterpret_cast<const uint8_t*>(&v); b.insert(b.end(), p, p + sizeof v); }
    for (auto& m : multis) {          // (written field by field: the same bytes whatever the compiler's padding)
        b.insert(b.end(), m.name, m.name + 12);
        for (auto& p : m.parts) {
            const uint8_t r[8] = { uint8_t(p.voice), uint8_t(p.voice >> 8), p.volume, p.pan, uint8_t(p.tune), uint8_t(p.noteShift), p.outputs, 0 };
            b.insert(b.end(), r, r + 8);
        }
        b.insert(b.end(), m.fx, m.fx + EVKP_FX_BYTES);
        b.insert(b.end(), 3, uint8_t(0));
    }
    return b;
}

bool readBank(const std::vector<uint8_t>& b, std::vector<evkp_voice>& voices, std::vector<evkp_multi>* multis) {
    voices.clear();
    if (multis) multis->clear();
    if (b.size() < 12 || std::memcmp(b.data(), "EKPB", 4) != 0) return false;
    const size_t n = size_t(b[6] | b[7] << 8), size = size_t(b[8] | b[9] << 8), nm = b[4] >= 2 ? size_t(b[10] | b[11] << 8) : 0;
    // version 3: a multi is 172 bytes (its effects added); 2: 140
    const size_t msz = b[4] >= 3 ? 172 : 140;
    if (size != sizeof(evkp_voice) || b.size() < 12 + n * size + nm * msz) return false;
    voices.resize(n);
    for (size_t i = 0; i < n; ++i) std::memcpy(&voices[i], b.data() + 12 + i * size, size);
    if (multis) {
        const uint8_t* q = b.data() + 12 + n * size;
        for (size_t k = 0; k < nm; ++k, q += msz) {
            evkp_multi m; std::memset(&m, 0, sizeof m);
            std::memcpy(m.name, q, 12);
            for (int c = 0; c < 16; ++c) {
                const uint8_t* r = q + 12 + 8 * c;
                m.parts[c] = { uint16_t(r[0] | r[1] << 8), r[2], r[3], int8_t(r[4]), int8_t(r[5]), r[6], 0 };
            }
            if (msz == 172) std::memcpy(m.fx, q + 140, EVKP_FX_BYTES);
            multis->push_back(m);
        }
    }
    return true;
}

} // namespace evk::pocket
