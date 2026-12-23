/* Evenkeel FM1 - the SY77's own memory, read as the synth stores it (see evkp_vf.h).
 * The record layouts are Evenkeel's (core/VoiceFileDisk.cpp, checked against the disks); what this makes of them is byte
 * for byte what the desktop converter makes (desktop/PocketVoice.cpp), which tools/pocket_vf_test checks. */
#include "evkp_vf.h"

#include "evkp_vf_presets.inc"

enum { VOICE_A = 0x2000, SIZE_A = 720, VOICE_B = 0xA800, SIZE_B = 1376, FM_SZ = 313, WM_SZ = 99,
       PANS = 0x800, PAN_SZ = 27, MULTIS = 0x1000, MULTI_SZ = 170 };

static int sm(int v, int bits) { const int mag = v & ((1 << bits) - 1); return ((v >> bits) & 1) ? -mag : mag; }
static int8_t s8(int v) { return (int8_t)(v < -128 ? -128 : v > 127 ? 127 : v); }
static uint8_t u8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
static int mini(int a, int b) { return a < b ? a : b; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void zero(void* p, unsigned n) { uint8_t* b = (uint8_t*)p; while (n--) *b++ = 0; }
/* the 29 effect bytes, as Evenkeel's decodeEffects reads them (mode at most 3, the stereo mixes a bit each) */
static void effects(uint8_t* out, const uint8_t* b)
{
    for (int i = 0; i < EVKP_FX_BYTES; ++i) out[i] = b[i];
    out[0] = (uint8_t)mini(b[0], 3); out[27] &= 1; out[28] &= 1;
}

/* where voice k's record is: the SY77's layout (1-48 in 720 bytes, 49-64 in 1376), or the FM1's wide one (every voice
   1376 bytes, so any voice mode fits any slot) */
static uint32_t recordOffsetIn(int k, uint32_t size) { return size >= EVKP_VF_WIDE ? VOICE_A + SIZE_B * (uint32_t)k : k < 48 ? VOICE_A + SIZE_A * (uint32_t)k : VOICE_B + SIZE_B * (uint32_t)(k - 48); }
static uint32_t recordSizeIn(int k, uint32_t size) { return size >= EVKP_VF_WIDE || k >= 48 ? SIZE_B : SIZE_A; }
static uint32_t recordOffset(int k) { return recordOffsetIn(k, EVKP_VF_IMAGE); }
uint32_t evkp_vf_record_offset(uint32_t imageSize, int k) { return recordOffsetIn(k, imageSize); }
uint32_t evkp_vf_record_size(uint32_t imageSize, int k) { return recordSizeIn(k, imageSize); }

/* element layout per voice mode: F = FM, W = WM */
static const char* layout(int m)
{
    switch (m) {
        case 0: case 3: return "F";
        case 1: case 4: return "FF";
        case 2: return "FFFF";
        case 5: return "W";
        case 6: return "WW";
        case 7: return "WWWW";
        case 8: return "FW";
        case 9: return "FFWW";
        default: return 0;
    }
}

/* an operator, as Evenkeel's (all its fields, its defaults where a sample element's slots have none) */
typedef struct {
    int R[4], RR[2], L[4], RL[2], L0, SLP, HT, RS, FAMS, VSON, src0, src1, dst, oac0, oac1, shift0, shift1;
    int cor, pwave, fmlpms, pes, fpm, koe, phase, fpd, tl, bp[4], egos[4], rvsw, fpc, fpf, wmEg;
} op_t;
static void opDefault(op_t* o) { zero(o, sizeof *o); o->SLP = 3; o->HT = 63; o->fpc = 1; }
static void opDecode(op_t* o, const uint8_t* b)
{
    opDefault(o);
    for (int i = 0; i < 4; ++i) { o->R[i] = b[i]; o->L[i] = b[6 + i]; }
    for (int i = 0; i < 2; ++i) { o->RR[i] = b[4 + i]; o->RL[i] = b[10 + i]; }
    o->SLP = b[12]; o->HT = b[13]; o->L0 = b[14]; o->RS = sm(b[15], 3); o->FAMS = b[16]; o->VSON = sm(b[17], 3);
    o->src0 = b[19] & 15; o->src1 = b[19] >> 4;
    o->dst = b[20] & 3; o->oac0 = (b[20] >> 2) & 3; o->oac1 = (b[20] >> 4) & 1;
    o->shift0 = b[21] & 7; o->shift1 = (b[21] >> 3) & 7;
    o->cor = b[22]; o->pwave = b[23];
    o->fmlpms = (b[24] >> 2) & 7; o->pes = (b[24] >> 1) & 1; o->fpm = b[24] & 1;
    o->koe = b[25] >> 7; o->phase = b[25] & 127; o->fpd = sm(b[26], 4);
    o->tl = b[27];
    for (int i = 0; i < 4; ++i) { o->bp[i] = b[28 + i]; o->egos[i] = (int)b[32 + i] - 128; }
    o->rvsw = b[36]; o->fpc = b[37]; o->fpf = b[38];
}
static void opOut(evkp_op* p, const op_t* o)
{
    zero(p, sizeof *p);
    for (int i = 0; i < 4; ++i) { p->R[i] = s8(o->R[i]); p->L[i] = s8(o->L[i]); p->bp[i] = u8(o->bp[i]); p->egos[i] = s8(o->egos[i]); }
    for (int i = 0; i < 2; ++i) { p->RR[i] = s8(o->RR[i]); p->RL[i] = s8(o->RL[i]); }
    p->L0 = s8(o->L0); p->SLP = s8(o->SLP); p->HT = s8(o->HT); p->RS = s8(o->RS); p->FAMS = s8(o->FAMS); p->VSON = s8(o->VSON);
    p->src0 = s8(o->src0); p->src1 = s8(o->src1); p->dst = s8(o->dst); p->oac0 = s8(o->oac0); p->oac1 = s8(o->oac1);
    p->shift0 = s8(o->shift0); p->shift1 = s8(o->shift1); p->cor = s8(o->cor); p->pwave = s8(o->pwave); p->fmlpms = s8(o->fmlpms);
    p->pes = s8(o->pes); p->fpm = s8(o->fpm); p->koe = s8(o->koe); p->phase = s8(o->phase); p->fpd = s8(o->fpd); p->tl = s8(o->tl);
    p->rvsw = s8(o->rvsw); p->fpc = s8(o->fpc); p->fpf = s8(o->fpf); p->wmEg = o->wmEg ? 1 : 0;
}

static void filterOut(evkp_filter* p, const uint8_t* b)
{
    zero(p, sizeof *p);
    p->mode = s8(mini(b[0], 2)); p->cutoff = s8(b[1]); p->control = s8(mini(b[2], 2)); p->rateScale = s8(sm(b[16], 3));
    for (int i = 0; i < 4; ++i) { p->R[i] = s8(b[3 + i]); p->bp[i] = u8(b[17 + i]); p->os[i] = s8((int)b[21 + i] - 128); }
    for (int i = 0; i < 2; ++i) { p->RR[i] = s8(b[7 + i]); p->RL[i] = s8((int)b[14 + i] - 64); }
    for (int i = 0; i < 5; ++i) p->L[i] = s8((int)b[9 + i] - 64);
}

/* the pitch EG, LFOs and filters: an FM element's common block (c = s + 234, filters at s + 260) or a sample
   element's own (at s + 6, s + 18, s + 26) */
static void modulation(evkp_element* q, const uint8_t* peg, const uint8_t* lfo, const uint8_t* flt, const uint8_t* res, int pegRange)
{
    for (int i = 0; i < 3; ++i) q->pegR[i] = s8(peg[i]);
    q->pegRR = s8(peg[3]);
    for (int i = 0; i < 4; ++i) q->pegL[i] = s8((int)peg[4 + i] - 64);
    q->pegRL = s8((int)peg[8] - 64);
    q->pegRange = s8(pegRange); q->pegRateScale = s8(sm(peg[10], 3)); q->pegVelSw = s8(peg[11] & 1);
    q->lfoSpeed = s8(lfo[0]); q->lfoDelay = s8(lfo[1]); q->lfoPmd = s8(lfo[2]); q->lfoAmd = s8(lfo[3]);
    q->lfoFmd = s8(lfo[4]); q->lfoWave = s8(lfo[5]); q->lfoPhase = s8(lfo[6]);
    filterOut(&q->filter[0], flt); filterOut(&q->filter[1], flt + 25);
    q->resonance = s8(res[0]); q->filterVelSens = s8(sm(res[1], 3)); q->filterLfoSens = s8(sm(res[2], 3));
}

/* pan memory b: 0-31 the image's own, 32-95 the presets */
static void pan(evkp_element* q, const uint8_t* image, uint32_t size, int b)
{
    int v[17];
    if (b >= 0 && b < 32 && PANS + PAN_SZ * (uint32_t)(b + 1) <= size) {
        const uint8_t* x = image + PANS + PAN_SZ * b;
        v[0] = mini(x[0], 2); v[1] = x[1]; v[2] = x[2];
        for (int i = 0; i < 4; ++i) v[3 + i] = x[3 + i];
        for (int i = 0; i < 2; ++i) v[7 + i] = x[7 + i];
        for (int i = 0; i < 5; ++i) v[9 + i] = (int)x[9 + i] - 32;
        for (int i = 0; i < 2; ++i) v[14 + i] = (int)x[14 + i] - 32;
        v[16] = mini(x[16], 3);
    } else {
        const int8_t* x = presetPans[clampi(b - 32, 0, 63)];
        for (int i = 0; i < 17; ++i) v[i] = x[i];
    }
    q->panSource = s8(v[0]); q->panDepth = s8(v[1]); q->panHold = s8(v[2]); q->panLoop = s8(v[16]);
    for (int i = 0; i < 4; ++i) q->panR[i] = s8(v[3 + i]);
    for (int i = 0; i < 2; ++i) { q->panRR[i] = s8(v[7 + i]); q->panRL[i] = s8(v[14 + i]); }
    for (int i = 0; i < 5; ++i) q->panL[i] = s8(v[9 + i]);
}

/* the voice's micro tuning: the image's two tables (sel 0, 1), the presets (2-65), else equal */
static void micro(evkp_voice* p, const uint8_t* image, uint32_t size, int sel)
{
    for (int n = 0; n < 128; ++n) p->micro[n] = 0;
    if ((sel == 0 || sel == 1) && (uint32_t)(sel ? 0x310 : 0x200) + 256 <= size) {
        const uint8_t* m = image + (sel ? 0x310 : 0x200);
        int blank = 1;
        for (int n = 0; n < 256; ++n) blank &= m[n] == 0;
        if (!blank) {
            /* 1/1024 octave above C#-2 per note; below that, only the place in the octave is kept */
            int v[128];
            for (int n = 0; n < 128; ++n) v[n] = m[2 * n] * 256 + m[2 * n + 1];
            #define FIX(n, nb) do { const int a1 = v[n] - 1024 - v[nb], a2 = v[n] - v[nb]; \
                if (v[n] < 1024 && (a1 < 0 ? -a1 : a1) < (a2 < 0 ? -a2 : a2)) v[n] -= 1024; } while (0)
            for (int n = 63; n >= 0; --n) FIX(n, n + 1);
            for (int n = 65; n < 128; ++n) FIX(n, n - 1);
            #undef FIX
            for (int n = 0; n < 128; ++n) {
                /* ((1 + v * 12 / 1024) - n) * 1000, rounded half away from zero: exact in whole numbers (0.9.28: no doubles) */
                const long q = ((long)1024 + 12L * v[n] - 1024L * n) * 1000L;
                const long d = q >= 0 ? (q + 512) / 1024 : -((-q + 512) / 1024);
                p->micro[n] = (int16_t)(d < -32000 ? -32000 : d > 32000 ? 32000 : d);
            }
        }
    } else if (sel >= 2 && sel <= 65) {
        const int k = sel - 2;
        for (int n = 0; n < 128; ++n) p->micro[n] = presetTuneAt[k] < 0 ? presetTune12[k][n % 12] : presetTuneFull[presetTuneAt[k] + n];
    }
    p->hasMicro = 0;
    for (int n = 0; n < 128; ++n) if (p->micro[n]) p->hasMicro = 1;
}

const uint8_t* evkp_vf_voice_name(const uint8_t* image, int k) { return image + recordOffset(k) + 1; }
int evkp_vf_voice_mode(const uint8_t* image, int k) { return image[recordOffset(k)]; }

int evkp_vf_voice(const uint8_t* image, uint32_t imageSize, int k, evkp_voice* p)
{
    zero(p, sizeof *p);
    if (k < 0 || k > 63 || recordOffsetIn(k, imageSize) + recordSizeIn(k, imageSize) > imageSize) return 0;
    return evkp_vf_voice_record(image, imageSize, image + recordOffsetIn(k, imageSize), recordSizeIn(k, imageSize), p);
}
int evkp_vf_voice_record(const uint8_t* image, uint32_t imageSize, const uint8_t* r, uint32_t size, evkp_voice* p)
{
    zero(p, sizeof *p);
    const int mode = r[0];
    const char* lay = layout(mode);
    if (!lay && mode != 10) return 0;
    /* the name: trailing spaces and nulls dropped, anything unprintable a "?" */
    int len = 10;
    while (len > 0 && (r[len] == ' ' || r[len] == 0)) --len;
    for (int i = 0; i < len; ++i) { const uint8_t c = r[1 + i]; p->name[i] = (char)(c < 32 || c > 126 ? '?' : c); }
    p->isDrumSet = mode == 10;
    p->mono = mode >= 0 && mode <= 2;
    effects(p->fx, r + 11);
    p->volume = s8(r[63]);
    p->bendRange = s8(r[40]); p->aftertouchBend = s8(sm(r[41], 4)); p->randomPitch = s8(r[59]);
    p->volumeLowLimit = s8(r[57]);
    p->pitchModAssign = u8(r[42]); p->pitchModDepth = u8(r[43]);
    p->ampModAssign = u8(r[44]); p->ampModDepth = u8(r[45]);
    p->filterModAssign = u8(r[46]); p->filterModDepth = u8(r[47]);
    p->panLfoAssign = u8(r[48]); p->panLfoDepth = u8(r[49]);
    p->cutoffAssign = u8(r[50]); p->cutoffDepth = u8(r[51]);
    p->panBiasAssign = u8(r[52]); p->panBiasDepth = u8(r[53]);
    p->egBiasAssign = u8(r[54]); p->egBiasDepth = u8(r[55]);
    p->volumeAssign = u8(r[56]);
    p->portamentoMode = s8(r[60]); p->portamentoTime = s8(r[61]);
    micro(p, image, imageSize, r[58]);
    if (mode == 10) {
        /* drum set: 61 keys x 7 bytes from byte 66: [alternate/outputs][source][wave][level][fine][shift][pan] */
        for (int i = 0; i < EVKP_DRUMKEYS && (uint32_t)(66 + 7 * i + 7) <= size; ++i) {
            const uint8_t* x = r + 66 + 7 * i;
            evkp_drumkey* q = &p->keys[i];
            q->source = s8(x[1]); q->wave = u8(x[2]); q->level = s8(x[3]); q->fine = s8((int)x[4] - 64);
            q->noteShift = s8((int)x[5] - 64); q->pan = s8((int)x[6] - 31);
            q->flags = (uint8_t)((x[0] & 1) | (((x[0] >> 1) & 1) << 1) | ((x[0] & 0x40) ? 4 : 0));
        }
        return 1;
    }
    uint32_t at = size > SIZE_A ? 102 : 84;       /* bank D: four switch blocks before the elements */
    int n = 0;
    for (int i = 0; lay[i] && n < EVKP_MAX_ELEMENTS; ++i) {
        const int fm = lay[i] == 'F';
        if (at + (fm ? FM_SZ : WM_SZ) > size) break;
        const uint8_t* w = r + 66 + 9 * i;          /* the element's switches */
        const uint8_t* s = r + at;
        evkp_element* q = &p->elements[n++];
        q->type = fm ? EVKP_FM : EVKP_WM;
        q->level = s8(w[0]); q->detune = s8(sm(w[1], 3)); q->noteShift = s8((int)w[2] - 64);
        q->noteLo = u8(w[3]); q->noteHi = u8(w[4]); q->velLo = u8(w[5]); q->velHi = u8(w[6]);
        q->out = s8(((w[8] >> 1) & 1) | (((w[8] >> 2) & 1) << 1));
        q->microTuning = (int8_t)(w[8] & 1);
        pan(q, image, imageSize, w[7]);
        if (fm) {
            const uint8_t* c = s + 234;
            q->algNum = s8(c[0] + 1);
            /* common block: 1-3 PEG rates, 4 RR, 5-8 levels, 9 RL, 10 range, 11 rate scaling, 12 velocity switch,
               13-19 LFO; the sub LFO at 21-25 */
            uint8_t peg[12];
            for (int j = 0; j < 12; ++j) peg[j] = c[1 + j];
            modulation(q, peg, c + 13, s + 260, s + 310, c[10] & 3);
            q->subWave = s8(c[21]); q->subSpeed = s8(c[22]); q->subMode = s8(c[23] & 1); q->subTime = s8(c[24]); q->subPmd = s8(c[25]);
            for (int j = 0; j < 6; ++j) { op_t o; opDecode(&o, s + 39 * j); opOut(&q->ops[j], &o); }
            at += FM_SZ;
        } else {
            /* 0 source, 1 wave, 2 fixed, 3 fixed note, 4 fine, 5 PMS, 6-17 pitch EG, 18-24 LFO, 26-75 filters,
               76-78 filter common, 79 EG mode, 80-83 R1-R4, 84 RR, 85-86 L2-L3, 87 rate scaling, 88-95 scaling,
               96 velocity, 97 rate velocity, 98 AMS */
            const int pegRange = s[15] & 3;
            modulation(q, s + 6, s + 18, s + 26, s + 76, pegRange > 1 ? pegRange : 1);
            q->wmSource = s8(mini(s[0], 4)); q->wmWave = u8(s[1]); q->wmFixedPitch = s8(s[2] & 1);
            q->wmFixedNote = s8(s[3]); q->wmFine = s8((int)s[4] - 64);
            const int ams = sm(s[98], 3);
            q->wmAms = s8(ams);
            /* the amplitude EG, on operator slot 0 (as Evenkeel's ampEgOperator) */
            op_t o; opDefault(&o);
            const int hold = (s[79] & 1) == 1;
            o.L0 = hold ? 63 : 0;
            o.HT = hold ? s[80] : 63;
            o.R[0] = hold ? 63 : s[80]; o.R[1] = s[81]; o.R[2] = s[82]; o.R[3] = s[83];
            o.L[0] = 63; o.L[1] = s[85]; o.L[2] = s[86]; o.L[3] = 0;
            o.RR[0] = o.RR[1] = s[84]; o.RL[0] = o.RL[1] = 0;
            o.SLP = 3;
            o.RS = sm(s[87], 3); o.VSON = sm(s[96], 3); o.rvsw = s[97] & 1;
            o.FAMS = ams > 0 ? ams : 0;
            o.fmlpms = s[5] & 7; o.pes = 1;
            o.tl = 127;
            o.wmEg = 1;
            for (int j = 0; j < 4; ++j) { o.bp[j] = s[88 + j]; o.egos[j] = (int)s[92 + j] - 128; }
            opOut(&q->ops[0], &o);
            for (int j = 1; j < 6; ++j) { op_t z; opDefault(&z); opOut(&q->ops[j], &z); }
            at += WM_SZ;
        }
    }
    p->numElements = (int8_t)n;
    /* the FM1's own, in a wide record's tail (16 bytes an element from 1312): byte 0 bit 0 the element's own model
       settings, bits 2-3 which FM element(s) it feeds; 1 the model type; 2-13 its settings; 14 drive; 15 bits 0-2
       crush, 4-5 what the FM element hears */
    if (size >= SIZE_B)
        for (int e = 0; e < n; ++e) {
            const uint8_t* t = r + EVKP_MODEL_AT + 16 * e;
            evkp_element* q = &p->elements[e];
            if (q->type != EVKP_WM) continue;
            q->modelOwn = (uint8_t)(t[0] & 1); q->modelType = t[1];
            for (int j = 0; j < 12; ++j) q->modelSet[j] = t[2 + j];
            q->drive = (uint8_t)(t[14] & 127); q->crush = (uint8_t)(t[15] & 7); q->tap = (uint8_t)((t[15] >> 4) & 3);
        }
    evkp_mx_read(r, size, &p->mx);              /* (0.9.27) the mod matrix */
    return 1;
}

/* ------------------------------------------------------------------ (0.9.27) the mod matrix in a voice's record */
/* an empty block: nothing routed, the tempo LFOs a quarter note (sine), the lanes 16 steps of a sixteenth, all 0 */
const uint8_t evkp_mx_empty[EVKP_MX_LONG] = {'M', 0x31, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 5,
    15, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 15, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
int evkp_mx_at(const uint8_t* rec, uint32_t size)
{
    if (!rec || size < SIZE_B || rec[0] > 9) return -1;          /* (a wide record; not a drum set or an empty slot) */
    return rec[0] == 2 ? EVKP_MX_AT4FM : EVKP_MX_AT;
}
int evkp_mx_len(const uint8_t* rec, uint32_t size) { const int at = evkp_mx_at(rec, size); return at < 0 ? 0 : at == EVKP_MX_AT4FM ? EVKP_MX_SHORT : EVKP_MX_LONG; }
static uint8_t mxSum(const uint8_t* b, int n) { unsigned t = 0x5A; for (int i = 0; i < n; ++i) t += b[i]; return (uint8_t)t; }
int evkp_mx_valid(const uint8_t* rec, uint32_t size)
{
    const int at = evkp_mx_at(rec, size), n = evkp_mx_len(rec, size);
    if (at < 0) return 0;
    const uint8_t* b = rec + at;
    return b[0] == 'M' && b[1] == 0x31 && b[n - 1] == mxSum(b, n - 1);
}
void evkp_mx_seal(uint8_t* rec, uint32_t size)
{
    const int at = evkp_mx_at(rec, size), n = evkp_mx_len(rec, size);
    if (at < 0) return;
    rec[at] = 'M'; rec[at + 1] = 0x31;
    rec[at + n - 1] = mxSum(rec + at, n - 1);
}
void evkp_mx_init(uint8_t* rec, uint32_t size)
{
    const int at = evkp_mx_at(rec, size), n = evkp_mx_len(rec, size);
    if (at < 0) return;
    for (int i = 0; i < n - 1; ++i) rec[at + i] = evkp_mx_empty[i];
    evkp_mx_seal(rec, size);
}
void evkp_mx_carry(const uint8_t* old, uint8_t* rec)
{
    if (!evkp_mx_valid(old, SIZE_B) || evkp_mx_at(rec, SIZE_B) < 0) return;
    const uint8_t* a = old + evkp_mx_at(old, SIZE_B);
    uint8_t* b = rec + evkp_mx_at(rec, SIZE_B);
    evkp_mx_init(rec, SIZE_B);
    for (int i = 2; i < 20; ++i) b[i] = a[i];
    if (evkp_mx_len(old, SIZE_B) == EVKP_MX_LONG && evkp_mx_len(rec, SIZE_B) == EVKP_MX_LONG) for (int i = 20; i < 56; ++i) b[i] = a[i];
    evkp_mx_seal(rec, SIZE_B);
}
int evkp_mx_read(const uint8_t* rec, uint32_t size, evkp_matrix* m)
{
    zero(m, sizeof *m);
    for (int k = 0; k < 2; ++k) { m->lfo[k].div = 5; m->lane[k].len = 16; m->lane[k].div = 11; }
    if (!evkp_mx_valid(rec, size)) return 0;
    const uint8_t* b = rec + evkp_mx_at(rec, size);
    int any = 0;
    for (int k = 0; k < EVKP_MX_ROUTES; ++k) {
        const uint8_t* x = b + 2 + 4 * k;
        evkp_mxroute* r = &m->r[k];
        r->src = (uint8_t)(x[0] & 31); r->curve = (uint8_t)((x[0] >> 5) & 7); r->dest = (uint8_t)(x[1] & 15); r->smooth = (uint8_t)(x[1] >> 4);
        r->amount = (int8_t)x[2]; r->el = (uint8_t)(x[3] & 7); r->op = (uint8_t)((x[3] >> 3) & 7);
        if (r->src >= EVKP_MXS_N) r->src = 0;
        if (r->dest >= EVKP_MXD_N) r->dest = 0;
        if (r->curve > 4) r->curve = 0;
        if (r->el > 4) r->el = 0;
        if (r->op > 6) r->op = 0;
        any |= r->src && r->dest && r->amount;
    }
    for (int k = 0; k < 2; ++k) {
        const uint8_t x = b[18 + k];
        m->lfo[k].div = (uint8_t)mini(x & 15, EVKP_MX_DIVS - 1); m->lfo[k].shape = (uint8_t)mini((x >> 4) & 7, 5); m->lfo[k].retrig = (uint8_t)(x >> 7);
    }
    if (evkp_mx_len(rec, size) == EVKP_MX_LONG)
        for (int k = 0; k < 2; ++k) {
            const uint8_t* x = b + 20 + 18 * k;
            evkp_mxlane* l = &m->lane[k];
            l->len = (uint8_t)((x[0] & 15) + 1); l->glide = (uint8_t)(x[0] >> 7); l->div = (uint8_t)mini(x[1], EVKP_MX_DIVS - 1);
            for (int j = 0; j < EVKP_MX_STEPS; ++j) { const int8_t v = (int8_t)x[2 + j]; l->step[j] = (int8_t)(v < -100 ? -100 : v > 100 ? 100 : v); }
        }
    m->on = (uint8_t)any;
    return any;
}

int evkp_vf_multi(const uint8_t* image, uint32_t size, int k, evkp_multi* out)
{
    zero(out, sizeof *out);
    if (k < 0 || k > 15 || MULTIS + MULTI_SZ * (uint32_t)(k + 1) > size) return 0;
    return evkp_vf_multi_record(image, size, image + MULTIS + MULTI_SZ * k, out);
}
uint32_t evkp_vf_multi_offset(int k) { return MULTIS + MULTI_SZ * (uint32_t)k; }
int evkp_vf_multi_record(const uint8_t* image, uint32_t size, const uint8_t* r, evkp_multi* out)
{
    zero(out, sizeof *out);
    int len = 20;
    while (len > 0 && (r[len - 1] == ' ' || r[len - 1] == 0)) --len;
    for (int i = 0; i < len && i < 12; ++i) { const uint8_t c = r[i]; out->name[i] = (char)(c < 32 || c > 126 ? '?' : c); }
    effects(out->fx, r + 20);
    for (int c = 0; c < 16; ++c) {
        const uint8_t* x = r + 58 + 7 * c;
        evkp_multipart* p = &out->parts[c];
        const int memory = x[1] & 3, voice = x[2];       /* (memory 0: internal) */
        p->voice = 0xFFFF;
        if (memory == 0 && voice < 64) {
            const uint32_t at = recordOffsetIn(voice, size);
            const int mode = at < size ? image[at] : 255;
            if (at + recordSizeIn(voice, size) <= size && (layout(mode) || mode == 10)) p->voice = (uint16_t)voice;
        }
        p->volume = (uint8_t)clampi(x[3], 0, 127);
        p->pan = (uint8_t)clampi(x[6], 0, 63);
        p->tune = (int8_t)clampi((int)x[4] - 64, -128, 127);
        p->noteShift = (int8_t)clampi((int)x[5] - 64, -64, 63);
        p->outputs = (uint8_t)((x[0] & 1) | (((x[0] >> 1) & 1) << 1));
    }
    return 1;
}
