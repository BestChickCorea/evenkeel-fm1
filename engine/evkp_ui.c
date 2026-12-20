/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the panel (see evkp_ui.h). Every screen is a list of sections, each a list of settings, shown four to
 * a page as the lost 0.9 build showed them (its pages, labels, colours and layout, recovered from its emulator's
 * screens on 3 Dec 2026). A setting is a place in the edit buffer (or the global settings), how it is stored there
 * and how it reads; the knobs move it, the screen shows it. Plain C, no allocation, no library calls. */
#include "evkp_ui.h"
#include "evkp_vf.h"

typedef struct { uint16_t off; int8_t xoff, yoff; uint8_t w, h, adv; } evkp_glyph;
typedef struct { uint8_t height, ascent; const evkp_glyph* glyphs; const uint8_t* data; } evkp_font;
#include "evkp_font.inc"

#define RGB(c) ((uint16_t)((((c) >> 19) & 31) << 11 | (((c) >> 10) & 63) << 5 | (((c) >> 3) & 31)))
enum {
    C_BG = 0x080c10, C_CARD = 0x182028, C_LINE = 0x283038, C_LABEL = 0x8894a0, C_TEXT = 0xf0f0f0, C_DIMTEXT = 0xd0d4d0,
    C_DOT = 0x405058, C_WM = 0x38c090, C_POP = 0x202a34
};
static const uint32_t kKnob[4] = {0xf86848, 0xf8c038, 0x38d098, 0x48a8f8};
static const uint32_t kModeColour[EVKP_BTNS] = {0xf86cb8, 0x80dc68, 0xf88c58, 0x58c8f8, 0xb084f8, 0xc8c8c8, 0xf0f0f0, 0xf85858,
                                               0xf8c840, 0x40dc78, 0xf8a048, 0x48d8d0, 0xf0f0f0, 0xf0f0f0};
static const char* const kModeName[EVKP_BTNS] = {"FX", "SCL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "FLT", "MIX", "PLAY", "FLOW", "", ""};

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int sm(int v, int bits) { const int mag = v & ((1 << bits) - 1); return ((v >> bits) & 1) ? -mag : mag; }
static void copy(void* d, const void* s, unsigned n) { uint8_t* a = (uint8_t*)d; const uint8_t* b = (const uint8_t*)s; while (n--) *a++ = *b++; }
static void fill(void* d, int v, unsigned n) { uint8_t* a = (uint8_t*)d; while (n--) *a++ = (uint8_t)v; }

/* ------------------------------------------------------------------ text */
static char* put(char* o, const char* s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char* putd(char* o, int v)
{
    char t[12]; int n = 0;
    if (v < 0) { *o++ = '-'; v = -v; }
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *o++ = t[--n];
    *o = 0; return o;
}
static char* puts_(char* o, int v) { if (v >= 0) *o++ = '+'; return putd(o, v); }  /* signed: +n, 0 as +0 */
static char* putf(char* o, float v, int dec)
{
    int scale = 1; for (int i = 0; i < dec; ++i) scale *= 10;
    if (v < 0) { *o++ = '-'; v = -v; }
    const int n = (int)(v * (float)scale + 0.5f);
    o = putd(o, n / scale);
    if (dec) { *o++ = '.'; int f = n % scale; for (int d = scale / 10; d; d /= 10) { *o++ = (char)('0' + f / d); f %= d; } }
    *o = 0; return o;
}
static char* putHz(char* o, float hz)
{
    if (hz < 1000.f) { o = putd(o, (int)(hz + 0.5f)); return put(o, " Hz"); }
    o = putf(o, hz / 1000.f, 2); return put(o, " kHz");
}
static char* putNote(char* o, int n)
{
    static const char* const nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    o = put(o, nm[clampi(n, 0, 127) % 12]);
    return putd(o, clampi(n, 0, 127) / 12 - 2);
}
static char* putSlot(char* o, int k) { *o++ = (char)('A' + k / 16); *o++ = (char)('0' + (k % 16 + 1) / 10); *o++ = (char)('0' + (k % 16 + 1) % 10); *o = 0; return o; }

/* ------------------------------------------------------------------ the lists */
static const char* const kVoiceModes[11] = {"1FM mono", "2FM mono", "4FM mono", "1FM poly", "2FM poly", "1WM poly", "2WM poly",
                                            "4WM poly", "1FM+1WM", "2FM+2WM", "drum set"};
static const char* const kLayouts[11] = {"F", "FF", "FFFF", "F", "FF", "W", "WW", "WWWW", "FW", "FFWW", ""};
static const char* const kOffOn[2] = {"Off", "On"};
static const char* const kPorta[2] = {"Fingered", "Full time"};
static const char* const kFreq[2] = {"Normal (follows keys)", "Fixed"};
static const char* const kEgMode[2] = {"Attack (starts at 0)", "Hold (starts at maximum)"};
/* (0.9.19) one wave list: the card's 12 drum waves are waves 113-124 after the 112 (source 1 in the voice data, as
   the SY77 keeps them; the Source list steps over it) */
static const char* const kWmSources[5] = {"Wave", "Wave", "FM element", "Single cycle", "Model engine"};
static const char* const kCrush[8] = {"Off", "12 bits", "10 bits", "8 bits", "6 bits", "5 bits", "4 bits", "3 bits"};
static const char* const kTap[3] = {"Raw wave", "+ drive", "+ filter"};
static const char* const kLfoWave[6] = {"Triangle", "Saw down", "Saw up", "Square", "Sine", "Sample & hold"};
static const char* const kSubWave[4] = {"Triangle", "Saw down", "Square", "Sample & hold"};
static const char* const kSubMode[2] = {"Delay", "Decay"};
static const char* const kRangeFm[4] = {"8 octaves", "2 octaves", "1 octave", "1/2 octave"};
static const char* const kRangeWm[4] = {"2 octaves (0)", "2 octaves", "1 octave", "1/2 octave"};
static const char* const kFilterType[3] = {"Thru", "Low-pass", "High-pass"};
static const char* const kMovedBy[3] = {"Envelope", "LFO", "Envelope + velocity"};
static const char* const kInputs[11] = {"Nothing", "Previous operator", "Sample element", "Register 1", "Register 2", "Register 3",
                                        "Feedback 1", "Feedback 2", "Feedback 3", "Accumulator", "Noise"};
static const char* const kStores[4] = {"Nothing", "Register / feedback 1", "Register / feedback 2", "Register / feedback 3"};
static const char* const kFreqMode[2] = {"Ratio", "Fixed"};
static const char* const kFixedBase[5] = {"0 Hz (silent) base", "1 Hz base", "10 Hz base", "100 Hz base", "1 kHz base"};
static const char* const kLoop[4] = {"S1", "S2", "S3", "S4 (hold)"};
static const char* const kCorrection[8] = {"0 dB", "-3.0 dB", "-6.0 dB", "-8.3 dB", "-9.8 dB", "-12.1 dB", "-14.3 dB", "-15.8 dB"};
static const char* const kFxMode[4] = {"0: off", "1: two chains", "2: Rev 1+2 on group 1", "3: Mod 1 L + Mod 2 R into Revs"};
static const char* const kModTypes[5] = {"0 Through", "1 St.Chorus", "2 St.Flange", "3 Ensemble", "4 Tremolo"};
static const char* const kRevTypes[41] = {"0 Through", "1 Rev.Hall", "2 Rev.Room", "3 Rev.Plate", "4 Rev.Church", "5 Rev.Club", "6 Rev.Stage",
    "7 Bath Room", "8 Metal Rev", "9 Single Dly", "10 Delay L,R", "11 St.Echo", "12 Doubler 1", "13 Doubler 2", "14 Ping-Pong",
    "15 Pan Refl.", "16 Early Ref.", "17 Gate Rev.", "18 Reverse Gate", "19 FB E.Ref.", "20 FB Gate", "21 FB Reverse", "22 S.Dly&Rev",
    "23 L/R Dly&Rev", "24 Tunnel Rev.", "25 Tone Ctrl 1", "26 Dly+Tone1", "27 L/R Dly+Tone1", "28 Tone Ctrl 2", "29 Dly+Tone2",
    "30 L/R Dly+Tone2", "31 Dist+Rev", "32 Dist+S.Dly", "33 Dist+L/R Dly", "34 Distortion", "35 Ind.Delay", "36 Ind.Tone",
    "37 Ind.Dist", "38 Ind.Rev", "39 Ind.Dly&Rev", "40 Ind.Rev&Dly"};
static const char* const kVelCurve[6] = {"0 Normal", "1 Soft", "2 Softer", "3 Easy", "4 Wide", "5 Hard"};
static const char* const kNotesRx[2] = {"All", "Off"};
static const char* const kProgChange[3] = {"Off", "Normal", "Direct"};
static const char* const kPlayMode[2] = {"Voice", "Multi"};
static const char* const kFxQuality[4] = {"Full", "Light", "Off", "Auto"};   /* (Auto, 0.9.7: Full, Light while busy) */
static const char* const kFxFrom[2] = {"Each voice", "Global"};
static const char* const kOutput[3] = {"Limiter", "Glue + limiter", "Off"};
static const char* const kUsbPort[2] = {"Computer", "Keyboard"};   /* (0.9.18) */
static const char* const kPartOut[4] = {"Off", "Output 1", "Output 2", "Both"};
static const char* const kPerc[3] = {"Off", "Second", "Third"};
static const char* const kPercDecay[2] = {"Slow", "Fast"};
static const char* const kPercLevel[2] = {"Normal", "Soft"};
static const char* const kPipes[2] = {"Tonewheels", "Ranks"};
static const char* const kObjects[8] = {"Marimba bar", "Free bar", "Bell", "Glass", "Tine", "Drum head", "Plate", "String"};
static const char* const kShapes[6] = {"Pluck", "Hammer", "Sine", "Saw", "Square", "Noise"};
static const char* const kPaths[4] = {"Round", "Skip 3", "Skip 5", "Skip 7"};
static const char* const kFormantVoice[4] = {"Bass", "Tenor", "Alto", "Soprano"};
static const char* const kModelTitle[8] = {"Plucked string", "Tonewheel organ", "Struck modes", "Scanned string", "Formant voice",
    "Analog", "Wave morph", "Synth drum"};
static const char* const kWaves[112] = {"Piano", "Trumpet", "MuteTp", "Horn", "Flugel", "Trombone", "Brass", "Flute", "Clarinet",
    "Tenor Sax", "Alto Sax", "GtrSteel", "EGSngl", "EGHumbk", "EG Harmo", "EG mute", "E.Bass", "Thumping", "Popping", "Fretless",
    "Wood Bass", "Shamisen", "Koto", "Violin", "Pizz", "Strings", "AnlgBass", "Anlg Brs", "Chorus", "Texture 1", "Vib 1", "Marimba",
    "Tubular", "CeleWv", "HarpsiWv", "E.P. Wv", "PipeWv", "Organ Wv", "TubaWv", "PiccoWv", "S.SaxWv", "BassonWv", "RecoWv",
    "MuteTpWv", "GutWv", "12StrWv", "Bass Wv", "Cello Wv", "ContraWv", "Xylo Wv", "GlockWv", "Harp Wv", "SitarWv", "StlDrmWv",
    "MtReedWv", "Vox Attack", "AnlgSaw 1", "AnlgSaw 2", "Digital 1", "Digital 2", "Digital 3", "Pulse 10", "Pulse 25", "Pulse 50",
    "Tri", "Piano Np", "E.P. Np", "Vibe Np", "DmpPiano", "Bottle 1", "Bottle 2", "Bottle 3", "Tube", "Vocal Ga", "Vocal Ba",
    "Sax trans", "Bow trans", "Texture 5", "Texture 6", "Bamboo", "Cup Echo", "Digi Atk", "Texture 3", "Texture 4", "Water", "Steam", "Narrow",
    "Airy", "Texture 2", "Noise", "Bell mix", "Breath Vox", "BD1", "BD2", "BD3", "BD4", "SD1", "SD2", "SD3", "SD roll", "Rim", "Tom 1",
    "Tom 2", "HH closed", "HH open", "Crash", "Ride", "Claps", "Cowbell", "Tambrn", "Shaker", "Analg Perc"};
static const char* const kCard[12] = {"Kick", "SD 1 Dry", "SD 1 Rim", "SD 2", "SD 3", "HH Light", "HH Mid", "HH Heavy", "HH Open",
                                      "HH Pedal", "Card 11", "Card 12"};
/* (0.9.19) wave v (0-123: 112 preset waves, then the 12 drum waves): its name, a swapped ROM's where it gives one */
static const char* waveName(const evkp_ui* ui, int v, char* buf)
{
    v = clampi(v, 0, 123);
    const char* n = ui->h.waveNames ? ui->h.waveNames + EVKP_WAVE_NAME * v : 0;
    if (n && n[0]) { int k = 0; while (k < EVKP_WAVE_NAME && n[k]) { buf[k] = n[k]; ++k; } buf[k] = 0; return buf; }
    return v >= 112 ? kCard[v - 112] : kWaves[v];
}
static const char* const kCycles[32] = {"GapSaw", "VGame", "Overtone", "OscChip", "FM Synth", "HumanVoice", "Blended", "Stereo",
    "Granular", "E.Organ", "E.Bass Cyc", "Snippet", "Symmetric", "Sax Cycle", "Clav Cycle", "Distorted", "Sine 5bit", "CelloCycle",
    "Raw", "VG Square", "C604", "Linear", "PianoCycle", "HandDrawn", "Gtr Cycle", "EP Cycle", "D.Bass Cyc", "PluckAlgo",
    "Clar Cycle", "Birds", "Theremin", "BrightSaw"};
enum { NMODELS = 56 };
static const char* const kModels[NMODELS] = {"Koto", "Nylon", "Pizz", "Harp", "Shamisen", "Harpsi", "Jazz Perc", "Full Organ", "Gospel",
    "Onions", "Whiter", "Flute 8'", "Principal", "Full Pipes", "Flute Pipe", "Marimba", "Vibes", "Glock", "Bell", "Glass", "Tine",
    "Plate", "Drum", "Scan Pluck", "Scan Hammer", "Scan Drift", "Scan Grit", "Bass Ah", "Tenor Oh", "Alto Ee", "Soprano Ah", "Choir Oo",
    /* 0.9.0: Analog, Morph, Drum (waves/models2.txt) */
    "Saw Lead", "Square Lead", "PWM Pad", "Saw Stack", "Sync Lead", "Sub Bass", "Tri Flute", "Analog Brass",
    "Morph Voice", "Morph Keys", "Morph Pulse", "Morph Organ", "Morph Bass", "Morph Sweep",
    "Kick", "Deep Kick", "Snare", "Snappy Snare", "Tuned Tom", "Closed Hat", "Open Hat", "Clap", "Rim", "Cowbell"};
static const char* const kVaWaves[5] = {"Saw", "Square", "Pulse", "Triangle", "Saw stack"};
static const char* const kVaInterval[5] = {"Unison", "Fifth", "Octave", "Octave down", "Two octaves"};
static const char* const kDrumKinds[8] = {"Kick", "Snare", "Tom", "Closed hat", "Open hat", "Clap", "Rim", "Cowbell"};
static const char* const kTunings[64] = {"Equal temperament", "Pure major C", "Pure major C#", "Pure major D", "Pure major D#",
    "Pure major E", "Pure major F", "Pure major F#", "Pure major G", "Pure major G#", "Pure major A", "Pure major A#", "Pure major B",
    "Pure minor A", "Pure minor A#", "Pure minor B", "Pure minor C", "Pure minor C#", "Pure minor D", "Pure minor D#", "Pure minor E",
    "Pure minor F", "Pure minor F#", "Pure minor G", "Pure minor G#", "Mean tone C", "Mean tone C#", "Mean tone D", "Mean tone D#",
    "Mean tone E", "Mean tone F", "Mean tone F#", "Mean tone G", "Mean tone G#", "Mean tone A", "Mean tone A#", "Mean tone B",
    "Pythagorean C", "Pythagorean C#", "Pythagorean D", "Pythagorean D#", "Pythagorean E", "Pythagorean F", "Pythagorean F#",
    "Pythagorean G", "Pythagorean G#", "Pythagorean A", "Pythagorean A#", "Pythagorean B", "Werckmeister", "Kirnberger",
    "Vallotti & Young", "1/4 shifted equal", "1/4 tone", "1/8 tone", "Extra 1 (as equal)", "Extra 2 (as equal)",
    "Extra 3 (as equal)", "1/4 Tone lo", "Harmonic A", "Reverse", "Extra 4 (as equal)", "Extra 5 (as equal)", "Extra 6 (as equal)"};
static const char* const kPans[64] = {"Center", "Right 6", "Right 5", "Right 4", "Right 3", "Right 2", "Right 1", "Left 6", "Left 5",
    "Left 4", "Left 3", "Left 2", "Left 1", "L>R slow", "L>R", "L>R fast", "R>L slow", "R>L", "R>L fast", "C>R slow", "C>R",
    "C>R fast", "C->R slow", "C->R", "C->R fast", "C>L slow", "C>L", "C>L fast", "C->L slow", "C->L", "C->L fast", "L<>R slow",
    "L<>R", "L<>R Narrw", "L<>R Fast", "R<>L Slow", "R<>L", "R<>L Narrw", "R<>L Fast", "C>R<>L Slw", "C>R<>L S&N", "C>R<>L",
    "C>R<>L Fst", "C->R<>L Sl", "C->R<>L", "C->R<>L Fs", "C>L<>R Slw", "C>L<>R S&N", "C>L<>R", "C>L<>R Fst", "C->L<>R Sl",
    "C->L<>R", "C->L<>R Fs", "LFO", "LFO Wide", "Note Wide", "Note Narrw", "NoteW+EG N", "NoteN+EG W", "Vel Wide", "Vel Narrow",
    "Vel W+EG N", "R&L 1", "R&L 2"};

/* ------------------------------------------------------------------ the settings */
enum { S_REC, S_SET, S_MODEL, S_SPEC, S_MTX };                                   /* where it lives (S_MTX: the voice's mod matrix block, evkp_mx_*) */
enum { E_RAW, E_B64, E_B128, E_SM3, E_SM4, E_U16, E_INV63, E_B31, E_S8, E_M1 };  /* how it's stored (E_S8: a signed byte; E_M1: one less) */
enum { F_NUM, F_SGN, F_NOTE, F_LIST, F_PCT, F_SHARE, F_CC, F_CCNUM, F_MICRO, F_PAN, F_WAVE, F_LFOHZ, F_SUBHZ, F_LFODELAY,
       F_SUBTIME, F_DEG, F_CUTOFF, F_ALG, F_CH, F_OMNI, F_DRIVE, F_FXP, F_COARSE, F_FINE, F_DELAY, F_BPM, F_MS, F_MS50, F_VOWEL,
       F_S128, F_OP_WAVE, F_FIXVEL, F_PLUS1, F_DRAWBAR, F_LEVEL127PCT, F_MPAN };
enum { SP_VMODE, SP_SAVETO, SP_LETTER, SP_CHAR, SP_DRUMKEY, SP_MPRESET, SP_PART, SP_MVOICE, SP_SAVEACT, SP_FORGET };
static const char* const kSaveAct[2] = {"Store the voice", "Empty the slot"};
typedef struct {
    const char* label;
    uint8_t src, enc, fmt, sh, bits, step;
    uint16_t off;
    int16_t lo, hi;
    const char* const* list;
} prm;
#define P(l, o, e, f, lo, hi) {l, S_REC, e, f, 0, 0, 1, o, lo, hi, 0}
#define PL(l, o, list, n) {l, S_REC, E_RAW, F_LIST, 0, 0, 1, o, 0, (n) - 1, list}
#define PB(l, o, sh, bits, list, n) {l, S_REC, E_RAW, F_LIST, sh, bits, 1, o, 0, (n) - 1, list}
#define PBN(l, o, sh, bits, f, lo, hi) {l, S_REC, E_RAW, f, sh, bits, 1, o, lo, hi, 0}

/* the voice's common settings (record bytes) */
static const prm kVoiceMode[] = {{"Voice mode", S_SPEC, E_RAW, F_LIST, 0, 0, 1, SP_VMODE, 0, 10, kVoiceModes}};
static const prm kPitchVol[] = {P("Micro tuning", 58, E_RAW, F_MICRO, 0, 65), P("Random pitch", 59, E_RAW, F_NUM, 0, 7),
    PL("Portamento", 60, kPorta, 2), P("Time", 61, E_RAW, F_NUM, 0, 127), P("Volume", 63, E_RAW, F_NUM, 0, 127)};
static const prm kControllers[] = {P("Wheel range", 40, E_RAW, F_NUM, 0, 12), P("Aftertouch bend", 41, E_SM4, F_SGN, -12, 12),
    P("Vibrato by", 42, E_RAW, F_CC, 0, 120), P("Vibrato depth", 43, E_RAW, F_NUM, 0, 127),
    P("Tremolo by", 44, E_RAW, F_CC, 0, 120), P("Tremolo depth", 45, E_RAW, F_NUM, 0, 127),
    P("Filter mod by", 46, E_RAW, F_CC, 0, 120), P("Filter mod depth", 47, E_RAW, F_NUM, 0, 127),
    P("Pan LFO by", 48, E_RAW, F_CC, 0, 120), P("Pan LFO depth", 49, E_RAW, F_NUM, 0, 127),
    P("Pan position by", 52, E_RAW, F_CC, 0, 120), P("Pan position depth", 53, E_RAW, F_NUM, 0, 127),
    P("Brightness by", 50, E_RAW, F_CC, 0, 120), P("Brightness depth", 51, E_RAW, F_NUM, 0, 127),
    P("EG bias by", 54, E_RAW, F_CC, 0, 120), P("EG bias depth", 55, E_RAW, F_NUM, 0, 127),
    P("Volume by", 56, E_RAW, F_CC, 0, 120), P("Volume lowest", 57, E_RAW, F_NUM, 0, 127)};
static const prm kHome[] = {P("Volume", 63, E_RAW, F_NUM, 0, 127), P("Wheel range", 40, E_RAW, F_NUM, 0, 12),
    P("Time", 61, E_RAW, F_NUM, 0, 127), {"Master", S_SET, E_RAW, F_LEVEL127PCT, 0, 0, 2, 11, 0, 127, 0}};
/* an element's switches (66 + 9e) */
static const prm kSwitches[] = {P("Level", 0, E_RAW, F_NUM, 0, 127), P("Detune", 1, E_SM3, F_SGN, -7, 7),
    P("Note shift", 2, E_B64, F_SGN, -64, 63), P("Lowest note", 3, E_RAW, F_NOTE, 0, 127), P("Highest note", 4, E_RAW, F_NOTE, 0, 127),
    P("Lowest velocity", 5, E_RAW, F_NUM, 1, 127), P("Highest velocity", 6, E_RAW, F_NUM, 1, 127),
    P("Dynamic pan", 7, E_RAW, F_PAN, 0, 95), PB("Micro tuning", 8, 0, 1, kOffOn, 2), PB("Output 1", 8, 1, 1, kOffOn, 2),
    PB("Output 2", 8, 2, 1, kOffOn, 2)};
/* MIX (0.9.13): each element's level, detune, note shift and pan side by side (their switches, 66 + 9e) */
#define MIX4(l, o, e, f, lo, hi) {P(l " 1", o, e, f, lo, hi), P(l " 2", o, e, f, lo, hi), P(l " 3", o, e, f, lo, hi), P(l " 4", o, e, f, lo, hi)}
static const prm kMixLevel[4] = MIX4("Element", 0, E_RAW, F_NUM, 0, 127);
static const prm kMixDetune[4] = MIX4("Element", 1, E_SM3, F_SGN, -7, 7);
static const prm kMixShift[4] = MIX4("Element", 2, E_B64, F_SGN, -64, 63);
static const prm kMixPan[4] = MIX4("Element", 7, E_RAW, F_PAN, 0, 95);
/* ... and in multi mode the parts' volumes and pans (a part: 58 + 7p) */
#define PART16(o, f, lo, hi) {P("Part 1", o, E_RAW, f, lo, hi), P("Part 2", o, E_RAW, f, lo, hi), P("Part 3", o, E_RAW, f, lo, hi), \
    P("Part 4", o, E_RAW, f, lo, hi), P("Part 5", o, E_RAW, f, lo, hi), P("Part 6", o, E_RAW, f, lo, hi), P("Part 7", o, E_RAW, f, lo, hi), \
    P("Part 8", o, E_RAW, f, lo, hi), P("Part 9", o, E_RAW, f, lo, hi), P("Part 10", o, E_RAW, f, lo, hi), P("Part 11", o, E_RAW, f, lo, hi), \
    P("Part 12", o, E_RAW, f, lo, hi), P("Part 13", o, E_RAW, f, lo, hi), P("Part 14", o, E_RAW, f, lo, hi), P("Part 15", o, E_RAW, f, lo, hi), \
    P("Part 16", o, E_RAW, f, lo, hi)}
static const prm kMixPartVol[16] = PART16(3, F_NUM, 0, 127);
static const prm kMixPartPan[16] = PART16(6, F_MPAN, 0, 63);
/* a sample element (from its start) */
static const prm kWmSource[] = {PL("Source", 0, kWmSources, 5), P("Wave", 1, E_RAW, F_WAVE, 0, 123), PB("Frequency", 2, 0, 1, kFreq, 2),
    P("Fixed note", 3, E_RAW, F_NOTE, 0, 127), P("Fine", 4, E_B64, F_SGN, -64, 63)};
static const prm kCharacter[] = {P("Drive", 14, E_RAW, F_DRIVE, 0, 127), PB("Crush", 15, 0, 3, kCrush, 8), PB("FM hears", 15, 4, 2, kTap, 3)};
static const prm kWmEg[] = {PB("Mode", 79, 0, 1, kEgMode, 2), P("Rate 1 / hold", 80, E_RAW, F_NUM, 0, 63), P("Rate 2", 81, E_RAW, F_NUM, 0, 63),
    P("Level 2", 85, E_RAW, F_NUM, 0, 63), P("Rate 3", 82, E_RAW, F_NUM, 0, 63), P("Level 3", 86, E_RAW, F_NUM, 0, 63),
    P("Rate 4", 83, E_RAW, F_NUM, 0, 63), P("Release", 84, E_RAW, F_NUM, 0, 63), P("Rate scaling", 87, E_SM3, F_SGN, -7, 7)};
static const prm kWmScaling[] = {P("Break point 1", 88, E_RAW, F_NOTE, 0, 127), P("Offset 1", 92, E_B128, F_SGN, -127, 127),
    P("Break point 2", 89, E_RAW, F_NOTE, 0, 127), P("Offset 2", 93, E_B128, F_SGN, -127, 127),
    P("Break point 3", 90, E_RAW, F_NOTE, 0, 127), P("Offset 3", 94, E_B128, F_SGN, -127, 127),
    P("Break point 4", 91, E_RAW, F_NOTE, 0, 127), P("Offset 4", 95, E_B128, F_SGN, -127, 127)};
static const prm kWmSens[] = {P("Velocity", 96, E_SM3, F_SGN, -7, 7), PB("Rate velocity", 97, 0, 1, kOffOn, 2),
    P("AMod sens", 98, E_SM3, F_SGN, -7, 7), PBN("PMod sens", 5, 0, 3, F_NUM, 0, 7)};
static const prm kWmLfo[] = {PL("Wave", 23, kLfoWave, 6), P("Speed", 18, E_RAW, F_LFOHZ, 0, 99), P("Delay", 19, E_RAW, F_LFODELAY, 0, 99),
    P("Pitch depth", 20, E_RAW, F_NUM, 0, 127), P("Amp depth", 21, E_RAW, F_NUM, 0, 127), P("Filter depth", 22, E_RAW, F_NUM, 0, 127),
    P("Initial phase", 24, E_RAW, F_DEG, 0, 127)};
static const prm kWmLfoB[] = {P("Speed", 18, E_RAW, F_LFOHZ, 0, 99), P("Delay", 19, E_RAW, F_LFODELAY, 0, 99), PL("Wave", 23, kLfoWave, 6),
    P("Pitch depth", 20, E_RAW, F_NUM, 0, 127), P("Amp depth", 21, E_RAW, F_NUM, 0, 127), P("Filter depth", 22, E_RAW, F_NUM, 0, 127),
    P("Initial phase", 24, E_RAW, F_DEG, 0, 127)};
/* the pitch EG: a sample element's from its byte 6, an FM element's from its common block's byte 1 */
static const prm kWmPeg[] = {PBN("Range", 15, 0, 2, F_LIST, 0, 3), P("Rate scaling", 16, E_SM3, F_SGN, -7, 7),
    PB("Velocity", 17, 0, 1, kOffOn, 2), P("Level 0", 10, E_B64, F_SGN, -64, 63), P("Rate 1", 6, E_RAW, F_NUM, 0, 63),
    P("Level 1", 11, E_B64, F_SGN, -64, 63), P("Rate 2", 7, E_RAW, F_NUM, 0, 63), P("Level 2", 12, E_B64, F_SGN, -64, 63),
    P("Rate 3", 8, E_RAW, F_NUM, 0, 63), P("Level 3", 13, E_B64, F_SGN, -64, 63), P("Release", 9, E_RAW, F_NUM, 0, 63),
    P("Release level", 14, E_B64, F_SGN, -64, 63)};
static const prm kFmPeg[] = {P("Level 0", 5, E_B64, F_SGN, -64, 63), P("Rate 1", 1, E_RAW, F_NUM, 0, 63), P("Level 1", 6, E_B64, F_SGN, -64, 63),
    P("Rate 2", 2, E_RAW, F_NUM, 0, 63), P("Level 2", 7, E_B64, F_SGN, -64, 63), P("Rate 3", 3, E_RAW, F_NUM, 0, 63),
    P("Level 3", 8, E_B64, F_SGN, -64, 63), P("Release", 4, E_RAW, F_NUM, 0, 63), P("Release level", 9, E_B64, F_SGN, -64, 63),
    PB("Range", 10, 0, 2, kRangeFm, 4), P("Rate scaling", 11, E_SM3, F_SGN, -7, 7), PB("Velocity", 12, 0, 1, kOffOn, 2)};
static const prm kWmPegEnv[] = {P("Level 0", 10, E_B64, F_SGN, -64, 63), P("Rate 1", 6, E_RAW, F_NUM, 0, 63),
    P("Level 1", 11, E_B64, F_SGN, -64, 63), P("Rate 2", 7, E_RAW, F_NUM, 0, 63), P("Level 2", 12, E_B64, F_SGN, -64, 63),
    P("Rate 3", 8, E_RAW, F_NUM, 0, 63), P("Level 3", 13, E_B64, F_SGN, -64, 63), P("Release", 9, E_RAW, F_NUM, 0, 63),
    P("Release level", 14, E_B64, F_SGN, -64, 63), PBN("Range", 15, 0, 2, F_LIST, 0, 3), P("Rate scaling", 16, E_SM3, F_SGN, -7, 7),
    PB("Velocity", 17, 0, 1, kOffOn, 2)};
/* the FM element's LFOs (its common block) */
static const prm kFmLfo[] = {P("Speed", 14, E_RAW, F_LFOHZ, 0, 99), P("Delay", 15, E_RAW, F_LFODELAY, 0, 99), PL("Wave", 19, kLfoWave, 6),
    P("Pitch depth", 16, E_RAW, F_NUM, 0, 127), P("Amp depth", 17, E_RAW, F_NUM, 0, 127), P("Filter depth", 18, E_RAW, F_NUM, 0, 127),
    P("Initial phase", 20, E_RAW, F_DEG, 0, 127), P("Speed", 23, E_RAW, F_SUBHZ, 0, 127), P("Pitch depth", 26, E_RAW, F_NUM, 0, 127),
    PL("Wave", 22, kSubWave, 4), PB("Mode", 24, 0, 1, kSubMode, 2), P("Time", 25, E_RAW, F_SUBTIME, 0, 99)};
/* a filter (25 bytes) */
static const prm kFilter[] = {PL("Type", 0, kFilterType, 3), P("Cutoff", 1, E_RAW, F_CUTOFF, 0, 127), PL("Moved by", 2, kMovedBy, 3),
    P("EG level 0", 9, E_B64, F_SGN, -64, 63), P("EG rate 1", 3, E_RAW, F_NUM, 0, 63), P("EG level 1", 10, E_B64, F_SGN, -64, 63),
    P("EG rate 2", 4, E_RAW, F_NUM, 0, 63), P("EG level 2", 11, E_B64, F_SGN, -64, 63), P("EG rate 3", 5, E_RAW, F_NUM, 0, 63),
    P("EG level 3", 12, E_B64, F_SGN, -64, 63), P("EG rate 4", 6, E_RAW, F_NUM, 0, 63), P("EG level 4", 13, E_B64, F_SGN, -64, 63),
    P("Release 1", 7, E_RAW, F_NUM, 0, 63), P("Release level 1", 14, E_B64, F_SGN, -64, 63), P("Release 2", 8, E_RAW, F_NUM, 0, 63),
    P("Release level 2", 15, E_B64, F_SGN, -64, 63), P("Rate scaling", 16, E_SM3, F_SGN, -7, 7),
    P("Break point 1", 17, E_RAW, F_NOTE, 0, 127), P("Offset 1", 21, E_B128, F_SGN, -127, 127),
    P("Break point 2", 18, E_RAW, F_NOTE, 0, 127), P("Offset 2", 22, E_B128, F_SGN, -127, 127),
    P("Break point 3", 19, E_RAW, F_NOTE, 0, 127), P("Offset 3", 23, E_B128, F_SGN, -127, 127),
    P("Break point 4", 20, E_RAW, F_NOTE, 0, 127), P("Offset 4", 24, E_B128, F_SGN, -127, 127)};
static const prm kFilterCommon[] = {P("Resonance", 0, E_RAW, F_NUM, 0, 99), P("Velocity", 1, E_SM3, F_SGN, -7, 7),
    P("LFO sens", 2, E_SM3, F_SGN, -7, 7)};
/* an FM operator (39 bytes) */
static const prm kOpInputs[] = {P("Algorithm", 0, E_RAW, F_ALG, 0, 44), PB("Input 1 from", 19, 0, 4, kInputs, 11),
    PBN("Input 1 level", 21, 0, 3, F_NUM, 0, 7), PB("Input 2 from", 19, 4, 4, kInputs, 11), PBN("Input 2 level", 21, 3, 3, F_NUM, 0, 7),
    PB("Stores to", 20, 0, 2, kStores, 4), PB("To accumulator", 20, 2, 2, kOffOn, 2), PB("Keeps accumulator", 20, 4, 1, kOffOn, 2)};
static const prm kOpOsc[] = {PB("Frequency", 24, 0, 1, kFreqMode, 2), P("Coarse", 37, E_RAW, F_COARSE, 0, 31), P("Fine", 38, E_RAW, F_FINE, 0, 99),
    P("Detune", 26, E_SM4, F_SGN, -15, 15), P("Wave", 23, E_RAW, F_OP_WAVE, 0, 15), PB("Phase sync", 25, 7, 1, kOffOn, 2),
    PBN("Initial phase", 25, 0, 7, F_DEG, 0, 127)};
static const prm kOpEg[] = {P("Delay", 13, E_INV63, F_DELAY, 0, 63), P("Level 0", 14, E_RAW, F_NUM, 0, 63), P("Rate 1", 0, E_RAW, F_NUM, 0, 63),
    P("Level 1", 6, E_RAW, F_NUM, 0, 63), P("Rate 2", 1, E_RAW, F_NUM, 0, 63), P("Level 2", 7, E_RAW, F_NUM, 0, 63),
    P("Rate 3", 2, E_RAW, F_NUM, 0, 63), P("Level 3", 8, E_RAW, F_NUM, 0, 63), P("Rate 4", 3, E_RAW, F_NUM, 0, 63),
    P("Level 4", 9, E_RAW, F_NUM, 0, 63), P("Release 1", 4, E_RAW, F_NUM, 0, 63), P("Release level 1", 10, E_RAW, F_NUM, 0, 63),
    P("Release 2", 5, E_RAW, F_NUM, 0, 63), P("Release level 2", 11, E_RAW, F_NUM, 0, 63), PL("Loop point", 12, kLoop, 4),
    P("Rate scaling", 15, E_SM3, F_SGN, -7, 7)};
static const prm kOpOut[] = {P("Output level", 27, E_RAW, F_NUM, 0, 127), PL("Correction", 22, kCorrection, 8),
    P("Break point 1", 28, E_RAW, F_NOTE, 0, 127), P("Offset 1", 32, E_B128, F_SGN, -127, 127),
    P("Break point 2", 29, E_RAW, F_NOTE, 0, 127), P("Offset 2", 33, E_B128, F_SGN, -127, 127),
    P("Break point 3", 30, E_RAW, F_NOTE, 0, 127), P("Offset 3", 34, E_B128, F_SGN, -127, 127),
    P("Break point 4", 31, E_RAW, F_NOTE, 0, 127), P("Offset 4", 35, E_B128, F_SGN, -127, 127)};
static const prm kOpSens[] = {P("Velocity", 17, E_SM3, F_SGN, -7, 7), PB("Rate velocity", 36, 0, 1, kOffOn, 2),
    P("AMod sens", 16, E_RAW, F_NUM, 0, 7), PBN("PMod sens", 24, 2, 3, F_NUM, 0, 7), PB("Pitch EG", 24, 1, 1, kOffOn, 2)};
/* drum keys (66 + 7k) */
static const prm kDrum[] = {{"Key", S_SPEC, E_RAW, F_NOTE, 0, 0, 1, SP_DRUMKEY, 36, 96, 0}, 
    P("Wave", 2, E_RAW, F_WAVE, 0, 123), P("Level", 3, E_RAW, F_NUM, 0, 127), P("Fine", 4, E_B64, F_SGN, -64, 63),
    P("Note shift", 5, E_B64, F_SGN, -64, 63), P("Pan", 6, E_B31, F_SGN, -31, 31), PB("Alternate", 0, 6, 1, kOffOn, 2),
    PB("Output 1", 0, 0, 1, kOffOn, 2), PB("Output 2", 0, 1, 1, kOffOn, 2)};
/* the effects (record byte 11 on) */
static const prm kEffects[] = {PL("Mode", 11, kFxMode, 4), PL("Stereo mix 1", 38, kOffOn, 2), PL("Stereo mix 2", 39, kOffOn, 2),
    PL("Type", 12, kModTypes, 5), P("Balance", 13, E_RAW, F_PCT, 0, 100), P("Level", 14, E_RAW, F_PCT, 0, 100),
    P("", 15, E_RAW, F_FXP, 0, 99), P("", 16, E_RAW, F_FXP, 0, 99), P("", 17, E_RAW, F_FXP, 0, 99), P("", 18, E_RAW, F_FXP, 0, 99),
    PL("Type", 19, kModTypes, 5), P("Balance", 20, E_RAW, F_PCT, 0, 100), P("Level", 21, E_RAW, F_PCT, 0, 100),
    P("", 22, E_RAW, F_FXP, 0, 99), P("", 23, E_RAW, F_FXP, 0, 99), P("", 24, E_RAW, F_FXP, 0, 99), P("", 25, E_RAW, F_FXP, 0, 99),
    PL("Type", 26, kRevTypes, 41), P("Balance", 27, E_RAW, F_PCT, 0, 100), P("Level", 28, E_RAW, F_PCT, 0, 100),
    P("", 29, E_RAW, F_FXP, 0, 99), P("", 30, E_RAW, F_FXP, 0, 99), P("", 31, E_RAW, F_FXP, 0, 99),
    PL("Type", 32, kRevTypes, 41), P("Balance", 33, E_RAW, F_PCT, 0, 100), P("Level", 34, E_RAW, F_PCT, 0, 100),
    P("", 35, E_RAW, F_FXP, 0, 99), P("", 36, E_RAW, F_FXP, 0, 99), P("", 37, E_RAW, F_FXP, 0, 99)};
/* SCL */
static const prm kTuning[] = {{"Note shift", S_SET, E_RAW, F_NUM, 0, 0, 1, 18, -24, 24, 0}, {"Fine tune", S_SET, E_RAW, F_NUM, 0, 0, 1, 19, -64, 63, 0},
    P("Micro tuning", 58, E_RAW, F_MICRO, 0, 65), P("Random pitch", 59, E_RAW, F_NUM, 0, 7)};
static const prm kPitchCom[] = {P("Wheel range", 40, E_RAW, F_NUM, 0, 12), P("Aftertouch bend", 41, E_SM4, F_SGN, -12, 12)};
static const prm kPitchEl[] = {P("Note shift", 2, E_B64, F_SGN, -64, 63), P("Detune", 1, E_SM3, F_SGN, -7, 7)};
/* GLO, ARP, SEQ (the settings, by their place in evkp_ui_settings) */
#define G(l, o, f, lo, hi, list) {l, S_SET, E_RAW, f, 0, 0, 1, o, lo, hi, list}
static const prm kGloKeys[] = {G("Velocity curve", 1, F_LIST, 0, 5, kVelCurve), G("Fixed velocity", 2, F_FIXVEL, 0, 127, 0),
    G("Wheel 2 sends", 3, F_CCNUM, 0, 120, 0), G("Foot sends", 4, F_CCNUM, 0, 120, 0)};
static const prm kGloMidi[] = {G("Keys channel", 5, F_CH, 0, 15, 0), G("Receive channel", 6, F_OMNI, 0, 16, 0), G("Local", 7, F_LIST, 0, 1, kOffOn),
    G("Notes received", 8, F_LIST, 0, 1, kNotesRx)};
static const prm kGloProg[] = {G("Program change", 9, F_LIST, 0, 2, kProgChange), G("Device number", 10, F_PLUS1, 0, 15, 0),
    {"Master", S_SET, E_RAW, F_LEVEL127PCT, 0, 0, 2, 11, 0, 127, 0}, G("Play mode", 23, F_LIST, 0, 1, kPlayMode)};
/* the effects' quality: Light keeps every type for about half the chip, Off lets the sound through dry */
static const prm kGloFx[] = {G("Effects quality", 28, F_LIST, 0, 3, kFxQuality), G("Effects from", 29, F_LIST, 0, 1, kFxFrom),
    G("Output", 59, F_LIST, 0, 2, kOutput)};
/* (0.9.18) the USB port: a computer (the device, as always), or a USB-MIDI keyboard through a powered hub; the large
   view: each knob's value in large type as it turns (GLO held shows the page large either way) */
static const prm kGloAccess[] = {{"USB port", S_SET, E_RAW, F_LIST, 0, 1, 1, 63, 0, 1, kUsbPort},
    {"Large view", S_SET, E_RAW, F_LIST, 1, 1, 1, 63, 0, 1, kOffOn}};
/* the global rack, condensed (its bytes read as a voice's, W_GFX): one chain for every voice and multi, both groups
   summed into it: Modulation -> Reverb -> Reverb 2 / delay. Each unit its type, balance and first two settings */
static const prm kGfxMain[] = {G("Effects from", 29, F_LIST, 0, 1, kFxFrom), G("Effects quality", 28, F_LIST, 0, 3, kFxQuality),
    PL("Modulation", 12, kModTypes, 5), PL("Reverb", 26, kRevTypes, 41)};
static const prm kGfxMod[] = {PL("Type", 12, kModTypes, 5), P("Balance", 13, E_RAW, F_PCT, 0, 100),
    P("", 15, E_RAW, F_FXP, 0, 99), P("", 16, E_RAW, F_FXP, 0, 99)};
static const prm kGfxRev[] = {PL("Type", 26, kRevTypes, 41), P("Balance", 27, E_RAW, F_PCT, 0, 100),
    P("", 29, E_RAW, F_FXP, 0, 99), P("", 30, E_RAW, F_FXP, 0, 99)};
static const prm kGfxRev2[] = {PL("Type", 32, kRevTypes, 41), P("Balance", 33, E_RAW, F_PCT, 0, 100),
    P("", 35, E_RAW, F_FXP, 0, 99), P("", 36, E_RAW, F_FXP, 0, 99)};
/* (0.9.25) PLAY: what the keys play (evkp_arp.h), by the settings' old ARP and SEQ bytes: arpMode the kind, arpLatch on
   (PLAY), arpRate, arpBpm, arpOct, seqGate (%), seqClick (the arpeggio's order, bits 0-2; its latch, bit 4; bit 7 these
   set), seqRecMode the change (%), seqPattern the Turing machine's length, seqJob the scale (bits 0-3) and its key
   (4-7), seqAmount the chord */
static const char* const kPlayKinds[5] = {"Hold", "Arpeggio", "Turing", "Markov", "Chords"};
static const char* const kPlayRates[6] = {"1/4", "1/8", "1/8 triplet", "1/16", "1/16 triplet", "1/32"};
static const char* const kPlayOrder[5] = {"Up", "Down", "Up and down", "As played", "Random"};
static const char* const kChordNames[EVKP_CHORDS] = {"None", "Major", "Minor", "7", "Maj 7", "Min 7", "Sus 2", "Sus 4", "Power", "Octave", "Scale triad", "Scale 7th"};
static const char* const kScaleNames[EVKP_SCALES] = {"Chromatic", "Major", "Minor", "Dorian", "Mixolydian", "Pent. major", "Pent. minor", "Blues", "Harm. minor", "Whole tone"};
static const char* const kKeyNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char* const kForget[2] = {"Keep", "Forget it"};
#define GB(l, o, sh, bits, list, n) {l, S_SET, E_RAW, F_LIST, sh, bits, 1, o, 0, (n) - 1, list}
static const prm kPlay[] = {G("Kind", 12, F_LIST, 0, 4, kPlayKinds), G("Tempo", 16, F_BPM, 40, 240, 0), G("Rate", 13, F_LIST, 0, 5, kPlayRates),
    G("Gate", 20, F_PCT, 5, 100, 0)};
static const prm kPlayArp[] = {GB("Order", 21, 0, 3, kPlayOrder, 5), G("Octaves", 14, F_NUM, 1, 4, 0), GB("Latch", 21, 4, 1, kOffOn, 2),
    G("Chord", 27, F_LIST, 0, EVKP_CHORDS - 1, kChordNames)};
static const prm kPlayTuring[] = {G("Change", 22, F_PCT, 0, 100, 0), G("Length", 25, F_NUM, 2, 16, 0), GB("Scale", 26, 0, 4, kScaleNames, EVKP_SCALES),
    GB("Key", 26, 4, 4, kKeyNames, 12), G("Octaves", 14, F_NUM, 1, 4, 0)};
static const prm kPlayMarkov[] = {G("Change", 22, F_PCT, 0, 100, 0), GB("Scale", 26, 0, 4, kScaleNames, EVKP_SCALES), GB("Key", 26, 4, 4, kKeyNames, 12),
    G("Octaves", 14, F_NUM, 1, 4, 0), {"Learned", S_SPEC, E_RAW, F_LIST, 0, 0, 1, SP_FORGET, 0, 1, kForget}};
static const prm kPlayChords[] = {G("Chord", 27, F_LIST, 1, EVKP_CHORDS - 1, kChordNames + 1), GB("Scale", 26, 0, 4, kScaleNames, EVKP_SCALES),
    GB("Key", 26, 4, 4, kKeyNames, 12)};
/* (0.9.27) the mod matrix (LFO pressed again: each route, the tempo LFOs, the step lanes), in the voice's matrix block
   (evkp_vf.h: evkp_mx_*; offsets from its start). A voice without one reads as an empty one, and gets one when a
   setting is first turned */
static const char* const kMxSrc[EVKP_MXS_N] = {"None", "Main LFO", "Sub LFO", "Pitch EG", "Filter EG", "Velocity", "Key", "Mod wheel",
    "Wheel 2", "Aftertouch", "Breath", "Foot", "Expression", "Bend", "Random", "Tempo LFO1", "Tempo LFO2", "Lane A", "Lane B"};
static const char* const kMxDest[EVKP_MXD_N] = {"Off", "Pitch", "Op level", "Cutoff", "Resonance", "Level", "Pan", "LFO speed", "Vibrato", "Tremolo"};
static const char* const kMxCurve[5] = {"Linear", "Slow start", "Fast start", "S-curve", "Stepped"};
static const char* const kMxSmooth[16] = {"Off", "10 ms", "20 ms", "35 ms", "50 ms", "75 ms", "100 ms", "150 ms", "200 ms", "300 ms",
    "450 ms", "600 ms", "800 ms", "1 s", "1.5 s", "2 s"};
static const char* const kMxEl[5] = {"Every", "1", "2", "3", "4"};
static const char* const kMxOp[7] = {"Every", "OP1", "OP2", "OP3", "OP4", "OP5", "OP6"};
static const char* const kMxDiv[EVKP_MX_DIVS] = {"4 bars", "2 bars", "1 bar", "1/2", "1/4 dot", "1/4", "1/4 trip", "1/8 dot", "1/8",
    "1/8 trip", "1/16 dot", "1/16", "1/16 trip", "1/32"};
static const char* const kMxShape[6] = {"Sine", "Triangle", "Saw up", "Saw down", "Square", "S&H"};
#define MX(l, o, sh, bits, f, lo, hi, list) {l, S_MTX, E_RAW, f, sh, bits, 1, o, lo, hi, list}
#define MXR(k) {MX("Source", 2 + 4 * (k), 0, 5, F_LIST, 0, EVKP_MXS_N - 1, kMxSrc), MX("Destination", 3 + 4 * (k), 0, 4, F_LIST, 0, EVKP_MXD_N - 1, kMxDest), \
    {"Amount %", S_MTX, E_S8, F_SGN, 0, 0, 1, 4 + 4 * (k), -100, 100, 0}, MX("Curve", 2 + 4 * (k), 5, 3, F_LIST, 0, 4, kMxCurve), \
    MX("Element", 5 + 4 * (k), 0, 3, F_LIST, 0, 4, kMxEl), MX("Operator", 5 + 4 * (k), 3, 3, F_LIST, 0, 6, kMxOp), \
    MX("Smooth", 3 + 4 * (k), 4, 4, F_LIST, 0, 15, kMxSmooth)}
static const prm kMxRoute[EVKP_MX_ROUTES][7] = {MXR(0), MXR(1), MXR(2), MXR(3)};
static const char* const kMxRouteTitle[EVKP_MX_ROUTES] = {"Mod route 1", "Mod route 2", "Mod route 3", "Mod route 4"};
static const char* const kMxLaneTitle[2][2] = {{"Lane A", "Lane A steps"}, {"Lane B", "Lane B steps"}};
static const prm kMxLfo[] = {MX("LFO 1 rate", 18, 0, 4, F_LIST, 0, EVKP_MX_DIVS - 1, kMxDiv), MX("LFO 1 shape", 18, 4, 3, F_LIST, 0, 5, kMxShape),
    MX("LFO 2 rate", 19, 0, 4, F_LIST, 0, EVKP_MX_DIVS - 1, kMxDiv), MX("LFO 2 shape", 19, 4, 3, F_LIST, 0, 5, kMxShape),
    MX("LFO 1 restart", 18, 7, 1, F_LIST, 0, 1, kOffOn), MX("LFO 2 restart", 19, 7, 1, F_LIST, 0, 1, kOffOn)};
#define MXS(n, o) {"Step " #n, S_MTX, E_S8, F_SGN, 0, 0, 1, (o) + 1 + (n), -100, 100, 0}
#define MXL(o) {{"Length", S_MTX, E_M1, F_NUM, 0, 4, 1, o, 1, 16, 0}, MX("Rate", (o) + 1, 0, 0, F_LIST, 0, EVKP_MX_DIVS - 1, kMxDiv), MX("Glide", o, 7, 1, F_LIST, 0, 1, kOffOn), \
    MXS(1, o), MXS(2, o), MXS(3, o), MXS(4, o), MXS(5, o), MXS(6, o), MXS(7, o), MXS(8, o), MXS(9, o), MXS(10, o), MXS(11, o), \
    MXS(12, o), MXS(13, o), MXS(14, o), MXS(15, o), MXS(16, o)}
static const prm kMxLane[2][19] = {MXL(20), MXL(38)};
/* (0.9.13: the ARP and SEQ pages gone; 0.9.24: the step sequencer itself, the songs being the page's; the settings'
   bytes for them stay, unused, so an older backup still restores) */
/* multi mode: a part (58 + 7p of the multi's record) */
static const prm kPart[] = {{"Part", S_SPEC, E_RAW, F_NUM, 0, 0, 1, SP_PART, 1, 16, 0}, {"Voice", S_SPEC, E_RAW, F_NUM, 0, 0, 1, SP_MVOICE, -1, 63, 0},
    P("Volume", 3, E_RAW, F_NUM, 0, 127), P("Pan", 6, E_RAW, F_MPAN, 0, 63), P("Tune", 4, E_B64, F_SGN, -64, 63),
    P("Note shift", 5, E_B64, F_SGN, -64, 63), PB("Outputs", 0, 0, 2, kPartOut, 4)};
static const prm kMultiHome[] = {{"Part", S_SPEC, E_RAW, F_NUM, 0, 0, 1, SP_PART, 1, 16, 0}, {"Voice", S_SPEC, E_RAW, F_NUM, 0, 0, 1, SP_MVOICE, -1, 63, 0},
    P("Volume", 3, E_RAW, F_NUM, 0, 127), {"Master", S_SET, E_RAW, F_LEVEL127PCT, 0, 0, 2, 11, 0, 127, 0}};
/* SAVE */
static const prm kStore[] = {{"Store to", S_SPEC, E_RAW, F_NUM, 0, 0, 1, SP_SAVETO, 0, 63, 0}, {"Letter", S_SPEC, E_RAW, F_NUM, 0, 0, 1, SP_LETTER, 0, 9, 0},
    {"Character", S_SPEC, E_RAW, F_NUM, 0, 0, 1, SP_CHAR, 32, 126, 0}, {"Action", S_SPEC, E_RAW, F_LIST, 0, 0, 1, SP_SAVEACT, 0, 1, kSaveAct}};
/* the model engines (their twelve settings) */
#define M(l, o, f, lo, hi, st) {l, S_MODEL, E_RAW, f, 0, 0, st, o, lo, hi, 0}
#define ML(l, o, list, n) {l, S_MODEL, E_RAW, F_LIST, 0, 0, 1, o, 0, (n) - 1, list}
#define MB(l, o, sh, bits, f, lo, hi, list) {l, S_MODEL, E_RAW, f, sh, bits, 1, o, lo, hi, list}
static const prm kPreset[] = {{"Engine: preset", S_SPEC, E_RAW, F_NUM, 0, 0, 1, SP_MPRESET, 0, NMODELS - 1, 0}};
static const prm kPluck[] = {M("Brightness", 0, F_SHARE, 0, 255, 4), M("Damping", 1, F_SHARE, 0, 255, 4), M("Pick point", 2, F_SHARE, 0, 255, 4),
    {"Decay", S_MODEL, E_U16, F_MS, 0, 0, 1, 3, 20, 20000, 0}, M("Buzz", 5, F_SHARE, 0, 255, 4), M("Buzz from", 6, F_SHARE, 0, 255, 4)};
static const prm kOrgan[] = {MB("16'", 0, 0, 4, F_DRAWBAR, 0, 8, 0), MB("5 1/3'", 0, 4, 4, F_DRAWBAR, 0, 8, 0), MB("8'", 1, 0, 4, F_DRAWBAR, 0, 8, 0),
    MB("4'", 1, 4, 4, F_DRAWBAR, 0, 8, 0), MB("2 2/3'", 2, 0, 4, F_DRAWBAR, 0, 8, 0), MB("2'", 2, 4, 4, F_DRAWBAR, 0, 8, 0),
    MB("1 3/5'", 3, 0, 4, F_DRAWBAR, 0, 8, 0), MB("1 1/3'", 3, 4, 4, F_DRAWBAR, 0, 8, 0), MB("1'", 4, 0, 4, F_DRAWBAR, 0, 8, 0),
    MB("Percussion", 5, 0, 2, F_LIST, 0, 2, kPerc), MB("Perc decay", 5, 2, 1, F_LIST, 0, 1, kPercDecay),
    MB("Perc level", 5, 3, 1, F_LIST, 0, 1, kPercLevel), MB("Pipes", 5, 4, 1, F_LIST, 0, 1, kPipes), M("Key click", 6, F_SHARE, 0, 255, 4),
    M("Leakage", 7, F_SHARE, 0, 255, 4)};
static const prm kModal[] = {ML("Object", 0, kObjects, 8), M("Hardness", 1, F_SHARE, 0, 255, 4), M("Decay", 2, F_MS50, 1, 255, 1),
    M("High damping", 3, F_SHARE, 0, 255, 4), M("Stretch", 4, F_S128, 0, 255, 2), M("Strike point", 5, F_SHARE, 0, 255, 4),
    M("Strike noise", 6, F_SHARE, 0, 255, 4)};
static const prm kScan[] = {ML("Start shape", 0, kShapes, 6), M("Tension", 1, F_SHARE, 0, 255, 4), M("Centring", 2, F_SHARE, 0, 255, 4),
    M("Damping", 3, F_SHARE, 0, 255, 4), M("Hammer width", 4, F_SHARE, 0, 255, 4), ML("Scan path", 5, kPaths, 4), M("Motion", 6, F_SHARE, 0, 255, 4)};
static const prm kAnalog[] = {ML("Wave", 0, kVaWaves, 5), M("Width / spread", 1, F_SHARE, 0, 255, 4), M("PWM depth", 2, F_SHARE, 0, 255, 4),
    M("PWM rate", 3, F_SHARE, 0, 255, 4), M("Osc 2 level", 4, F_SHARE, 0, 255, 4), M("Osc 2 detune", 5, F_SHARE, 0, 255, 4),
    ML("Osc 2 interval", 6, kVaInterval, 5), M("Sync", 7, F_SHARE, 0, 255, 4), M("Sub osc", 8, F_SHARE, 0, 255, 4),
    M("Noise", 9, F_SHARE, 0, 255, 4), M("Drift", 10, F_SHARE, 0, 255, 4)};
static const prm kMorph[] = {ML("Wave A", 0, kCycles, 32), ML("Wave B", 1, kCycles, 32), M("Position", 2, F_SHARE, 0, 255, 4),
    M("Sweep", 3, F_S128, 0, 255, 4), M("Sweep time", 4, F_MS50, 1, 255, 1), M("LFO depth", 5, F_SHARE, 0, 255, 4),
    M("LFO rate", 6, F_SHARE, 0, 255, 4), M("Velocity", 7, F_SHARE, 0, 255, 4)};
static const prm kSynthDrum[] = {ML("Drum", 0, kDrumKinds, 8), M("Tune", 1, F_S128, 0, 255, 2), M("Decay", 2, F_SHARE, 0, 255, 4),
    M("Tone", 3, F_SHARE, 0, 255, 4), M("Snap", 4, F_SHARE, 0, 255, 4), M("Pitch sweep", 5, F_SHARE, 0, 255, 4),
    M("Key follow", 6, F_SHARE, 0, 255, 4), M("Noise", 7, F_SHARE, 0, 255, 4)};
static const prm kFormant[] = {M("Vowel", 0, F_VOWEL, 0, 255, 8), ML("Voice", 1, kFormantVoice, 4), M("Breath", 2, F_SHARE, 0, 255, 4),
    M("Width", 3, F_S128, 0, 255, 4), M("Formant shift", 4, F_S128, 0, 255, 4), M("Brightness", 5, F_SHARE, 0, 255, 4)};
#define N(a) (int)(sizeof(a) / sizeof((a)[0]))

/* ------------------------------------------------------------------ the voice in the edit buffer */
enum { FM_SZ = 313, WM_SZ = 99 };
static const char* layoutOf(const uint8_t* rec) { return rec[0] <= 9 ? kLayouts[rec[0]] : ""; }
static int elementCount(const uint8_t* rec) { int n = 0; const char* l = layoutOf(rec); while (l[n]) ++n; return n; }
static int isFm(const uint8_t* rec, int e) { const char* l = layoutOf(rec); return e >= 0 && e < elementCount(rec) && l[e] == 'F'; }
static int elementAt(const uint8_t* rec, int e)
{
    const char* l = layoutOf(rec); int at = 102;
    for (int i = 0; i < e && l[i]; ++i) at += l[i] == 'F' ? FM_SZ : WM_SZ;
    return at;
}
static int opAt(const uint8_t* rec, int e, int op) { return elementAt(rec, e) + 39 * (5 - op); }   /* op 0 = OP1 (stored last) */
static int isDrumSet(const uint8_t* rec) { return rec[0] == 10; }
static int validMode(int m) { return m >= 0 && m <= 10; }

void evkp_ui_widen(const uint8_t* r, uint32_t size, uint8_t out[1376])
{
    if (size >= 1376) { copy(out, r, 1376); return; }
    fill(out, 0, 1376);
    copy(out, r, 84);                          /* the header and two element switch blocks */
    for (int e = 2; e < 4; ++e) { uint8_t* w = out + 66 + 9 * e; w[0] = 127; w[2] = 64; w[3] = 0; w[4] = 127; w[5] = 1; w[6] = 127; w[7] = 32; w[8] = 6; }
    if (r[0] == 10) { copy(out + 84, r + 84, size > 84 ? (size < 720 ? size : 720) - 84 : 0); return; }   /* a drum set: keys straight on */
    copy(out + 102, r + 84, 720 - 84);
}
static const uint8_t* memRecord(const evkp_ui* ui, int mem, int k, uint32_t* size)
{
    const uint32_t img = ui->h.sizes[mem];
    if (!ui->h.images[mem] || !img) return 0;
    const uint32_t at = evkp_vf_record_offset(img, k), n = evkp_vf_record_size(img, k);
    if (at + n > img) return 0;
    *size = n;
    return ui->h.images[mem] + at;
}

/* ------------------------------------------------------------------ the screen's settings */
typedef struct { const prm* p; uint16_t at; uint8_t where; } item;   /* where (a record setting): 0 the voice, 1 the multi's effects, 2 the multi */
enum { W_VOICE, W_MFX, W_MULTI, W_GFX };   /* W_GFX: the global rack (the settings' globalFx, read as a voice's: from 11) */
static uint8_t curWhere;
typedef struct { const char* title; uint8_t first, n, curve; } pagedef;
static item items[192];
static pagedef pages[64];
static int nItems, nPages;
static int pageOf(const evkp_ui* ui) { return ui->page[(int)ui->mode]; }

static void section(const char* title, const prm* list, int n, int base, int curve)
{
    /* a section of the same title as the last carries straight on (the filters, an operator after its element's
       algorithm, a model's settings after its preset) */
    for (int i = 0; i < n && nItems < N(items); ++i) {
        const int cont = nPages && pages[nPages - 1].title == title && pages[nPages - 1].n < 4;
        if (!cont && nPages < N(pages)) { pages[nPages].title = title; pages[nPages].first = (uint8_t)nItems; pages[nPages].n = 0; pages[nPages].curve = (uint8_t)curve; ++nPages; }
        items[nItems].p = &list[i]; items[nItems].at = (uint16_t)(base + list[i].off); items[nItems].where = curWhere; ++nItems;
        ++pages[nPages - 1].n;
    }
}
static const char* const T_ALG = "1 Algorithm and inputs";
static const char* const T_FMFILT = "8 Filters";
static const char* const T_FILT = "Filters";
static const char* const T_PITCH = "Pitch";
static const char* const T_FLT1 = "Filter 1";
static const char* const T_FLT2 = "Filter 2";
static const char* const T_FLTC = "Resonance and sensitivity";
static const char* const T_MIXLEVEL = "Level";
static const char* const T_MIXDETUNE = "Detune";
static const char* const T_MIXSHIFT = "Note shift";
static const char* const T_MIXPAN = "Pan";
static const char* const T_MIXVOL = "Volume";
static int shownElement(const evkp_ui* ui) { const int n = elementCount(ui->rec); return n ? clampi(ui->el < 0 ? 0 : ui->el, 0, n - 1) : -1; }

/* the model engine an element plays (a model wave, or none): its type, and where its settings are now */
static const uint8_t* modelEntry(const evkp_ui* ui, int e)
{
    const uint8_t* s = ui->rec + elementAt(ui->rec, e);
    const int src = s[0], w = s[1];
    int number = src == 1 ? 113 + w : src == 3 ? 125 + clampi(w, 0, 31) : src == 4 ? 157 + clampi(w, 0, 98) : src == 2 ? -1 : clampi(w, 0, 111) + 1;
    if (number < 0) return 0;
    const uint8_t* entry = evkp_info_rom_entry(ui->h.rom, ui->h.romBytes, number);
    return entry && (entry[1] & 4) ? entry : 0;
}
static const uint8_t* tailOf(const evkp_ui* ui, int e) { return ui->rec + EVKP_MODEL_AT + 16 * e; }
static int modelType(const evkp_ui* ui, int e, const uint8_t** set)
{
    const uint8_t* entry = modelEntry(ui, e);
    if (!entry) return -1;
    const uint8_t* t = tailOf(ui, e);
    if (t[0] & 1) { *set = t + 2; return t[1]; }
    *set = entry + 7; return entry[6];
}

static void globalPages(void)
{
    curWhere = W_GFX;
    section("Global effects", kGfxMain, N(kGfxMain), 0, 0);
    section("Modulation", kGfxMod, N(kGfxMod), 0, 0);
    section("Reverb", kGfxRev, N(kGfxRev), 0, 0);
    section("Reverb 2 or delay", kGfxRev2, N(kGfxRev2), 0, 0);
    curWhere = W_VOICE;
}
static void build(const evkp_ui* ui)
{
    nItems = nPages = 0; curWhere = W_VOICE;
    const uint8_t* rec = ui->rec;
    const int mode = ui->mode;
    if (mode == EVKP_BTN_PLAY) {             /* (0.9.25) what the keys play: the kind, then its own settings */
        section("Play", kPlay, 4, 0, 0);
        switch (ui->set.arpMode) {
            case 1: section("Arpeggio", kPlayArp, 4, 0, 0); break;
            case 2: section("Turing machine", kPlayTuring, 5, 0, 0); break;
            case 3: section("Markov", kPlayMarkov, 5, 0, 0); break;
            case 4: section("Chords", kPlayChords, 3, 0, 0); break;
            default: break;
        }
        return;
    }
    if (mode == EVKP_BTN_GLO) { section("Keys", kGloKeys, 4, 0, 0); section("MIDI", kGloMidi, 4, 0, 0); section("Program change", kGloProg, 4, 0, 0); section("Effects", kGloFx, 3, 0, 0); section("USB and view", kGloAccess, 2, 0, 0); return; }
    if (mode == EVKP_BTN_SAVE) { section("Store", kStore, ui->multi ? 3 : 4, 0, 0); return; }
    if (ui->multi) {
        /* multi mode: the parts, the multi's effects; a voice's own pages wait for voice mode */
        const int pb = 58 + 7 * clampi(ui->part, 0, 15);
        if (mode == EVKP_BTN_HOME) { curWhere = W_MULTI; section("", kMultiHome, 3, pb, 0); curWhere = W_VOICE; section("", kMultiHome + 3, 1, 0, 0); return; }
        if (mode == EVKP_BTN_EDIT) { curWhere = W_MULTI; section("Multi parts", kPart, N(kPart), pb, 0); return; }
        if (mode == EVKP_BTN_MIX) {
            curWhere = W_MULTI;
            for (int p = 0; p < 16; ++p) section(T_MIXVOL, &kMixPartVol[p], 1, 58 + 7 * p, 0);
            for (int p = 0; p < 16; ++p) section(T_MIXPAN, &kMixPartPan[p], 1, 58 + 7 * p, 0);
            curWhere = W_VOICE;
            return;
        }
        if (mode == EVKP_BTN_FX) {
            if (ui->set.fxGlobal) { globalPages(); return; }
            section("Effects from", kGloFx + 1, 1, 0, 0);
            curWhere = W_MFX; section("Multi effects", kEffects, N(kEffects), 0, 0);
            return;
        }
        return;
    }
    if (mode == EVKP_BTN_HOME) { section("", kHome, 4, 0, 0); return; }
    if (mode == EVKP_BTN_EDIT) {
        if (ui->el < 0 || isDrumSet(rec) || !validMode(rec[0])) {
            section("Voice mode", kVoiceMode, 1, 0, 0);
            if (!validMode(rec[0])) return;
            section("Pitch and volume", kPitchVol, N(kPitchVol), 0, 0);
            section("Controllers", kControllers, N(kControllers), 0, 0);
            if (isDrumSet(rec)) section("Drum keys", kDrum, N(kDrum), 66 + 7 * clampi(ui->drumKey, 0, 60), 0);
            return;
        }
        const int e = shownElement(ui), s = elementAt(rec, e);
        section("Element", kSwitches, N(kSwitches), 66 + 9 * e, 0);
        if (isFm(rec, e)) {
            const int o = opAt(rec, e, ui->op), c = s + 234;
            section(T_ALG, kOpInputs, 1, c, 0);                 /* (the algorithm is the element's; the rest the operator's) */
            section(T_ALG, kOpInputs + 1, N(kOpInputs) - 1, o, 0);
            section("2 Oscillator", kOpOsc, N(kOpOsc), o, 0);
            section("3 Envelope", kOpEg, N(kOpEg), o, 1);
            section("4 Output level and scaling", kOpOut, N(kOpOut), o, 0);
            section("5 Sensitivity", kOpSens, N(kOpSens), o, 0);
            section("6 LFO", kFmLfo, N(kFmLfo), c - 1, 0);
            section("7 Pitch envelope", kFmPeg, N(kFmPeg), c, 0);
            section(T_FMFILT, kFilter, N(kFilter), s + 260, 0);
            section(T_FMFILT, kFilter, N(kFilter), s + 285, 0);
            section(T_FMFILT, kFilterCommon, N(kFilterCommon), s + 310, 0);
        } else {
            section("Source", kWmSource, N(kWmSource), s, 0);
            section("Character", kCharacter, N(kCharacter), EVKP_MODEL_AT + 16 * e, 0);
            const uint8_t* set;
            const int mt = modelType(ui, e, &set);
            if (mt >= 0 && mt < 8) {
                section(kModelTitle[mt], kPreset, 1, 0, 0);
                static const prm* const lists[8] = {kPluck, kOrgan, kModal, kScan, kFormant, kAnalog, kMorph, kSynthDrum};
                static const int counts[8] = {N(kPluck), N(kOrgan), N(kModal), N(kScan), N(kFormant), N(kAnalog), N(kMorph), N(kSynthDrum)};
                section(kModelTitle[mt], lists[mt], counts[mt], 0, 0);
            }
            section("Envelope", kWmEg, N(kWmEg), s, 0);
            section("Output level", kWmScaling, N(kWmScaling), s, 0);
            section("Sensitivity", kWmSens, N(kWmSens), s, 0);
            section("LFO", kWmLfo, N(kWmLfo), s, 0);
            section("Pitch envelope", kWmPeg, N(kWmPeg), s, 0);
            section(T_FILT, kFilter, N(kFilter), s + 26, 0);
            section(T_FILT, kFilter, N(kFilter), s + 51, 0);
            section(T_FILT, kFilterCommon, N(kFilterCommon), s + 76, 0);
        }
        return;
    }
    if (mode == EVKP_BTN_FX) {
        if (ui->set.fxGlobal) { globalPages(); return; }
        section("Effects from", kGloFx + 1, 1, 0, 0);
        section("Effects", kEffects, N(kEffects), 0, 0);
        return;
    }
    if (!validMode(rec[0])) return;
    const int e = shownElement(ui);
    if (mode == EVKP_BTN_SCL) {
        section("Tuning", kTuning, 4, 0, 0);
        section(T_PITCH, kPitchCom, 2, 0, 0);
        if (e >= 0) section(T_PITCH, kPitchEl, 2, 66 + 9 * e, 0);
        return;
    }
    if (mode == EVKP_BTN_MIX) {
        if (isDrumSet(rec)) return;
        const int n = elementCount(rec);
        for (int k = 0; k < n; ++k) section(T_MIXLEVEL, &kMixLevel[k], 1, 66 + 9 * k, 0);
        for (int k = 0; k < n; ++k) section(T_MIXDETUNE, &kMixDetune[k], 1, 66 + 9 * k, 0);
        for (int k = 0; k < n; ++k) section(T_MIXSHIFT, &kMixShift[k], 1, 66 + 9 * k, 0);
        for (int k = 0; k < n; ++k) section(T_MIXPAN, &kMixPan[k], 1, 66 + 9 * k, 0);
        return;
    }
    if (e < 0) return;                     /* a drum set: no envelopes, LFOs or filters of its own */
    const int s = elementAt(rec, e);
    if (mode == EVKP_BTN_ENV) {
        if (isFm(rec, e)) { section("Envelope", kOpEg, N(kOpEg), opAt(rec, e, ui->op), 1); section("Pitch envelope", kFmPeg, N(kFmPeg), s + 234, 0); }
        else { section("Envelope", kWmEg, N(kWmEg), s, 1); section("Pitch envelope", kWmPegEnv, N(kWmPegEnv), s, 0); }
        return;
    }
    if (mode == EVKP_BTN_LFO) {
        if (isFm(rec, e)) section("LFO", kFmLfo, N(kFmLfo), s + 233, 0);
        else section("LFO", kWmLfoB, N(kWmLfoB), s, 0);
        /* (0.9.27) the voice's mod matrix: LFO again for each section */
        if (evkp_mx_at(rec, 1376) >= 0) {
            for (int k = 0; k < EVKP_MX_ROUTES; ++k) section(kMxRouteTitle[k], kMxRoute[k], 7, 0, 0);
            section("Tempo LFOs", kMxLfo, N(kMxLfo), 0, 0);
            if (evkp_mx_len(rec, 1376) == EVKP_MX_LONG) for (int k = 0; k < 2; ++k) { section(kMxLaneTitle[k][0], kMxLane[k], 3, 0, 0); section(kMxLaneTitle[k][1], kMxLane[k] + 3, 16, 0, 0); }
        }
    }
    if (mode == EVKP_BTN_FLT) {             /* (0.9.13) the element's two filters, then their resonance and sensitivity */
        const int f0 = isFm(rec, e) ? s + 260 : s + 26;
        section(T_FLT1, kFilter, N(kFilter), f0, 0);
        section(T_FLT2, kFilter, N(kFilter), f0 + 25, 0);
        section(T_FLTC, kFilterCommon, N(kFilterCommon), f0 + 50, 0);
    }
}

/* ------------------------------------------------------------------ reading and writing a setting */
static int fxInfo(int at, int* rev, int* type, int* i)
{
    if (at >= 15 && at <= 18) { *rev = 0; *type = 12; *i = at - 15; return 1; }
    if (at >= 22 && at <= 25) { *rev = 0; *type = 19; *i = at - 22; return 1; }
    if (at >= 29 && at <= 31) { *rev = 1; *type = 26; *i = at - 29; return 1; }
    if (at >= 35 && at <= 37) { *rev = 1; *type = 32; *i = at - 35; return 1; }
    return 0;
}
/* the effect parameters' kinds (Evenkeel's tables, as evkp_fx.c has them) and names */
enum { K_NONE, K_MODFREQ, K_PCT100, K_MODDELAY, K_PCT99, K_PHASE, K_REVTIME, K_LPF, K_HPF, K_INITDELAY, K_DELAY300,
       K_DELAY152, K_DELAY50, K_ROOMSIZE, K_DIRECTION, K_GAINDB, K_BRILLIANCE, K_HIGHCTL };
static const uint8_t kModKinds[5][4] = {{0}, {K_MODFREQ, K_PCT100, K_PCT100, 0}, {K_MODFREQ, K_PCT100, K_MODDELAY, K_PCT99}, {K_MODFREQ, K_PCT100, 0, 0},
                                        {K_MODFREQ, K_PCT100, K_PHASE, 0}};
static const char* const kModNames[5][4] = {{0}, {"Mod frequency", "Pitch mod depth", "Amp mod depth", 0}, {"Mod frequency", "Mod depth", "Mod delay", "Feedback"},
                                            {"Mod frequency", "Mod depth", 0, 0}, {"Mod frequency", "Mod depth", "Phase", 0}};
#define REVERB_ {K_REVTIME, K_LPF, K_INITDELAY}
#define ER_ {K_ROOMSIZE, K_LPF, K_INITDELAY}
#define FBER_ {K_ROOMSIZE, K_LPF, K_PCT99}
static const uint8_t kRevKinds[41][3] = {
    {0}, REVERB_, REVERB_, REVERB_, REVERB_, REVERB_, REVERB_, REVERB_, REVERB_,
    {K_DELAY300, K_DELAY300, K_PCT99}, {K_DELAY300, K_DELAY300, K_PCT99}, {K_DELAY152, K_DELAY152, K_PCT99},
    {K_DELAY50, K_HPF, K_LPF}, {K_DELAY50, K_DELAY50, K_LPF}, {K_DELAY152, K_DELAY152, K_PCT99},
    {K_ROOMSIZE, K_PCT99, K_DIRECTION}, ER_, ER_, ER_, FBER_, FBER_, FBER_,
    {K_REVTIME, K_DELAY152, K_PCT99}, {K_REVTIME, K_DELAY152, K_DELAY152}, {K_REVTIME, K_DELAY152, K_PCT99},
    {K_GAINDB, K_GAINDB, K_GAINDB}, {K_BRILLIANCE, K_DELAY300, K_PCT99}, {K_BRILLIANCE, K_DELAY300, K_PCT99},
    {K_HPF, K_GAINDB, K_LPF}, {K_BRILLIANCE, K_DELAY300, K_PCT99}, {K_BRILLIANCE, K_DELAY300, K_PCT99},
    {K_REVTIME, K_PCT100, K_PCT100}, {K_DELAY300, K_PCT99, K_PCT100}, {K_DELAY300, K_PCT99, K_PCT100},
    {K_PCT100, K_HPF, K_LPF}, {K_DELAY152, K_DELAY152, K_PCT99}, {K_BRILLIANCE, K_BRILLIANCE, K_GAINDB},
    {K_PCT100, K_PCT100, K_LPF}, {K_REVTIME, K_REVTIME, K_HIGHCTL}, {K_DELAY152, K_PCT99, K_REVTIME},
    {K_REVTIME, K_DELAY152, K_PCT99}};
static const char* revName(int t, int i)
{
    const int k = kRevKinds[t][i];
    switch (t) {
        case 9: return i == 0 ? "Delay time" : i == 1 ? "Feedback delay" : "Feedback";
        case 10: case 11: case 13: case 35: return i == 0 ? "Left delay" : i == 1 ? "Right delay" : k == K_LPF ? "LPF" : "Feedback";
        case 12: return i == 0 ? "Delay time" : i == 1 ? "HPF" : "LPF";
        case 14: return i == 0 ? "Pre-delay" : i == 1 ? "Delay time" : "Feedback";
        case 15: return i == 0 ? "Room size" : i == 1 ? "Feedback" : "Direction";
        case 23: return i == 0 ? "Reverb time" : i == 1 ? "Left delay" : "Right delay";
        case 25: return i == 0 ? "Low (800 Hz)" : i == 1 ? "Mid (1.26 kHz)" : "High (3 kHz)";
        case 28: return i == 0 ? "HPF" : i == 1 ? "Mid (1.26 kHz)" : "LPF";
        case 31: return i == 0 ? "Reverb time" : i == 1 ? "Distortion" : "Dist/rev balance";
        case 32: case 33: return i == 0 ? "Delay time" : i == 1 ? "Feedback" : "Distortion";
        case 34: return i == 0 ? "Distortion" : i == 1 ? "HPF" : "LPF";
        case 36: return i == 0 ? "Left brilliance" : i == 1 ? "Right brilliance" : "Mid (1.26 kHz)";
        case 37: return i == 0 ? "Left distortion" : i == 1 ? "Right distortion" : "LPF";
        case 38: return i == 0 ? "Left reverb time" : i == 1 ? "Right reverb time" : "High control";
        case 39: return i == 0 ? "Delay time" : i == 1 ? "Feedback" : "Reverb time";
        default: break;
    }
    switch (k) {
        case K_REVTIME: return "Reverb time"; case K_LPF: return "LPF"; case K_HPF: return "HPF"; case K_INITDELAY: return "Initial delay";
        case K_ROOMSIZE: return "Room size"; case K_PCT99: return "Feedback"; case K_BRILLIANCE: return "Brilliance";
        case K_DELAY300: case K_DELAY152: case K_DELAY50: return "Delay time"; default: return 0;
    }
}
static int fxKind(const uint8_t* rec, int at, const char** name)
{
    int rev, t, i;
    if (!fxInfo(at, &rev, &t, &i)) { *name = 0; return 0; }
    const int type = rec[t];
    if (rev) { const int ty = clampi(type, 0, 40); *name = i < 3 ? revName(ty, i) : 0; return i < 3 ? kRevKinds[ty][i] : 0; }
    const int ty = clampi(type, 0, 4); *name = kModNames[ty][i]; return kModKinds[ty][i];
}
static int fxMax(int k)
{
    switch (k) {
        case K_MODFREQ: return 99; case K_PCT100: return 100; case K_MODDELAY: return 74; case K_PCT99: return 99; case K_PHASE: return 16;
        case K_REVTIME: return 41; case K_LPF: return 14; case K_HPF: return 8; case K_INITDELAY: return 50; case K_DELAY300: return 75;
        case K_DELAY152: return 38; case K_DELAY50: return 100; case K_ROOMSIZE: return 27; case K_DIRECTION: return 1;
        case K_GAINDB: return 12; case K_BRILLIANCE: return 12; case K_HIGHCTL: return 9; default: return 0;
    }
}

/* where a model setting is read from now (the element's own, or its wave entry's) */
static int modelElement(const evkp_ui* ui) { return shownElement(ui); }
static const uint8_t* modelSet(const evkp_ui* ui) { const uint8_t* set = 0; const int e = modelElement(ui); if (e < 0 || modelType(ui, e, &set) < 0) return 0; return set; }
static void modelOwn(evkp_ui* ui)                /* the element takes its own copy of the settings, to change them */
{
    const int e = modelElement(ui);
    uint8_t* t = ui->rec + EVKP_MODEL_AT + 16 * e;
    if (t[0] & 1) return;
    const uint8_t* entry = modelEntry(ui, e);
    if (!entry) return;
    t[0] |= 1; t[1] = entry[6];
    copy(t + 2, entry + 7, 12);
}

/* the record a setting is in: the voice's, or the multi's (its effects read as a voice's: from byte 11) */
static uint8_t* baseOf(const evkp_ui* ui, const item* it)
{
    if (it->where == W_GFX) return (uint8_t*)ui->set.globalFx - 11;
    uint8_t* const r = (uint8_t*)(it->where == W_VOICE ? ui->rec : it->where == W_MFX ? ui->mrec + 9 : ui->mrec);
    return r;
}
static uint8_t* memOf(const evkp_ui* ui, const item* it)
{
    switch (it->p->src) {
        case S_REC: return baseOf(ui, it);
        case S_SET: return (uint8_t*)&ui->set;
        case S_MODEL: return (uint8_t*)modelSet(ui);
        case S_MTX: return evkp_mx_valid(ui->rec, 1376) ? ui->rec + evkp_mx_at(ui->rec, 1376) : (uint8_t*)(uintptr_t)evkp_mx_empty;   /* (read only, until turned) */
        default: return 0;
    }
}
static int rawGet(const evkp_ui* ui, const item* it)
{
    const prm* p = it->p;
    const uint8_t* mem = memOf(ui, it);
    if (!mem) return 0;
    if (p->enc == E_U16) return mem[it->at] | mem[it->at + 1] << 8;
    const int b = mem[it->at];
    return p->bits ? (b >> p->sh) & ((1 << p->bits) - 1) : b;
}
static int decode(const prm* p, int raw)
{
    switch (p->enc) {
        case E_B64: return raw - 64;
        case E_B128: return raw - 128;
        case E_SM3: return sm(raw, 3);
        case E_SM4: return sm(raw, 4);
        case E_INV63: return 63 - raw;
        case E_B31: return raw - 31;
        case E_S8: return (int8_t)raw;
        case E_M1: return raw + 1;
        default: return p->src == S_SET && p->lo < 0 ? (int8_t)raw : raw;
    }
}
static int encode(const prm* p, int v)
{
    switch (p->enc) {
        case E_B64: return v + 64;
        case E_B128: return v + 128;
        case E_SM3: return v < 0 ? 8 | -v : v;
        case E_SM4: return v < 0 ? 16 | -v : v;
        case E_INV63: return 63 - v;
        case E_B31: return v + 31;
        case E_M1: return v - 1;
        default: return v & (p->enc == E_U16 ? 0xffff : 0xff);
    }
}
static int itemRange(const evkp_ui* ui, const item* it, int* lo)
{
    const prm* p = it->p;
    *lo = p->lo;
    switch (p->fmt) {
        case F_WAVE: { const int src = baseOf(ui, it)[it->at - 1]; return src <= 1 ? 123 : src == 2 ? 0 : src == 4 ? NMODELS - 1 : 31; }
        case F_FXP: { const char* n; return fxMax(fxKind(baseOf(ui, it), it->at, &n)); }
        case F_COARSE: return (baseOf(ui, it)[it->at - 13] & 1) ? 4 : 31;
        default: break;
    }
    if (p->src == S_SPEC) switch (p->off) {
        case SP_SAVETO: return ui->multi ? 15 : 63;
        case SP_LETTER: return ui->multi ? 19 : 9;
        default: break;
    }
    return p->hi;
}
static int special(const evkp_ui* ui, int id)
{
    switch (id) {
        case SP_VMODE: return ui->pendingMode >= 0 ? ui->pendingMode : validMode(ui->rec[0]) ? ui->rec[0] : -1;
        case SP_SAVETO: return ui->saveTo;
        case SP_SAVEACT: return ui->saveEmpty;
        case SP_LETTER: return ui->saveCursor;
        case SP_CHAR: return (uint8_t)ui->saveName[clampi(ui->saveCursor, 0, 19)];
        case SP_DRUMKEY: return 36 + ui->drumKey;
        case SP_PART: return ui->part + 1;
        case SP_MVOICE: { const uint8_t* x = ui->mrec + 58 + 7 * ui->part; return (x[1] & 3) || x[2] > 63 ? -1 : x[2]; }
        case SP_MPRESET: {
            const uint8_t* set = modelSet(ui);
            for (int p = 0; p < NMODELS && set; ++p) {
                const uint8_t* e = evkp_info_rom_entry(ui->h.rom, ui->h.romBytes, 157 + p);
                int same = e != 0;
                for (int j = 0; j < 12 && same; ++j) same = e[7 + j] == set[j];
                if (same) return p;
            }
            return -1;
        }
        default: return 0;
    }
}
static int getValue(const evkp_ui* ui, const item* it)
{
    if (it->p->src == S_SPEC) return special(ui, it->p->off);
    if (it->p->fmt == F_WAVE && baseOf(ui, it)[it->at - 1] == 1) return 112 + clampi(baseOf(ui, it)[it->at], 0, 11);   /* a card wave: 113-124 */
    return decode(it->p, rawGet(ui, it));
}

static void changed(evkp_ui* ui, int full);
static void multiChanged(evkp_ui* ui, int full);
static void partChanged(evkp_ui* ui);
static void setPlayMode(evkp_ui* ui, int multi);
static void popup(evkp_ui* ui, const char* a, const char* b, uint32_t ms);
static void setSpecial(evkp_ui* ui, int id, int v)
{
    switch (id) {
        case SP_VMODE: ui->pendingMode = (int8_t)(v == ui->rec[0] ? -1 : v); break;
        case SP_SAVETO: ui->saveTo = (int8_t)v; break;
        case SP_SAVEACT: ui->saveEmpty = (int8_t)(v != 0); break;
        case SP_FORGET: if (v && ui->h.forget) { ui->h.forget(ui->h.user); popup(ui, "Markov", "what it learned, forgotten", 900); } break;
        case SP_LETTER: ui->saveCursor = (int8_t)v; break;
        case SP_CHAR: ui->saveName[clampi(ui->saveCursor, 0, 19)] = (char)v; break;
        case SP_PART: ui->part = (int8_t)(v - 1); partChanged(ui); break;
        case SP_MVOICE: { uint8_t* x = ui->mrec + 58 + 7 * ui->part; if (v < 0) x[1] = (uint8_t)((x[1] & ~3) | 1); else { x[1] &= (uint8_t)~3; x[2] = (uint8_t)v; }
                          ui->medited = 1; multiChanged(ui, 0); break; }
        case SP_DRUMKEY: ui->drumKey = (int8_t)(v - 36); break;
        case SP_MPRESET: {
            const uint8_t* e = evkp_info_rom_entry(ui->h.rom, ui->h.romBytes, 157 + v);
            if (!e) break;
            uint8_t* t = ui->rec + EVKP_MODEL_AT + 16 * modelElement(ui);
            t[0] |= 1; t[1] = e[6]; copy(t + 2, e + 7, 12);
            ui->edited = 1; changed(ui, 0);
            break;
        }
        default: break;
    }
}
/* move a setting by steps of the knob */
static void turn(evkp_ui* ui, const item* it, int steps)
{
    const prm* p = it->p;
    int lo, hi = itemRange(ui, it, &lo);
    int v = getValue(ui, it);
    if (p->src == S_SPEC && p->off == SP_MPRESET) { v = (v < 0 ? (steps > 0 ? -1 : NMODELS) : v) + steps; setSpecial(ui, SP_MPRESET, clampi(v, 0, NMODELS - 1)); return; }
    int step = p->step ? p->step : 1;
    if (p->fmt == F_MS) step = v < 200 ? 5 : v < 1000 ? 20 : v < 5000 ? 100 : 500;
    int nv = clampi(v < lo ? (steps > 0 ? lo : v) : v + steps * step, lo, hi);
    if (p->fmt == F_SHARE && steps && nv == v) nv = clampi(v + steps, lo, hi);
    if (nv == v) return;
    if (p->src == S_SPEC) { setSpecial(ui, p->off, nv); ui->dirty = 1; return; }
    if (p->src == S_REC && p->list == kWmSources) {
        /* the Source list without the card: Wave (0, or 1 for a card wave), FM element, Single cycle, Model engine */
        const int ord = v <= 1 ? 0 : v - 1, no = clampi(ord + (steps > 0 ? 1 : -1), 0, 3);
        if (no == ord) return;
        nv = no == 0 ? 0 : no + 1;
    }
    if (p->fmt == F_WAVE) {
        uint8_t* m = memOf(ui, it);
        if (m && m[it->at - 1] <= 1) {              /* waves 1-112 are source 0, 113-124 the card's (source 1) */
            m[it->at - 1] = (uint8_t)(nv >= 112); m[it->at] = (uint8_t)(nv >= 112 ? nv - 112 : nv);
            ui->edited = 1; changed(ui, 0); ui->dirty = 1;
            return;
        }
    }
    if (p->src == S_MODEL) modelOwn(ui);
    if (p->src == S_MTX && !evkp_mx_valid(ui->rec, 1376)) { if (evkp_mx_at(ui->rec, 1376) < 0) return; evkp_mx_init(ui->rec, 1376); }
    uint8_t* mem = p->src == S_MODEL ? ui->rec + EVKP_MODEL_AT + 16 * modelElement(ui) + 2 : memOf(ui, it);
    if (!mem) return;
    const int raw = encode(p, nv);
    if (p->enc == E_U16) { mem[it->at] = (uint8_t)raw; mem[it->at + 1] = (uint8_t)(raw >> 8); }
    else if (p->bits) { const int m = ((1 << p->bits) - 1) << p->sh; mem[it->at] = (uint8_t)((mem[it->at] & ~m) | ((raw << p->sh) & m)); }
    else mem[it->at] = (uint8_t)raw;
    if (p->src == S_MTX) evkp_mx_seal(ui->rec, 1376);
    if (p->src == S_SET && p->off == 29 && nv == 1) {
        /* the global rack, the first time: what's playing now, to start from */
        int empty = 1;
        for (int i = 0; i < 29; ++i) empty &= ui->set.globalFx[i] == 0;
        if (empty) { const uint8_t* own = ui->multi ? ui->mrec + 9 + 11 : ui->rec + 11; copy(ui->set.globalFx, own, 29); }
    }
    if (p->src == S_SET || it->where == W_GFX) {
        if (ui->h.settings) ui->h.settings(ui->h.user, &ui->set);
        ui->storedFlags |= 16;
        if (p == &kGloProg[3]) setPlayMode(ui, nv);
        if (p == &kPlay[0]) { build(ui); if (ui->page[(int)ui->mode] >= nPages) ui->page[(int)ui->mode] = 0; }   /* (another kind: its pages) */
    } else if (it->where != W_VOICE) { ui->medited = 1; multiChanged(ui, 0); }
    else {
        ui->edited = 1;
        /* the wave follows its source's range */
        if (p->src == S_REC && p->fmt == F_LIST && p->list == kWmSources) { int l2; const item w = {&kWmSource[1], (uint16_t)(it->at + 1), W_VOICE}; const int mx = itemRange(ui, &w, &l2); if (ui->rec[it->at + 1] > mx) ui->rec[it->at + 1] = (uint8_t)mx; }
        changed(ui, 0);
    }
    ui->dirty = 1;
}

/* ------------------------------------------------------------------ what a setting reads as */
static const char* labelOf(const evkp_ui* ui, const item* it)
{
    if (it->p->fmt == F_FXP) { const char* n; fxKind(baseOf(ui, it), it->at, &n); return n ? n : "(not used)"; }
    return it->p->label;
}
static void valueText(const evkp_ui* ui, const item* it, char* o)
{
    const prm* p = it->p;
    const int v = getValue(ui, it);
    *o = 0;
    if (p->src == S_SPEC) {
        switch (p->off) {
            case SP_SAVETO: if (ui->multi) {
                                  const uint8_t* r = ui->h.images[EVKP_MEM_INTERNAL] ? ui->h.images[EVKP_MEM_INTERNAL] + evkp_vf_multi_offset(v) : 0;
                                  o = put(o, "I M"); *o++ = (char)('0' + (v + 1) / 10); *o++ = (char)('0' + (v + 1) % 10); o = put(o, "  ");
                                  if (r && r[0] != 0xFF) { int len = 20; while (len > 0 && (r[len - 1] == ' ' || r[len - 1] == 0)) --len; for (int i = 0; i < len; ++i) *o++ = (char)(r[i] < 32 || r[i] > 126 ? '?' : r[i]); *o = 0; }
                                  else put(o, "(empty)");
                                  return;
                              }
                              { uint32_t n; const uint8_t* r = memRecord(ui, EVKP_MEM_INTERNAL, v, &n); o = put(o, "I "); o = putSlot(o, v); o = put(o, "  ");
                              if (r && validMode(r[0])) { int len = 10; while (len > 0 && (r[len] == ' ' || r[len] == 0)) --len; for (int i = 0; i < len; ++i) *o++ = (char)(r[1 + i] < 32 || r[1 + i] > 126 ? '?' : r[1 + i]); *o = 0; }
                              else put(o, "(empty)");
                              return; }
            case SP_LETTER: putd(o, v + 1); return;
            case SP_CHAR: if (v == ' ') put(o, "space"); else { o[0] = (char)v; o[1] = 0; } return;
            case SP_DRUMKEY: putNote(o, v); return;
            case SP_PART: putd(o, v); return;
            case SP_MVOICE: {
                if (v < 0) { put(o, "Off"); return; }
                uint32_t n; const uint8_t* r = memRecord(ui, ui->mmem, v, &n);
                o = putSlot(o, v); o = put(o, " ");
                if (r && validMode(r[0])) { int len = 10; while (len > 0 && (r[len] == ' ' || r[len] == 0)) --len; for (int i = 0; i < len; ++i) *o++ = (char)(r[1 + i] < 32 || r[1 + i] > 126 ? '?' : r[1 + i]); *o = 0; }
                else put(o, "(empty)");
                return;
            }
            case SP_MPRESET: put(o, v < 0 ? "Edited" : kModels[clampi(v, 0, NMODELS - 1)]); return;
            case SP_VMODE: put(o, v < 0 ? "(empty)" : kVoiceModes[clampi(v, 0, 10)]); return;
            default: return;
        }
    }
    switch (p->fmt) {
        case F_NUM: putd(o, v); return;
        case F_SGN: puts_(o, v); return;
        case F_NOTE: putNote(o, v); return;
        case F_LIST: {
            const char* const* l = p->list;
            if (!l && p->off == 15) l = kRangeWm;
            int lo, hi = itemRange(ui, it, &lo);
            put(o, l ? l[clampi(v, lo, hi) - lo] : ""); return;
        }
        case F_PCT: o = putd(o, v); put(o, "%"); return;
        case F_SHARE: o = putd(o, (v * 100 + 127) / 255); put(o, "%"); return;
        case F_LEVEL127PCT: o = putd(o, (v * 100 + 63) / 127); put(o, "%"); return;
        case F_CC:
            switch (v) {
                case 0: put(o, "CC 0 (unused)"); return; case 1: put(o, "Mod wheel (CC 1)"); return; case 2: put(o, "Breath (CC 2)"); return;
                case 4: put(o, "Foot controller (CC 4)"); return; case 7: put(o, "Volume (CC 7)"); return; case 10: put(o, "Pan (CC 10)"); return;
                case 11: put(o, "Expression (CC 11)"); return; case 13: put(o, "Mod wheel 2 (CC 13)"); return;
                case 64: put(o, "Sustain (CC 64)"); return; case 65: put(o, "Foot switch (CC 65)"); return; case 120: put(o, "Aftertouch"); return;
                default: o = put(o, "CC "); putd(o, v); return;
            }
        case F_CCNUM: o = put(o, "CC "); putd(o, v); return;
        case F_MICRO: if (v < 2) { o = put(o, "I"); o = putd(o, v + 1); put(o, " (unnamed)"); } else { o = put(o, "P"); o = putd(o, v - 1); o = put(o, " "); put(o, kTunings[v - 2]); } return;
        case F_PAN: if (v < 32) { o = put(o, "I"); o = putd(o, v + 1); put(o, " (unnamed)"); } else { o = put(o, "P"); o = putd(o, v - 31); o = put(o, " "); put(o, kPans[v - 32]); } return;
        case F_WAVE: {
            const int src = baseOf(ui, it)[it->at - 1];
            if (src == 2) { put(o, "-"); return; }
            char nb[EVKP_WAVE_NAME + 1];
            const char* name = src <= 1 ? waveName(ui, v, nb) : src == 3 ? kCycles[clampi(v, 0, 31)] : kModels[clampi(v, 0, NMODELS - 1)];
            o = putd(o, v + 1); o = put(o, " "); put(o, name); return;
        }
        case F_LFOHZ: { const float hz = evkp_info_lfo_hz(v); o = putf(o, hz, hz < 0.995f ? 2 : 1); put(o, " Hz"); return; }
        case F_SUBHZ: { const float hz = evkp_info_sublfo_hz(v); if (hz < 0.995f) { o = putd(o, (int)(1.f / (hz > 0.001f ? hz : 0.001f) + 0.5f)); put(o, " s per cycle"); } else { o = putf(o, hz, 1); put(o, " Hz"); } return; }
        case F_LFODELAY: if (v == 0) put(o, "none"); else { o = putf(o, evkp_info_lfo_delay(v), 2); put(o, " s"); } return;
        case F_SUBTIME: if (v == 0) put(o, "none"); else { o = putf(o, evkp_info_sub_time(v), 2); put(o, " s"); } return;
        case F_DEG: o = putd(o, (v * 360 + 64) / 128); put(o, " deg"); return;
        case F_CUTOFF: { const int type = baseOf(ui, it)[it->at - 1]; if (type == 0) put(o, "-"); else putHz(o, evkp_info_cutoff(v, type == 2)); return; }
        case F_ALG: putd(o, v + 1); return;
        case F_CH: o = put(o, "Ch "); putd(o, v + 1); return;
        case F_OMNI: if (v == 0) put(o, "Omni"); else { o = put(o, "Ch "); putd(o, v); } return;
        case F_DRIVE: if (v == 0) put(o, "Off"); else putd(o, v); return;
        case F_FIXVEL: if (v == 0) put(o, "Off"); else putd(o, v); return;
        case F_PLUS1: putd(o, v + 1); return;
        case F_BPM: o = putd(o, v); put(o, " bpm"); return;
        case F_MS: if (v < 1000) { o = putd(o, v); put(o, " ms"); } else { o = putf(o, (float)v / 1000.f, v < 10000 ? 2 : 1); put(o, " s"); } return;
        case F_MS50: { const int ms = v * 50; if (ms < 1000) { o = putd(o, ms); put(o, " ms"); } else { o = putf(o, (float)ms / 1000.f, 2); put(o, " s"); } return; }
        case F_S128: puts_(o, v - 128); return;
        case F_DRAWBAR: putd(o, v); return;
        case F_MPAN: if (v == 0) put(o, "Voice's own"); else puts_(o, v - 32); return;
        case F_VOWEL: {
            static const char vw[5] = {'a', 'e', 'i', 'o', 'u'};
            const int i = v * 4 / 255, f = v * 4 - i * 255;
            if (f < 32 || i >= 4) { o[0] = vw[clampi(i, 0, 4)]; o[1] = 0; }
            else if (f > 223) { o[0] = vw[i + 1]; o[1] = 0; }
            else { o[0] = vw[i]; o[1] = '-'; o[2] = vw[i + 1]; o[3] = ' '; putd(o + 4, f * 100 / 255); put(o + 4 + (f * 100 / 255 >= 10 ? 2 : 1), "%"); }
            return;
        }
        case F_OP_WAVE: o = put(o, "Wave "); putd(o, v + 1); return;
        case F_DELAY: if (v == 0) put(o, "none"); else putd(o, v); return;
        case F_COARSE: {
            if (baseOf(ui, it)[it->at - 13] & 1) { put(o, kFixedBase[clampi(v, 0, 4)]); return; }
            if (v == 0) put(o, "x0.5"); else { o = put(o, "x"); putd(o, v); }
            return;
        }
        case F_FINE: {
            const int fixed = baseOf(ui, it)[it->at - 14] & 1, c = baseOf(ui, it)[it->at - 1];
            if (fixed) {
                static const float base[5] = {0, 1, 10, 100, 1000};
                /* 10^(v/100) */
                float m = 1.f; for (int i = 0; i < v; ++i) m *= 1.023293f;
                putHz(o, base[clampi(c, 0, 4)] * m);
            } else { o = put(o, "x"); putf(o, (c == 0 ? 0.5f : (float)c) * (1.f + (float)v / 100.f), 2); }
            return;
        }
        case F_FXP: {
            const char* n; const int k = fxKind(baseOf(ui, it), it->at, &n);
            switch (k) {
                case K_NONE: put(o, "-"); return;
                case K_MODFREQ: { float f = 0.2f + 0.2f * (float)v; if (f > 20.f) f = 20.f; o = putf(o, f, 1); put(o, " Hz"); return; }
                case K_PCT100: case K_PCT99: o = putd(o, v); put(o, "%"); return;
                case K_MODDELAY: { float f = 0.2f + 0.2f * (float)v; if (f > 15.f) f = 15.f; o = putf(o, f, 1); put(o, " ms"); return; }
                case K_PHASE: puts_(o, clampi(v, 0, 16) - 8); return;
                case K_REVTIME: { const float t = v <= 27 ? 0.3f + 0.1f * (float)v : v <= 30 ? 3.f + (float)(v - 27) / 3.f : 4.f + 0.209f * (float)(v - 30);
                                  o = putf(o, t > 6.3f ? 6.3f : t, 1); put(o, " s"); return; }
                case K_LPF: { if (v >= 14) { put(o, "Thru"); return; } float f = 1250.f; for (int i = 0; i < v; ++i) f *= 1.190050f; putHz(o, f); return; }
                case K_HPF: { if (v <= 0) { put(o, "Thru"); return; } float f = 160.f; for (int i = 1; i < (v < 8 ? v : 8); ++i) f *= 1.299586f; putHz(o, f); return; }
                case K_INITDELAY: o = putd(o, v < 1 ? 0 : v); put(o, " ms"); return;
                case K_DELAY300: case K_DELAY152: o = putd(o, 4 * v); put(o, " ms"); return;
                case K_DELAY50: o = putf(o, 0.5f * (float)v, 1); put(o, " ms"); return;
                case K_ROOMSIZE: { float f = 0.5f + 0.1f * (float)v; putf(o, f > 3.2f ? 3.2f : f, 1); return; }
                case K_DIRECTION: put(o, v ? "R>L" : "L>R"); return;
                case K_GAINDB: o = puts_(o, (clampi(v, 0, 12) - 6) * 2); put(o, " dB"); return;
                case K_BRILLIANCE: putd(o, v); return;
                case K_HIGHCTL: { float f = 0.1f + 0.1f * (float)v; putf(o, f > 1.f ? 1.f : f, 1); return; }
                default: putd(o, v); return;
            }
        }
        default: putd(o, v); return;
    }
}

/* ------------------------------------------------------------------ drawing (into fb, rows y0..y1) */
static evkp_ui* D;
static uint16_t px565(uint32_t c) { return RGB(c); }
static void rect(int x, int y, int w, int h, uint32_t c)
{
    const uint16_t v = px565(c);
    int y0 = y < D->y0 ? D->y0 : y, y1 = y + h > D->y1 ? D->y1 : y + h;
    int x0 = x < 0 ? 0 : x, x1 = x + w > EVKP_UI_W ? EVKP_UI_W : x + w;
    for (int yy = y0; yy < y1; ++yy) { uint16_t* row = D->fb + (yy - D->y0) * EVKP_UI_W; for (int xx = x0; xx < x1; ++xx) row[xx] = v; }
}
static int isqrt(int v) { int r = 0; while ((r + 1) * (r + 1) <= v) ++r; return r; }
static void rrect(int x, int y, int w, int h, int r, uint32_t c)
{
    for (int dy = 0; dy < h; ++dy) {
        int in = 0;
        const int d = dy < r ? r - dy : dy >= h - r ? dy - (h - r) + 1 : 0;
        if (d) { const int t = 2 * d - 1; in = r - isqrt((4 * r * r - t * t) / 4); }
        rect(x + in, y + dy, w - 2 * in, 1, c);
    }
}
static void blend(int x, int y, uint32_t c, int a)   /* a 0..15 */
{
    if (x < 0 || x >= EVKP_UI_W || y < D->y0 || y >= D->y1 || a <= 0) return;
    uint16_t* p = D->fb + (y - D->y0) * EVKP_UI_W + x;
    if (a >= 15) { *p = px565(c); return; }
    const int r0 = (*p >> 11) & 31, g0 = (*p >> 5) & 63, b0 = *p & 31;
    const int r1 = (int)((c >> 19) & 31), g1 = (int)((c >> 10) & 63), b1 = (int)((c >> 3) & 31);
    *p = (uint16_t)(((r0 + (r1 - r0) * a / 15) << 11) | ((g0 + (g1 - g0) * a / 15) << 5) | (b0 + (b1 - b0) * a / 15));
}
static int textWidth(const evkp_font* f, const char* s) { int w = 0; while (*s) { const int c = (uint8_t)*s++; if (c >= 32 && c < 127) w += f->glyphs[c - 32].adv; } return w; }
/* text from x on the baseline y, cut at x = clip */
static int text(const evkp_font* f, int x, int y, const char* s, uint32_t c, int clip)
{
    while (*s) {
        const int ch = (uint8_t)*s++;
        if (ch < 32 || ch >= 127) continue;
        const evkp_glyph* g = &f->glyphs[ch - 32];
        if (y + g->yoff < D->y1 && y + g->yoff + g->h > D->y0)
            for (int j = 0; j < g->h; ++j)
                for (int i = 0; i < g->w; ++i) {
                    const int X = x + g->xoff + i;
                    if (X >= clip) break;
                    const int idx = j * g->w + i;
                    const int a = (f->data[g->off + idx / 2] >> ((idx & 1) * 4)) & 15;
                    blend(X, y + g->yoff + j, c, a);
                }
        x += g->adv;
        if (x >= clip) break;
    }
    return x;
}
static void textC(const evkp_font* f, int cx, int y, const char* s, uint32_t c) { text(f, cx - textWidth(f, s) / 2, y, s, c, EVKP_UI_W); }
static void textR(const evkp_font* f, int rx, int y, const char* s, uint32_t c) { text(f, rx - textWidth(f, s), y, s, c, EVKP_UI_W); }
static void diamond(int cx, int cy, uint32_t c) { for (int d = -2; d <= 2; ++d) { const int w = 2 - (d < 0 ? -d : d); rect(cx - w, cy + d, 2 * w + 1, 1, c); } }
static void line(int x0, int y0, int x1, int y1, uint32_t c)
{
    if (x1 < x0) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    int py = y0;
    for (int x = x0; x <= x1; ++x) {
        const int y = x1 == x0 ? y1 : y0 + (y1 - y0) * (x - x0) / (x1 - x0);
        const int a = py < y ? py : y, b = py < y ? y : py;
        rect(x, a, 1, b - a + 1, c); rect(x, a + 1, 1, b - a + 1, c);
        py = y;
    }
}

/* a card: its colour square, label, value and bar */
static void card(const evkp_ui* ui, const item* it, int x, int y, int w, int h, int k, int barY)
{
    char v[48];
    rrect(x, y, w, h, 4, C_CARD);
    rect(x + 8, y + 9, 6, 6, kKnob[k]);
    text(&font_label, x + 20, y + 15, labelOf(ui, it), C_LABEL, x + w - 4);
    valueText(ui, it, v);
    if (textWidth(&font_value, v) <= w - 14) text(&font_value, x + 8, y + 37, v, C_TEXT, x + w - 4);
    else text(&font_label, x + 8, y + 36, v, C_TEXT, x + w - 4);
    /* the bar */
    const int bx = x + 8, bw = w - 16, by = y + barY;
    rect(bx, by, bw, 3, C_LINE);
    int lo, hi = itemRange(ui, it, &lo);
    int val = getValue(ui, it);
    if (it->p->fmt == F_S128) { val -= 128; lo = -128; hi = 127; }
    if (it->p->src == S_SPEC && it->p->off == SP_MPRESET) { lo = 0; hi = NMODELS - 1; if (val < 0) val = 0; }
    if (hi <= lo) { rect(bx, by, 1, 3, kKnob[k]); return; }
    if (lo < 0 && hi > 0) {
        const int c = bx + bw / 2, half = bw / 2;
        const int pos = c + (val >= 0 ? val * half / hi : -(val * half / lo));
        const int a = pos < c ? pos : c, b = pos < c ? c : pos;
        rect(a, by, b - a < 1 ? 1 : b - a, 3, kKnob[k]);
    } else {
        int fw = (int)(((long)(val - lo) * bw + (hi - lo) / 2) / (hi - lo));
        rect(bx, by, fw < 1 ? 1 : fw > bw ? bw : fw, 3, kKnob[k]);
    }
}
static void emptySlot(int x, int y) { rect(x + 6, y + 37, 3, 2, C_LINE); }

/* the amplitude envelope, drawn under its cards */
static void curve(const evkp_ui* ui)
{
    const uint32_t col = kModeColour[(int)ui->mode];
    const int e = shownElement(ui);
    if (e < 0) return;
    const uint8_t* r = ui->rec;
    int lv[8], rt[8], n = 0;
    if (isFm(r, e)) {
        const uint8_t* o = r + opAt(r, e, ui->op);
        lv[n] = o[14]; rt[n++] = 0;
        for (int i = 0; i < 4; ++i) { lv[n] = o[6 + i]; rt[n++] = o[i]; }
        lv[n] = o[10]; rt[n++] = o[4]; lv[n] = o[11]; rt[n++] = o[5];
    } else {
        const uint8_t* s = r + elementAt(r, e);
        const int hold = s[79] & 1;
        lv[n] = hold ? 63 : 0; rt[n++] = 0;
        lv[n] = 63; rt[n++] = hold ? 63 : s[80];
        lv[n] = s[85]; rt[n++] = s[81]; lv[n] = s[86]; rt[n++] = s[82]; lv[n] = 0; rt[n++] = s[83];
        lv[n] = 0; rt[n++] = s[84];
    }
    /* segment widths: longer for slower rates; the sustain a fixed stretch before the release */
    int wsum = 0, wd[8];
    for (int i = 1; i < n; ++i) { wd[i] = 2 + (63 - clampi(rt[i], 0, 63)) * (63 - clampi(rt[i], 0, 63)) / 160; wsum += wd[i]; }
    const int rel = isFm(r, e) ? n - 2 : n - 1, sus = 24, x0 = 14, width = 212, yb = 204, hh = 22;
    const float scale = wsum + sus > width ? (float)(width - sus) / (float)wsum : 1.f;
    rect(4, yb, 232, 1, C_LINE);
    int x = x0, y = yb - lv[0] * hh / 63;
    for (int i = 1; i < n; ++i) {
        if (i == rel) { const int ny = y; line(x, y, x + sus, ny, col); x += sus; }
        const int nx = x + (int)((float)wd[i] * scale), ny = yb - lv[i] * hh / 63;
        line(x, y, nx, ny, col);
        x = nx; y = ny;
    }
}

static void header(const evkp_ui* ui)
{
    char t[48], *o = t;
    const uint32_t col = kModeColour[(int)ui->mode];
    const char* name = kModeName[(int)ui->mode];
    const int cw = textWidth(&font_head, name) + 10;
    rrect(6, 5, cw, 17, 3, col);
    text(&font_head, 11, 17, name, C_BG, EVKP_UI_W);
    const int m = ui->mode;
    if (ui->multi) {
        o = put(o, ui->mmem == EVKP_MEM_P1 ? "P1 M" : ui->mmem == EVKP_MEM_P2 ? "P2 M" : "I M");
        *o++ = (char)('0' + (ui->mk + 1) / 10); *o++ = (char)('0' + (ui->mk + 1) % 10); *o = 0;
        o = put(o, "  PT"); o = putd(o, ui->part + 1);
        if (ui->medited) o = put(o, " *");
    } else {
    o = put(o, ui->mem == EVKP_MEM_P1 ? "P1 " : ui->mem == EVKP_MEM_P2 ? "P2 " : "I ");
    o = putSlot(o, ui->k);
    if ((m == EVKP_BTN_EDIT && ui->el >= 0) || m == EVKP_BTN_ENV || m == EVKP_BTN_LFO || m == EVKP_BTN_SCL || m == EVKP_BTN_FLT || m == EVKP_BTN_REC) {
        const int e = shownElement(ui);
        if (e >= 0 && !isDrumSet(ui->rec)) {
            o = put(o, "  E"); o = putd(o, e + 1);
            if (isFm(ui->rec, e) && (m == EVKP_BTN_EDIT || m == EVKP_BTN_ENV)) { o = put(o, " OP"); o = putd(o, ui->op + 1); }
        }
    }
    if (ui->edited) o = put(o, " *");
    }
    const int bat = ui->battery >= 0, right = bat ? 206 : 230;
    text(&font_head, 6 + cw + 9, 17, t, C_TEXT, (ui->set.arpLatch ? right - 34 : right) - 2);
    if (ui->set.arpLatch) {                  /* (0.9.25) PLAY on: which kind */
        static const char* const tag[5] = {"HOLD", "ARP", "TURING", "MARKOV", "CHORDS"};
        textR(&font_label, right, 17, tag[clampi(ui->set.arpMode, 0, 4)], kKnob[1]);
    }
    if (bat) {                                                                 /* (0.9.17) the battery (101: on USB power) */
        rect(212, 8, 20, 11, C_LABEL); rect(213, 9, 18, 9, C_BG); rect(232, 11, 2, 5, C_LABEL);
        if (ui->battery > 100) {                                               /* a bolt: on USB power */
            const uint32_t c = kKnob[3];
            line(225, 10, 220, 14, c); line(226, 10, 221, 14, c); rect(220, 14, 7, 1, c); line(226, 14, 221, 18, c); line(225, 14, 220, 18, c);
        } else {
            const int p = clampi(ui->battery, 0, 100), fillw = (14 * p + 50) / 100;
            const uint32_t c = p > 34 ? kKnob[2] : p > 10 ? kKnob[1] : kKnob[0];
            if (fillw > 0) rect(214, 10, fillw, 7, c);
        }
    }
    rect(0, 26, EVKP_UI_W, 1, C_LINE);
}

static void footer(const evkp_ui* ui, int page)
{
    const int m = ui->mode;
    rect(0, 210, EVKP_UI_W, 1, C_LINE);
    rect(0, 211, EVKP_UI_W, 29, C_BG);
    const int n = ui->multi ? 0 : elementCount(ui->rec);
    if ((m == EVKP_BTN_EDIT || m == EVKP_BTN_ENV || m == EVKP_BTN_LFO || m == EVKP_BTN_SCL || m == EVKP_BTN_FLT) && n && !isDrumSet(ui->rec)) {
        const int sel = m == EVKP_BTN_EDIT ? ui->el : shownElement(ui);
        for (int i = -1; i < n; ++i) {
            const int x = 8 + 19 * (i + 1);
            const int on = i == sel;
            rrect(x, 217, 16, 17, 3, on ? kModeColour[EVKP_BTN_EDIT] : C_CARD);
            char s[2] = {(char)(i < 0 ? 'C' : '1' + i), 0};
            textC(&font_head, x + 8, 230, s, on ? C_BG : (i >= 0 && !isFm(ui->rec, i)) ? C_WM : C_DIMTEXT);
        }
        const int e = sel < 0 ? -1 : sel;
        if (e >= 0 && isFm(ui->rec, e) && (m == EVKP_BTN_EDIT || m == EVKP_BTN_ENV)) {   /* (the operators: only where they matter) */
            for (int i = 0; i < 6; ++i) {
                const int x = 71 + 16 * i, on = i == ui->op;
                rrect(x, 218, 14, 14, 7, on ? 0xf88c58 : C_CARD);
                char s[2] = {(char)('1' + i), 0};
                textC(&font_tiny, x + 7, 229, s, on ? C_BG : C_LABEL);
            }
        }
    }
    if (ui->multi && (m == EVKP_BTN_EDIT || m == EVKP_BTN_FX || m == EVKP_BTN_HOME)) {
        char t[12], *o = put(t, "Part "); putd(o, ui->part + 1);
        text(&font_label, 11, 229, t, kModeColour[EVKP_BTN_EDIT], 120);
    }
    if (nPages > 1 && nPages <= 12) {
        const int stepx = nPages > 6 && n && !isDrumSet(ui->rec) && isFm(ui->rec, shownElement(ui)) ? 10 : 11;
        for (int i = 0; i < nPages; ++i) diamond(229 - stepx * (nPages - 1 - i), 225, i == page ? kModeColour[m] : C_DOT);
    }
}

static void popupBox(const evkp_ui* ui)
{
    rrect(20, 82, 200, 72, 6, C_POP);
    rrect(20, 82, 200, 3, 1, kModeColour[(int)ui->mode]);
    textC(&font_title, 120, 114, ui->popup[0], C_TEXT);
    textC(&font_label, 120, 138, ui->popup[1], C_LABEL);
}

static void multiHome(const evkp_ui* ui)
{
    char t[40], *o = t;
    o = put(o, ui->mmem == EVKP_MEM_P1 ? "Preset 1  M" : ui->mmem == EVKP_MEM_P2 ? "Preset 2  M" : "Internal  M");
    *o++ = (char)('0' + (ui->mk + 1) / 10); *o++ = (char)('0' + (ui->mk + 1) % 10); *o = 0;
    text(&font_label, 12, 44, t, C_LABEL, EVKP_UI_W);
    char name[24]; int len = 20;
    const uint8_t* r = ui->mrec;
    if (r[0] == 0xFF) put(name, "Empty");
    else { while (len > 0 && (r[len - 1] == ' ' || r[len - 1] == 0)) --len; for (int i = 0; i < len; ++i) name[i] = (char)(r[i] < 32 || r[i] > 126 ? '?' : r[i]); name[len] = 0; }
    const evkp_font* f = textWidth(&font_name, name) <= 224 ? &font_name : &font_title;
    text(f, 11, f == &font_name ? 72 : 68, name, C_TEXT, 236);
    int parts = 0;
    for (int p = 0; p < 16; ++p) { const uint8_t* x = r + 58 + 7 * p; parts += !(x[1] & 3) && x[2] < 64 && (x[0] & 3); }
    o = put(t, "Multi, "); o = putd(o, parts); put(o, parts == 1 ? " part playing" : " parts playing");
    text(&font_label, 13, 92, t, kModeColour[EVKP_BTN_EDIT], EVKP_UI_W);
    for (int i = 0; i < 4 && i < nItems; ++i) card(ui, &items[i], i & 1 ? 122 : 4, i < 2 ? 104 : 172, 114, 64, i, 54);
}
static void home(const evkp_ui* ui)
{
    if (ui->multi) { multiHome(ui); return; }
    char t[40], *o = t;
    o = put(o, ui->mem == EVKP_MEM_P1 ? "Preset 1  " : ui->mem == EVKP_MEM_P2 ? "Preset 2  " : "Internal  ");
    putSlot(o, ui->k);
    text(&font_label, 12, 44, t, C_LABEL, EVKP_UI_W);
    char name[12]; int len = 10;
    const uint8_t* r = ui->rec;
    if (!validMode(r[0])) { put(name, "Empty"); }
    else { while (len > 0 && (r[len] == ' ' || r[len] == 0)) --len; for (int i = 0; i < len; ++i) name[i] = (char)(r[1 + i] < 32 || r[1 + i] > 126 ? '?' : r[1 + i]); name[len] = 0; }
    text(&font_name, 11, 72, name, C_TEXT, 236);
    if (validMode(r[0])) text(&font_label, 13, 92, kVoiceModes[r[0]], kModeColour[EVKP_BTN_EDIT], EVKP_UI_W);
    for (int i = 0; i < 4 && i < nItems; ++i) card(ui, &items[i], i & 1 ? 122 : 4, i < 2 ? 104 : 172, 114, 64, i, 54);
}

static void saveScreen(const evkp_ui* ui)
{
    card(ui, &items[0], 4, 56, 232, 58, 0, 48);
    card(ui, &items[1], 4, 118, 114, 54, 1, 44);
    card(ui, &items[2], 122, 118, 114, 54, 2, 44);
    const int from = ui->saveCursor >= 10 ? 10 : 0;
    for (int i = 0; i < 10; ++i) {
        const int x = 16 + 21 * i, on = from + i == ui->saveCursor;
        rrect(x, 178, 19, 29, 3, on ? 0x38d098 : C_CARD);
        char s[2] = {ui->saveName[from + i] ? ui->saveName[from + i] : ' ', 0};
        textC(&font_head, x + 10, 197, s, on ? C_BG : C_TEXT);
    }
    text(&font_label, 13, 220, "OCT+ stores   OCT- back", C_TEXT, EVKP_UI_W);
}

/* ---------------------------------------------------------------- FLOW (0.9.17): the signal's way, and the sound live */
static const char* shortFx(const char* s) { return s[0] && s[1] == ' ' ? s + 2 : s[0] && s[1] && s[2] == ' ' ? s + 3 : s; }
static void arrowR(int x, int y, uint32_t c) { rect(x - 2, y - 2, 1, 5, c); rect(x - 1, y - 1, 1, 3, c); rect(x, y, 1, 1, c); }
static void arrowD(int x, int y, uint32_t c) { rect(x - 2, y - 2, 5, 1, c); rect(x - 1, y - 1, 3, 1, c); rect(x, y, 1, 1, c); }
/* an FM element's algorithm: its six operators in the order they run (OP6 first), what goes into each (above: from
   another operator through a register, blue; feedback, amber; from the one just before, the short arrow between), and
   what each adds to the output (green, down to the line that goes out) */
static void flowAlgorithm(const evkp_ui* ui, int e)
{
    const uint8_t* r = ui->rec;
    const int base = elementAt(r, e), bx0 = 6, pitch = 38, bw = 30, by = 78, bh = 22, bus = 114;
    int lane = 0, firstCarrier = -1, lastCarrier = -1;
    for (int i = 0; i < 6; ++i) {
        const uint8_t* b = r + base + 39 * i;
        const int x = bx0 + i * pitch, src[2] = {b[19] & 15, b[19] >> 4}, sh[2] = {b[21] & 7, (b[21] >> 3) & 7};
        const int dst = b[20] & 3, oac0 = (b[20] >> 2) & 3, tl = b[27];
        int tags = 0;
        for (int q = 0; q < 2; ++q) {
            const int c = src[q];
            if (!sh[q] || c < 1 || c > 10) continue;
            if (c == 1 && i > 0) { rect(x - (pitch - bw) + 1, by + bh / 2, pitch - bw - 3, 1, C_LABEL); arrowR(x - 2, by + bh / 2, C_LABEL); continue; }
            if (c == 2 || c == 9 || c == 10) {          /* the sample element, the accumulator, noise: a tag over the box */
                const char* t = c == 2 ? "W" : c == 9 ? "S" : "N";
                const uint32_t col = c == 2 ? C_WM : c == 9 ? kKnob[2] : C_LABEL;
                const int tx = x + 4 + tags * 11;
                rrect(tx, by - 13, 9, 9, 2, col); textC(&font_label, tx + 5, by - 5, t, C_BG);
                rect(tx + 4, by - 4, 1, 4, col); ++tags;
                continue;
            }
            const int fb = c >= 6, k = fb ? c - 5 : c - 2;
            int w = -1;                                 /* the operator that writes register k (before this one, or any for feedback) */
            for (int j = 0; j < (fb ? 6 : i); ++j) if ((r[base + 39 * j + 20] & 3) == k) w = j;
            if (w < 0) continue;
            const uint32_t col = fb ? kKnob[1] : kKnob[3];
            const int x0 = bx0 + w * pitch + bw / 2 + (fb ? 3 : -3), x1 = x + bw / 2 + (q ? 4 : -4);
            if (w == i) {                               /* feedback from itself: a small loop over the box */
                rect(x + bw - 6, by - 6, 1, 6, col); rect(x + bw - 6, by - 6, 8, 1, col); rect(x + bw + 1, by - 6, 1, 10, col); rect(x + bw - 1, by + 4, 3, 1, col);
                continue;
            }
            const int y = by - 8 - 5 * (lane++ % 5);
            const int xl = x0 < x1 ? x0 : x1, xr = x0 < x1 ? x1 : x0;
            rect(x0, y, 1, by - y, col); rect(xl, y, xr - xl + 1, 1, col); rect(x1, y, 1, by - y - 2, col); arrowD(x1, by - 1, col);
        }
        (void)dst;
        const int carrier = oac0 == 1;
        if (carrier) { if (firstCarrier < 0) firstCarrier = i; lastCarrier = i; rect(x + bw / 2, by + bh, 1, bus - by - bh, kKnob[2]); }
        rrect(x, by, bw, bh, 3, tl ? C_CARD : C_BG);
        if (!tl) { rect(x, by, bw, 1, C_LINE); rect(x, by + bh - 1, bw, 1, C_LINE); rect(x, by, 1, bh, C_LINE); rect(x + bw - 1, by, 1, bh, C_LINE); }
        char n[2] = {(char)('6' - i), 0};
        textC(&font_head, x + bw / 2, by + 15, n, ui->op == 5 - i ? kModeColour[EVKP_BTN_ENV] : tl ? C_TEXT : C_LABEL);
        if (tl) rect(x + 3, by + bh - 3, (bw - 6) * tl / 127, 1, carrier ? kKnob[2] : kKnob[3]);
    }
    if (firstCarrier >= 0) {
        const int x0 = bx0 + firstCarrier * pitch + bw / 2;
        rect(x0, bus, 226 - x0, 1, kKnob[2]); arrowR(228, bus, kKnob[2]);
        textR(&font_label, 236, bus - 4, "out", kKnob[2]);
    }
    (void)lastCarrier;
}
/* a sample element: where its sound comes from, then its filters */
static void flowSample(const evkp_ui* ui, int e)
{
    const uint8_t* s = ui->rec + elementAt(ui->rec, e);
    const int src = clampi(s[0], 0, 4), v = s[1];
    char nb[EVKP_WAVE_NAME + 1];
    const char* name = src <= 1 ? waveName(ui, src == 1 ? 112 + clampi(v, 0, 11) : clampi(v, 0, 111), nb) : src == 3 ? kCycles[clampi(v, 0, 31)] : src == 4 ? kModels[clampi(v, 0, NMODELS - 1)] : "the FM element";
    rrect(6, 70, 86, 40, 4, C_CARD);
    text(&font_label, 12, 84, kWmSources[src], C_LABEL, 90);
    text(&font_head, 12, 101, name, C_WM, 90);
    rect(94, 90, 6, 1, C_LABEL); arrowR(101, 90, C_LABEL);
    for (int f = 0; f < 2; ++f) {
        const uint8_t* q = s + 26 + 25 * f;
        const int x = 104 + 68 * f;
        rrect(x, 70, 62, 40, 4, q[0] ? C_CARD : C_BG);
        char t[16], *o = t; o = put(o, "Filter "); o = putd(o, f + 1); if (q[0]) put(o, q[0] == 2 ? " HP" : " LP");
        text(&font_label, x + 5, 84, t, C_LABEL, x + 60);
        o = t;
        if (!q[0]) put(o, "off"); else putHz(o, evkp_info_cutoff(q[1], q[0] == 2));
        text(&font_label, x + 5, 101, t, q[0] ? C_TEXT : C_LABEL, x + 60);
        if (f == 0) { rect(x + 63, 90, 2, 1, C_LABEL); arrowR(x + 67, 90, C_LABEL); }
    }
}
static void flow(evkp_ui* ui)
{
    const uint32_t col = kModeColour[EVKP_BTN_REC];
    const uint8_t* r = ui->rec;
    const int e = ui->multi ? -1 : shownElement(ui), n = ui->multi ? 0 : elementCount(r);
    char t[40], *o = t;
    /* the title: the element shown, and what it is */
    if (ui->multi) o = put(o, "Multi: 16 parts");
    else if (isDrumSet(r)) o = put(o, "Drum set: 61 keys");
    else if (e >= 0) {
        o = put(o, "Element "); o = putd(o, e + 1);
        if (isFm(r, e)) { o = put(o, ": FM, alg. "); putd(o, r[elementAt(r, e) + 234] + 1); }
        else o = put(o, ": sample");
    }
    text(&font_title, 10, 45, t, col, 236);
    if (e >= 0 && !isDrumSet(r)) { if (isFm(r, e)) flowAlgorithm(ui, e); else flowSample(ui, e); }
    else textC(&font_label, 120, 92, ui->multi ? "HOME twice: a voice's own flow" : "Each key its own wave", C_LABEL);
    /* the whole voice: its elements, the effects, out */
    const int cy = 124, ch = 22;
    int x = 6;
    for (int i = 0; i < n && !isDrumSet(r); ++i) {
        const int fm = isFm(r, i), on = i == e;
        rrect(x, cy, 26, ch, 3, on ? (fm ? kModeColour[EVKP_BTN_EDIT] : C_WM) : C_CARD);
        char s2[4] = {(char)('1' + i), 0}; textC(&font_head, x + 13, cy + 11, s2, on ? C_BG : C_TEXT);
        textC(&font_label, x + 13, cy + 20, fm ? "FM" : "WM", on ? C_BG : fm ? C_DIMTEXT : C_WM);
        x += 29;
    }
    if (x > 6) { rect(x, cy + ch / 2, 8, 1, C_LABEL); arrowR(x + 9, cy + ch / 2, C_LABEL); x += 12; }
    {
        const uint8_t* fx = ui->set.fxGlobal ? ui->set.globalFx - 11 : ui->multi ? ui->mrec + 9 : r;
        const int mod = clampi(fx[12], 0, 4), rev = clampi(fx[26], 0, 40);
        const int w = 232 - 34 - x;
        rrect(x, cy, w, ch, 3, C_CARD);
        text(&font_label, x + 5, cy + 9, mod ? shortFx(kModTypes[mod]) : "no modulation", mod ? kModeColour[EVKP_BTN_FX] : C_LABEL, x + w - 3);
        text(&font_label, x + 5, cy + 19, rev ? shortFx(kRevTypes[rev]) : "no reverb", rev ? kModeColour[EVKP_BTN_FX] : C_LABEL, x + w - 3);
        x += w;
        rect(x, cy + ch / 2, 6, 1, C_LABEL); arrowR(x + 7, cy + ch / 2, C_LABEL);
        rrect(x + 10, cy, 24, ch, 3, C_CARD); textC(&font_label, x + 22, cy + 15, "out", C_TEXT);
    }
    /* the sound now: the output, every second sample, steadied on a rising zero crossing */
    const int sy = 152, sh2 = 74, mid = sy + sh2 / 2;
    rect(4, sy, 232, sh2, 0x0c1218);
    rect(4, mid, 232, 1, C_LINE);
    enum { SHOW = 200, LOOK = EVKP_SCOPE_N - SHOW - 4 };
    if (ui->h.scope && ui->h.scopeAt && ui->y0 == 0) {          /* (taken once a frame, at its first strip) */
        const uint32_t at = *ui->h.scopeAt;
        const int16_t* sc = ui->h.scope;
        const uint32_t from0 = at - SHOW - LOOK;
        uint32_t from = at - SHOW;
        int peak = 0;
        for (uint32_t k = from0; k != at; ++k) { const int v = sc[k % EVKP_SCOPE_N]; const int a = v < 0 ? -v : v; if (a > peak) peak = a; }
        for (uint32_t k = from0 + 1; k != from0 + LOOK; ++k) {
            const int a = sc[(k - 1) % EVKP_SCOPE_N], b = sc[k % EVKP_SCOPE_N];
            if (a < 0 && b >= 0 && b - a > peak / 8) { from = k; }
        }
        const float target = peak > 160 ? (float)(sh2 / 2 - 4) / (float)peak : (float)(sh2 / 2 - 4) / 160.f;
        ui->scopeGain = ui->scopeGain <= 0.f || target < ui->scopeGain ? target : ui->scopeGain + (target - ui->scopeGain) * 0.15f;   /* (down at once: no clipping) */
        for (int i = 0; i < SHOW; ++i) {
            const int v = sc[(from + (uint32_t)i) % EVKP_SCOPE_N];
            ui->scopeY[i] = (uint8_t)clampi(mid - (int)((float)v * ui->scopeGain), sy + 1, sy + sh2 - 2);
        }
        ui->scopeQuiet = (int8_t)(peak <= 160);
    }
    if (ui->h.scope && ui->y1 > sy && ui->y0 < sy + sh2) {        /* (only the strips the picture is in) */
        for (int i = 1; i < SHOW; ++i) line(18 + i, ui->scopeY[i - 1], 19 + i, ui->scopeY[i], col);
        if (ui->scopeQuiet) textC(&font_label, 120, sy + 16, "play a note", C_LABEL);
    }
    if (ui->batteryRaw > 0) { char b[16], *p = b; p = put(p, "battery "); putd(p, ui->batteryRaw); textR(&font_label, 236, 238, b, C_DOT); }
}

/* (0.9.18) the large view. Text twice the font's size, its alpha sampled between the font's pixels (a quarter and
   three quarters of the way), so the strokes stay smooth: no larger font in the flash for it */
static int textWidth2(const evkp_font* f, const char* s) { return 2 * textWidth(f, s); }
static int alphaAt(const evkp_font* f, const evkp_glyph* g, int i, int j)
{
    if (i < 0 || j < 0 || i >= g->w || j >= g->h) return 0;
    const int idx = j * g->w + i;
    return (f->data[g->off + idx / 2] >> ((idx & 1) * 4)) & 15;
}
static void text2(const evkp_font* f, int x, int y, const char* s, uint32_t c, int clip)
{
    while (*s) {
        const int ch = (uint8_t)*s++;
        if (ch < 32 || ch >= 127) continue;
        const evkp_glyph* g = &f->glyphs[ch - 32];
        const int top = y + 2 * g->yoff;
        if (top < D->y1 && top + 2 * g->h > D->y0)
            for (int J = 0; J < 2 * g->h; ++J) {
                if (top + J < D->y0 || top + J >= D->y1) continue;
                const int j0 = (J - 1) >> 1, wj = (J & 1) ? 1 : 3;         /* rows j0 (4 - wj) and j0 + 1 (wj), in quarters */
                for (int I = 0; I < 2 * g->w; ++I) {
                    const int X = x + 2 * g->xoff + I;
                    if (X >= clip) break;
                    const int i0 = (I - 1) >> 1, wi = (I & 1) ? 1 : 3;
                    const int a = ((4 - wi) * (4 - wj) * alphaAt(f, g, i0, j0) + wi * (4 - wj) * alphaAt(f, g, i0 + 1, j0)
                                 + (4 - wi) * wj * alphaAt(f, g, i0, j0 + 1) + wi * wj * alphaAt(f, g, i0 + 1, j0 + 1) + 8) / 16;
                    blend(X, top + J, c, a);
                }
            }
        x += 2 * g->adv;
        if (x >= clip) break;
    }
}
/* a value as large as it fits in w: twice the name font, twice the value font, the name font, the value font */
static void bigValue(int x, int y, int w, const char* v, uint32_t c, int centre, int largest)
{
    const evkp_font* f; int two;
    if (largest && textWidth2(&font_name, v) <= w) { f = &font_name; two = 1; }
    else if (textWidth2(&font_value, v) <= w) { f = &font_value; two = 1; }
    else if (textWidth(&font_name, v) <= w) { f = &font_name; two = 0; }
    else { f = &font_value; two = 0; }
    const int tw = two ? textWidth2(f, v) : textWidth(f, v), x0 = centre ? x + (w - tw) / 2 : x;
    if (two) text2(f, x0, y, v, c, x + w); else text(f, x0, y + (f == &font_name ? -6 : -10), v, c, x + w);
}
/* the knobs' items on the screen shown: its page's (HOME's and SAVE's cards are a page too) */
static int shownItems(const evkp_ui* ui, int* first, int* n)
{
    if (!nPages) return 0;
    const pagedef* pg = &pages[clampi(pageOf(ui), 0, nPages - 1)];
    *first = pg->first; *n = pg->n;
    return 1;
}
/* GLO held: the four knobs' settings, a row each, the value in large type */
static void bigHoldView(const evkp_ui* ui)
{
    int first = 0, n = 0;
    const int has = shownItems(ui, &first, &n);
    char v[48];
    if (!has) {
        /* nothing on the knobs here: the voice, large */
        const int m = ui->mode;
        text(&font_title, 12, 40, m == EVKP_BTN_REC ? "FLOW" : kModeName[m][0] ? kModeName[m] : "", kModeColour[m], 228);
        char name[24]; int len = ui->multi ? 20 : 10;
        const uint8_t* r = ui->multi ? ui->mrec : ui->rec + 1;
        while (len > 0 && (r[len - 1] == ' ' || r[len - 1] == 0)) --len;
        for (int i = 0; i < len; ++i) name[i] = (char)(r[i] < 32 || r[i] > 126 ? '?' : r[i]);
        name[len] = 0;
        text(&font_title, 12, 100, ui->multi ? "Multi" : "Voice", C_LABEL, 228);
        bigValue(12, 156, 216, name, C_TEXT, 0, 1);
        return;
    }
    for (int i = 0; i < 4; ++i) {
        const int y = 2 + 59 * i;
        if (i) rect(8, y - 2, 224, 1, C_LINE);
        if (i >= n) continue;
        const item* it = &items[first + i];
        rect(10, y + 7, 8, 8, kKnob[i]);
        text(&font_title, 24, y + 17, labelOf(ui, it), C_LABEL, 234);
        valueText(ui, it, v);
        bigValue(10, y + 54, 224, v, C_TEXT, 0, 0);
    }
}
/* the large view on (GLO): the knob just turned, its value in large type, for a moment */
static void bigTurnView(const evkp_ui* ui)
{
    int first = 0, n = 0;
    if (!shownItems(ui, &first, &n) || ui->bigK >= n) return;
    const item* it = &items[first + ui->bigK];
    char v[48];
    rrect(6, 58, 228, 124, 8, C_POP);
    rrect(6, 58, 228, 4, 2, kKnob[(int)ui->bigK]);
    textC(&font_title, 120, 92, labelOf(ui, it), C_LABEL);
    valueText(ui, it, v);
    bigValue(14, 160, 212, v, C_TEXT, 1, 1);
}

static void render(evkp_ui* ui)
{
    D = ui;
    build(ui);
    rect(0, 0, EVKP_UI_W, EVKP_UI_H, C_BG);
    if (ui->bigHold) { bigHoldView(ui); return; }
    header(ui);
    const int m = ui->mode;
    int page = clampi(pageOf(ui), 0, nPages ? nPages - 1 : 0);
    if (m == EVKP_BTN_HOME) home(ui);
    else if (m == EVKP_BTN_REC) flow(ui);
    else if (m == EVKP_BTN_SAVE) {
        text(&font_title, 10, 45, "Store", kModeColour[m], 200);
        textR(&font_label, 229, 46, "1/1", C_LABEL);
        saveScreen(ui);
    } else if (!nPages) {
        text(&font_title, 10, 45, m == EVKP_BTN_EDIT ? "Voice mode" : kModeName[m], kModeColour[m], 200);
        textC(&font_label, 120, 120, ui->multi ? "Not in multi mode" : "Nothing here for this voice", C_LABEL);
        if (ui->multi) textC(&font_label, 120, 138, "(HOME twice: back to voice mode)", C_LABEL);
        footer(ui, 0);
    } else {
        const pagedef* pg = &pages[page];
        char t[12], *o = t;
        o = putd(o, page + 1); o = put(o, "/"); putd(o, nPages);
        textR(&font_label, 229, 46, t, C_LABEL);
        text(&font_title, 10, 45, pg->title, kModeColour[m], 229 - textWidth(&font_label, t) - 6);
        const int ch = pg->curve ? 58 : 76, bar = pg->curve ? 48 : 66, y2 = pg->curve ? 118 : 136;
        for (int i = 0; i < 4; ++i) {
            const int x = i & 1 ? 122 : 4, y = i < 2 ? 56 : y2;
            if (i < pg->n) card(ui, &items[pg->first + i], x, y, 114, ch, i, bar);
            else emptySlot(x, y);
        }
        /* voice mode: how to change it */
        if (m == EVKP_BTN_EDIT && items[pg->first].p == kVoiceMode) {
            if (ui->pendingMode >= 0) { text(&font_label, 128, 72, "OCT+ changes it;", C_TEXT, 236); text(&font_label, 128, 87, "OCT- no.", C_TEXT, 236); }
            else { text(&font_label, 128, 72, "Turn KNOB 1,", C_LABEL, 236); text(&font_label, 128, 87, "then OCT+", C_LABEL, 236); text(&font_label, 128, 102, "changes it.", C_LABEL, 236); }
        }
        if (pg->curve == 1) curve(ui);
        footer(ui, page);
    }
    if (ui->editHeld) {
        rrect(20, 82, 200, 72, 6, C_POP);
        rrect(20, 82, 200, 3, 1, kModeColour[EVKP_BTN_EDIT]);
        textC(&font_title, 120, 112, "Choose what to edit", C_TEXT);
        textC(&font_label, 120, 132, ui->multi ? "White keys, from the left:" : isDrumSet(ui->rec) ? "A drum set: play the key." : "White keys, from the left:", C_LABEL);
        textC(&font_label, 120, 147, ui->multi ? "parts 1-16" : isDrumSet(ui->rec) ? "" : "common, elements 1-4, operators 1-6", C_LABEL);
    } else if (ui->bigK >= 0 && (int32_t)(ui->bigUntil - ui->ms) > 0) bigTurnView(ui);
    else if (ui->popup[0][0] && (int32_t)(ui->popupUntil - ui->ms) > 0) popupBox(ui);
}

int evkp_ui_draw(evkp_ui* ui)
{
    if (!ui->dirty) return 0;
    ui->dirty = 0;
    ui->y0 = 0; ui->y1 = EVKP_UI_H;
    render(ui);
    return 1;
}
int evkp_ui_draw_strips(evkp_ui* ui, uint16_t* strip, int rows, void (*emit)(void* user, int y0, int rows, const uint16_t* px), void* user)
{
    if (!ui->dirty) return 0;
    ui->dirty = 0;
    uint16_t* const keep = ui->fb;
    ui->fb = strip;
    for (int y = 0; y < EVKP_UI_H; y += rows) {
        ui->y0 = (int16_t)y; ui->y1 = (int16_t)(y + rows > EVKP_UI_H ? EVKP_UI_H : y + rows);
        render(ui);
        emit(user, y, ui->y1 - y, strip);
    }
    ui->fb = keep;
    return 1;
}

/* ------------------------------------------------------------------ the voice */
static void popup(evkp_ui* ui, const char* a, const char* b, uint32_t ms)
{
    int i = 0; while (a[i] && i < 27) { ui->popup[0][i] = a[i]; ++i; } ui->popup[0][i] = 0;
    i = 0; while (b[i] && i < 27) { ui->popup[1][i] = b[i]; ++i; } ui->popup[1][i] = 0;
    ui->popupUntil = ui->ms + ms;
    ui->dirty = 1;
}
static void changed(evkp_ui* ui, int full)
{
    if (ui->h.voice) ui->h.voice(ui->h.user, ui->h.images[(int)ui->mem], ui->h.sizes[(int)ui->mem], ui->rec, full);
    ui->dirty = 1;
}
static void loadVoice(evkp_ui* ui)
{
    uint32_t n;
    const uint8_t* r = memRecord(ui, ui->mem, ui->k, &n);
    if (r && validMode(r[0])) evkp_ui_widen(r, n, ui->rec);
    else { fill(ui->rec, 0, sizeof ui->rec); ui->rec[0] = 0xFF; copy(ui->rec + 1, "Empty     ", 10); }
    ui->edited = 0; ui->pendingMode = -1;
    if (ui->el >= elementCount(ui->rec)) ui->el = -1;
    if (isDrumSet(ui->rec)) ui->el = -1;
    changed(ui, 1);
}
static void stepVoice(evkp_ui* ui, int steps)
{
    /* PRESETS: Preset 1, Preset 2, then Internal */
    static const int order[3] = {EVKP_MEM_P1, EVKP_MEM_P2, EVKP_MEM_INTERNAL};
    int at = 0; while (order[at] != ui->mem) ++at;
    int pos = at * 64 + ui->k + steps;
    pos = ((pos % 192) + 192) % 192;
    ui->mem = (int8_t)order[pos / 64]; ui->k = (int8_t)(pos % 64);
    loadVoice(ui);
}

/* ---- multi mode */
static void multiChanged(evkp_ui* ui, int full)
{
    if (ui->h.multi) ui->h.multi(ui->h.user, ui->h.images[(int)ui->mmem], ui->h.sizes[(int)ui->mmem], ui->mrec, full);
    ui->dirty = 1;
}
static void partChanged(evkp_ui* ui) { ui->dirty = 1; }
static void loadMulti(evkp_ui* ui)
{
    const uint8_t* img = ui->h.images[(int)ui->mmem];
    const uint32_t at = evkp_vf_multi_offset(ui->mk);
    if (img && at + EVKP_VF_MULTI <= ui->h.sizes[(int)ui->mmem]) copy(ui->mrec, img + at, EVKP_VF_MULTI);
    else fill(ui->mrec, 0xFF, EVKP_VF_MULTI);
    ui->medited = 0;
    multiChanged(ui, 1);
}
static void stepMulti(evkp_ui* ui, int steps)
{
    static const int order[3] = {EVKP_MEM_P1, EVKP_MEM_P2, EVKP_MEM_INTERNAL};
    int at = 0; while (order[at] != ui->mmem) ++at;
    int pos = ((at * 16 + ui->mk + steps) % 48 + 48) % 48;
    ui->mmem = (int8_t)order[pos / 16]; ui->mk = (int8_t)(pos % 16);
    ui->set.multiMem = (uint8_t)(ui->mmem * 16 + ui->mk); ui->storedFlags |= 16;
    loadMulti(ui);
}
static void setPlayMode(evkp_ui* ui, int multi)
{
    multi = multi != 0;
    if (ui->h.note) for (int k = 0; k < EVKP_UI_KEYS; ++k) if (ui->keyDown[k]) { ui->h.note(ui->h.user, ui->multi ? ui->part : 0, ui->pendingNote[k], 0); ui->keyDown[k] = 0; }
    ui->multi = (int8_t)multi;
    ui->set.playMode = (uint8_t)multi; ui->storedFlags |= 16;
    if (multi) loadMulti(ui); else loadVoice(ui);
    build(ui);
    if (ui->page[(int)ui->mode] >= nPages) ui->page[(int)ui->mode] = 0;
    popup(ui, multi ? "Multi mode" : "Voice mode", multi ? "16 parts, one effects chain" : "one voice, its own effects", 900);
}
static void storeMulti(evkp_ui* ui)
{
    uint8_t* img = ui->h.images[EVKP_MEM_INTERNAL];
    const int k = clampi(ui->saveTo, 0, 15);
    const uint32_t at = evkp_vf_multi_offset(k);
    if (!img || at + EVKP_VF_MULTI > ui->h.sizes[EVKP_MEM_INTERNAL]) return;
    for (int i = 0; i < 20; ++i) ui->mrec[i] = (uint8_t)(ui->saveName[i] ? ui->saveName[i] : ' ');
    copy(img + at, ui->mrec, EVKP_VF_MULTI);
    const int moved = ui->mmem != EVKP_MEM_INTERNAL;
    ui->mmem = EVKP_MEM_INTERNAL; ui->mk = (int8_t)k; ui->medited = 0;
    ui->set.multiMem = (uint8_t)(ui->mmem * 16 + ui->mk);
    ui->storedFlags |= 1 | 16;
    if (ui->h.stored) ui->h.stored(ui->h.user, 1);
    char t[12], *o = put(t, "I M"); *o++ = (char)('0' + (k + 1) / 10); *o++ = (char)('0' + (k + 1) % 10); *o = 0;
    popup(ui, "Stored", moved ? "parts now play Internal" : t, 1200);
    ui->mode = EVKP_BTN_HOME;
    multiChanged(ui, moved);
}


/* a new voice mode: elements of a kind it keeps stay; new ones come from the factory's first voice (P1 A01) */
static void applyMode(evkp_ui* ui, int mode)
{
    uint8_t old[1376];
    copy(old, ui->rec, 1376);
    const char* lo = layoutOf(old);
    uint32_t tn; const uint8_t* tr = memRecord(ui, EVKP_MEM_P1, 0, &tn);
    uint8_t tmpl[1376], fmT[1376];
    if (tr) evkp_ui_widen(tr, tn, tmpl); else fill(tmpl, 0, 1376);
    int twm = -1, tfm = -1;
    for (int e = 0; e < elementCount(tmpl); ++e) if (!isFm(tmpl, e) && twm < 0) twm = e;
    /* the FM template: the first element of the presets' first all-FM voice (it sounds on its own) */
    for (int m = EVKP_MEM_P1; m <= EVKP_MEM_P2 && tfm < 0; ++m)
        for (int k = 0; k < 64 && tfm < 0; ++k) {
            uint32_t n; const uint8_t* r = memRecord(ui, m, k, &n);
            if (r && r[0] <= 4) { evkp_ui_widen(r, n, fmT); tfm = 0; }
        }
    if (!validMode(old[0])) { copy(ui->rec, tmpl, 102); copy(ui->rec + 1, "Init Voice", 10); }
    fill(ui->rec + 102, 0, 1376 - 102);
    ui->rec[0] = (uint8_t)mode;
    if (mode == 10) {
        /* a fresh drum set: the drum waves up the keys */
        for (int k = 0; k < 61; ++k) { uint8_t* x = ui->rec + 66 + 7 * k; x[0] = 3; x[1] = 0; x[2] = (uint8_t)(92 + k % 20); x[3] = 100; x[4] = 64; x[5] = 64; x[6] = 31; }
    } else {
        const char* nl = kLayouts[mode];
        int at = 102;
        for (int e = 0; nl[e]; ++e) {
            const int fm = nl[e] == 'F', sz = fm ? FM_SZ : WM_SZ;
            if (validMode(old[0]) && old[0] != 10 && e < (int)(sizeof "FFFF") - 1 && lo[0] && e < elementCount(old) && (lo[e] == 'F') == fm) {
                copy(ui->rec + at, old + elementAt(old, e), (unsigned)sz);
                copy(ui->rec + 66 + 9 * e, old + 66 + 9 * e, 9);
                if (!fm) copy(ui->rec + EVKP_MODEL_AT + 16 * e, old + EVKP_MODEL_AT + 16 * e, 16);
            } else {
                const int src = fm ? tfm : twm;
                const uint8_t* t = fm ? fmT : tmpl;
                if (src >= 0) { copy(ui->rec + at, t + elementAt(t, src), (unsigned)sz); copy(ui->rec + 66 + 9 * e, t + 66 + 9 * src, 9); }
                else { uint8_t* w = ui->rec + 66 + 9 * e; w[0] = 127; w[2] = 64; w[4] = 127; w[5] = 1; w[6] = 127; w[7] = 32; w[8] = 6; }
            }
            if (at + sz > EVKP_MODEL_AT && !fm) break;
            at += sz;
        }
    }
    evkp_mx_carry(old, ui->rec);                /* (0.9.27) the mod matrix, to where the new mode keeps it */
    ui->pendingMode = -1; ui->el = -1; ui->op = 0; ui->edited = 1;
    changed(ui, 1);
    popup(ui, "Voice mode", kVoiceModes[mode], 900);
}

static void store(evkp_ui* ui)
{
    uint8_t* img = ui->h.images[EVKP_MEM_INTERNAL];
    const uint32_t size = ui->h.sizes[EVKP_MEM_INTERNAL];
    const int k = clampi(ui->saveTo, 0, 63);
    if (!img || evkp_vf_record_size(size, k) < 1376) { popup(ui, "Not stored", "Internal is not wide", 1200); return; }
    uint8_t* const dst = img + evkp_vf_record_offset(size, k);
    char t[12]; put(putSlot(put(t, "I "), k), "");
    if (ui->saveEmpty) {                       /* (0.9.2) empty the slot: what a fresh Internal's bank D holds */
        fill(dst, 0, 1376); dst[0] = 0xFF; copy(dst + 1, "Empty     ", 10);
        ui->saveEmpty = 0;
        ui->storedFlags |= 1;
        if (ui->h.stored) ui->h.stored(ui->h.user, 1);
        popup(ui, "Emptied", t, 1000);
        ui->mode = EVKP_BTN_HOME;
        if (ui->mem == EVKP_MEM_INTERNAL && ui->k == k) loadVoice(ui); else ui->dirty = 1;
        return;
    }
    /* (0.9.2) a voice already there, not this one stored again: say whose place it took */
    char was[11] = {0};
    int sameName = 1;
    for (int i = 0; i < 10; ++i) sameName &= dst[1 + i] == (uint8_t)(ui->saveName[i] ? ui->saveName[i] : ' ');
    if (validMode(dst[0]) && !sameName && !(ui->mem == EVKP_MEM_INTERNAL && ui->k == k)) {
        int len = 10; while (len > 0 && (dst[len] == ' ' || dst[len] == 0)) --len;
        for (int i = 0; i < len; ++i) was[i] = (char)(dst[1 + i] < 32 || dst[1 + i] > 126 ? '?' : dst[1 + i]);
    }
    for (int i = 0; i < 10; ++i) ui->rec[1 + i] = (uint8_t)(ui->saveName[i] ? ui->saveName[i] : ' ');
    copy(dst, ui->rec, 1376);
    ui->mem = EVKP_MEM_INTERNAL; ui->k = (int8_t)k; ui->edited = 0;
    ui->storedFlags |= 1;
    if (ui->h.stored) ui->h.stored(ui->h.user, 1);
    if (was[0]) { char line[28]; char* o = put(line, t); o = put(o, " over "); put(o, was); popup(ui, "Stored", line, 1600); }
    else popup(ui, "Stored", t, 1000);
    ui->mode = EVKP_BTN_HOME;
    changed(ui, 0);
}

/* ------------------------------------------------------------------ the controls */
static int noteFor(const evkp_ui* ui, int key) { return clampi(53 + key + 12 * ui->octave + ui->set.transpose, 0, 127); }
static int velocity(const evkp_ui* ui, int v)
{
    if (ui->set.fixedVel) return ui->set.fixedVel;
    switch (ui->set.velCurve) {
        case 1: v = v + (127 - v) * v / 254; break;
        case 2: v = v + (127 - v) * v / 127; break;
        case 3: v = 48 + v * 79 / 127; break;
        case 4: v = v * v / 127; break;
        case 5: v = v * v / 127 * v / 127; break;
        default: break;
    }
    return clampi(v, 1, 127);
}
static const int8_t kWhite[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static int whiteIndex(int key) { for (int i = 0; i < 16; ++i) if (kWhite[i] == key) return i; return -1; }

/* (0.9.25) PLAY's settings, the first time (seqClick bit 7: set): Hold (as the button was), the arpeggio up, half gates, Turing 8 steps changing
   10 %, C major */
static void playDefaults(evkp_ui_settings* s)
{
    if (s->seqClick & 0x80) return;
    s->arpMode = 0; s->seqClick = 0x80; s->seqGate = 50; s->seqRecMode = 10; s->seqPattern = 8; s->seqJob = 1; s->seqAmount = 0;
}
int evkp_ui_settings_migrate(evkp_ui_settings* s)
{
    if (s->magic == EVKP_SETTINGS_MAGIC) { playDefaults(s); return 1; }
    if (s->magic != 0xE8) return 0;
    uint8_t* b = (uint8_t*)s;
    for (unsigned i = 28; i < sizeof *s; ++i) b[i] = 0;      /* (0-27 as they were; the rest afresh) */
    s->magic = EVKP_SETTINGS_MAGIC;
    s->lastMem = EVKP_MEM_P1; s->lastK = 0;
    playDefaults(s);
    return 1;
}
void evkp_ui_settings_defaults(evkp_ui_settings* s)
{
    fill(s, 0, sizeof *s);
    s->magic = EVKP_SETTINGS_MAGIC; s->wheel2Cc = 13; s->footCc = 65; s->local = 1; s->progChange = 1; s->master = 100;
    s->arpRate = 3; s->arpOct = 1; s->arpBpm = 120; s->multiMem = 16;
    playDefaults(s);
    s->fxQuality = 3;                         /* (0.9.7) Auto */
}
void evkp_ui_init(evkp_ui* ui, const evkp_ui_host* host, uint16_t* fb, const evkp_ui_settings* settings)
{
    fill(ui, 0, sizeof *ui);
    ui->h = *host; ui->fb = fb; ui->y1 = EVKP_UI_H;
    if (settings) { evkp_ui_settings s = *settings; if (evkp_ui_settings_migrate(&s)) ui->set = s; else evkp_ui_settings_defaults(&ui->set); }
    else evkp_ui_settings_defaults(&ui->set);
    if (ui->set.arpBpm < 40) ui->set.arpBpm = 120;
    ui->mode = EVKP_BTN_HOME; ui->el = -1; ui->pendingMode = -1; ui->mem = EVKP_MEM_P1;
    ui->octave = (int8_t)clampi((int8_t)ui->set.octave, -3, 3);
    playDefaults(&ui->set);
    if (ui->set.seqGate < 5) ui->set.seqGate = 50;
    ui->mmem = (int8_t)clampi(ui->set.multiMem / 16, 0, EVKP_MEMS - 1); ui->mk = (int8_t)(ui->set.multiMem % 16);
    ui->battery = -1;
    ui->bigK = -1;
    ui->dirty = 1;
}
void evkp_ui_rec_changed(evkp_ui* ui) { ui->edited = 1; changed(ui, 0); }
void evkp_ui_store_to(evkp_ui* ui, int k)
{
    ui->saveTo = (int8_t)clampi(k, 0, 63); ui->saveEmpty = 0;
    for (int i = 0; i < 20; ++i) ui->saveName[i] = (char)(i < 10 && ui->rec[1 + i] >= 32 && ui->rec[1 + i] <= 126 ? ui->rec[1 + i] : 0);
    store(ui);
}
void evkp_ui_select(evkp_ui* ui, int mem, int k)
{
    if (ui->multi) setPlayMode(ui, 0);
    ui->mem = (int8_t)clampi(mem, 0, EVKP_MEMS - 1); ui->k = (int8_t)clampi(k, 0, 63);
    loadVoice(ui); changed(ui, 1);
}
void evkp_ui_rec_replaced(evkp_ui* ui)
{
    if (ui->multi) {                           /* (to voice mode, as setPlayMode, the edit buffer kept: no copy of it in RAM) */
        if (ui->h.note) for (int k = 0; k < EVKP_UI_KEYS; ++k) if (ui->keyDown[k]) { ui->h.note(ui->h.user, ui->part, ui->pendingNote[k], 0); ui->keyDown[k] = 0; }
        ui->multi = 0; ui->set.playMode = 0; ui->storedFlags |= 16;
    }
    if (!validMode(ui->rec[0])) { ui->rec[0] = 0xFF; }
    ui->edited = 1; ui->pendingMode = -1;
    if (ui->el >= elementCount(ui->rec) || isDrumSet(ui->rec)) ui->el = -1;
    changed(ui, 1);
    build(ui);
    if (ui->page[(int)ui->mode] >= nPages) ui->page[(int)ui->mode] = 0;
}
void evkp_ui_mrec_changed(evkp_ui* ui) { ui->medited = 1; multiChanged(ui, 0); }
void evkp_ui_store_multi_to(evkp_ui* ui, int k)
{
    ui->saveTo = (int8_t)clampi(k, 0, 15);
    for (int i = 0; i < 20; ++i) ui->saveName[i] = (char)(ui->mrec[i] >= 32 && ui->mrec[i] <= 126 ? ui->mrec[i] : ' ');
    storeMulti(ui);
}
/* (0.9.26) settings written from outside (the page, an assistant), applied as the panel applies them: not the bytes the
   firmware keeps for itself (the mark, the levels' fix, the voice to start on, the USB port's use), nor voice or multi
   mode and the multi (evkp_ui_select, evkp_ui_select_multi). 0: not taken */
int evkp_ui_settings_write(evkp_ui* ui, uint32_t off, const uint8_t* b, uint32_t n)
{
    if (off < 1u || n > sizeof ui->set || off + n > sizeof ui->set) return 0;
    const evkp_ui_settings was = ui->set;
    uint8_t* const s = (uint8_t*)&ui->set;
    for (uint32_t i = 0; i < n; ++i) s[off + i] = b[i];
    ui->set.magic = was.magic; ui->set.levelled = was.levelled; ui->set.lastMem = was.lastMem; ui->set.lastK = was.lastK;
    ui->set.access = was.access; ui->set.playMode = was.playMode; ui->set.multiMem = was.multiMem;
    if (ui->set.fxGlobal && !was.fxGlobal) {
        /* the global rack, the first time: what's playing now, to start from (as the panel) */
        int empty = 1;
        for (int i = 0; i < 29; ++i) empty &= ui->set.globalFx[i] == 0;
        if (empty) { const uint8_t* own = ui->multi ? ui->mrec + 9 + 11 : ui->rec + 11; copy(ui->set.globalFx, own, 29); }
    }
    if (ui->set.octave != was.octave) ui->octave = (int8_t)clampi((int8_t)ui->set.octave, -3, 3);
    if (ui->h.settings) ui->h.settings(ui->h.user, &ui->set);
    ui->storedFlags |= 16;
    if (ui->set.arpMode != was.arpMode) { build(ui); if (ui->page[(int)ui->mode] >= nPages) ui->page[(int)ui->mode] = 0; }
    ui->dirty = 1;
    return 1;
}
void evkp_ui_select_multi(evkp_ui* ui, int mem, int k)
{
    ui->mmem = (int8_t)clampi(mem, 0, EVKP_MEMS - 1); ui->mk = (int8_t)clampi(k, 0, 15);
    ui->set.multiMem = (uint8_t)(ui->mmem * 16 + ui->mk); ui->storedFlags |= 16;
    if (!ui->multi) setPlayMode(ui, 1); else loadMulti(ui);
}
void evkp_ui_start(evkp_ui* ui, int mem, int k)
{
    ui->mem = (int8_t)clampi(mem, 0, EVKP_MEMS - 1); ui->k = (int8_t)clampi(k, 0, 63);
    if (ui->h.settings) ui->h.settings(ui->h.user, &ui->set);
    loadVoice(ui);
    if (ui->set.playMode) { ui->multi = 1; loadMulti(ui); }
}
int evkp_ui_state(const evkp_ui* ui) { return ui->mem * 64 + ui->k; }
void evkp_ui_message(evkp_ui* ui, const char* title, const char* line, uint32_t ms) { popup(ui, title, line, ms); }

static void openMode(evkp_ui* ui, int m)
{
    if (ui->mode == m && m == EVKP_BTN_HOME) { setPlayMode(ui, !ui->multi); return; }   /* HOME again: voice <-> multi */
    if (ui->mode == m) {
        /* again: on to the next section */
        build(ui);
        const int p = clampi(pageOf(ui), 0, nPages ? nPages - 1 : 0);
        int q = p + 1;
        while (q < nPages && pages[q].title == pages[p].title) ++q;
        ui->page[m] = (int8_t)(q >= nPages ? 0 : q);
    } else {
        ui->mode = (int8_t)m;
        if (m == EVKP_BTN_SAVE) {
            ui->saveCursor = 0;
            fill(ui->saveName, ' ', sizeof ui->saveName);
            if (ui->multi) { ui->saveTo = ui->mk; for (int i = 0; i < 20; ++i) ui->saveName[i] = (char)(ui->mrec[i] >= 32 && ui->mrec[i] < 127 ? ui->mrec[i] : ' '); }
            else { ui->saveTo = ui->k; for (int i = 0; i < 10; ++i) ui->saveName[i] = (char)(ui->rec[1 + i] >= 32 && ui->rec[1 + i] < 127 ? ui->rec[1 + i] : ' '); }
        }
        build(ui);
        if (ui->page[m] >= nPages) ui->page[m] = 0;
    }
    ui->dirty = 1;
}
void evkp_ui_button(evkp_ui* ui, int b, int down)
{
    if (b < 0 || b >= EVKP_BTNS) return;
    ui->dirty = 1;
    if (b == EVKP_BTN_EDIT) {
        if (down) { ui->editHeld = 1; ui->editUsed = 0; }
        else { ui->editHeld = 0; if (!ui->editUsed) openMode(ui, EVKP_BTN_EDIT); }
        return;
    }
    if (b == EVKP_BTN_SAVE) {
        if (down) { ui->saveHeld = 1; ui->saveUsed = 0; ui->saveDownAt = ui->ms; }
        else { ui->saveHeld = 0; if (!ui->saveUsed) openMode(ui, EVKP_BTN_SAVE); }
        return;
    }
    if (b == EVKP_BTN_OCTDOWN || b == EVKP_BTN_OCTUP) {
        const int bit = b == EVKP_BTN_OCTUP ? 2 : 1;
        if (!down) { ui->octHeld &= (int8_t)~bit; return; }
        ui->octHeld |= (int8_t)bit;
        if (ui->mode == EVKP_BTN_SAVE) { if (b == EVKP_BTN_OCTUP) { if (ui->multi) storeMulti(ui); else store(ui); } else openMode(ui, EVKP_BTN_HOME); return; }
        if (ui->mode == EVKP_BTN_EDIT && ui->pendingMode >= 0) { if (b == EVKP_BTN_OCTUP) applyMode(ui, ui->pendingMode); else ui->pendingMode = -1; return; }
        if (ui->octHeld == 3) ui->octave = 0;
        else ui->octave = (int8_t)clampi(ui->octave + (b == EVKP_BTN_OCTUP ? 1 : -1), -3, 3);
        ui->set.octave = (uint8_t)ui->octave; ui->storedFlags |= 16;
        char t[8]; puts_(t, ui->octave);
        popup(ui, "Octave", t, 600);
        return;
    }
    if (b == EVKP_BTN_PLAY) {
        /* (0.9.25) PLAY: a tap turns what the keys play on or off (HOLD before: now one of its kinds); held, its page */
        if (down) { ui->playHeld = 1; ui->playUsed = 0; ui->playDownAt = ui->ms; return; }
        ui->playHeld = 0;
        if (ui->playUsed) return;
        ui->set.arpLatch = (uint8_t)!ui->set.arpLatch; ui->storedFlags |= 16;
        if (ui->h.settings) ui->h.settings(ui->h.user, &ui->set);
        popup(ui, kPlayKinds[clampi(ui->set.arpMode, 0, 4)], ui->set.arpLatch ? (ui->set.arpMode ? "on" : "on: notes sound on") : "off", 700);
        return;
    }
    if (b == EVKP_BTN_GLO) {
        /* (0.9.18) GLO: a press opens it, as before (on letting go); held, the page shown in large type (the knobs
           still turn it) until it's let go */
        if (down) { ui->gloHeld = 1; ui->gloUsed = 0; ui->gloDownAt = ui->ms; }
        else { const int opens = !ui->gloUsed && !ui->bigHold; ui->gloHeld = 0; ui->bigHold = 0; if (opens) openMode(ui, EVKP_BTN_GLO); }
        return;
    }
    if (!down) return;

    if (b == EVKP_BTN_REC) { openMode(ui, EVKP_BTN_REC); return; }   /* (0.9.17) FLOW: the signal's way, and the sound live */
    openMode(ui, b);
}
void evkp_ui_encoder(evkp_ui* ui, int e, int steps)
{
    if (!steps) return;
    ui->dirty = 1;
    if (e == EVKP_ENC_PRESETS) {
        if (ui->mode == EVKP_BTN_SAVE) { ui->saveTo = (int8_t)clampi(ui->saveTo + steps, 0, ui->multi ? 15 : 63); return; }
        if (ui->multi) stepMulti(ui, steps); else stepVoice(ui, steps);
        return;
    }
    build(ui);
    if (ui->gloHeld) ui->gloUsed = 1;
    if (e == EVKP_ENC_SELECT) { ui->page[(int)ui->mode] = (int8_t)clampi(pageOf(ui) + steps, 0, nPages ? nPages - 1 : 0); return; }
    if (e == EVKP_ENC_ALGORITHM && ui->multi) { ui->part = (int8_t)clampi(ui->part + steps, 0, 15); partChanged(ui); return; }
    if (e == EVKP_ENC_ALGORITHM) {
        const uint8_t* r = ui->rec;
        if (!validMode(r[0])) return;
        if (isDrumSet(r)) { ui->drumKey = (int8_t)clampi(ui->drumKey + steps, 0, 60); char t[8]; putNote(t, 36 + ui->drumKey); popup(ui, "Drum key", t, 700); return; }
        const int el = shownElement(ui);
        if (el < 0) return;
        char v[48];
        if (isFm(r, el)) {
            const item it = {&kOpInputs[0], (uint16_t)(elementAt(r, el) + 234), W_VOICE};
            turn(ui, &it, steps); valueText(ui, &it, v); popup(ui, "Algorithm", v, 700);
        } else {
            const item it = {&kWmSource[1], (uint16_t)(elementAt(r, el) + 1), W_VOICE};
            turn(ui, &it, steps); valueText(ui, &it, v); popup(ui, "Wave", v, 700);
        }
        return;
    }
    if (e >= EVKP_ENC_K1 && e <= EVKP_ENC_K4) {
        const int k = e - EVKP_ENC_K1;
        int first, n;
        if (!shownItems(ui, &first, &n)) return;
        if (k < n) {
            turn(ui, &items[first + k], steps);
            if (ui->gloHeld) ui->gloUsed = 1;
            if ((ui->set.access & EVKP_ACCESS_BIGVIEW) && !ui->bigHold) { ui->bigK = (int8_t)k; ui->bigUntil = ui->ms + 1500u; }
        }
    }
}
void evkp_ui_key(evkp_ui* ui, int key, int vel)
{
    if (key < 0 || key >= EVKP_UI_KEYS) return;
    if (ui->editHeld && vel) {
        /* EDIT's layer: the white keys choose what to edit */
        ui->editUsed = 1; ui->dirty = 1;
        const int w = whiteIndex(key), n = elementCount(ui->rec);
        if (ui->multi) { if (w >= 0) { ui->part = (int8_t)w; partChanged(ui); } return; }
        if (isDrumSet(ui->rec)) { ui->drumKey = (int8_t)clampi(noteFor(ui, key) - 36, 0, 60); ui->mode = EVKP_BTN_EDIT; return; }
        if (w == 0) ui->el = -1;
        else if (w >= 1 && w <= n) { ui->el = (int8_t)(w - 1); }
        else if (w >= 5 && w <= 10 && isFm(ui->rec, shownElement(ui))) { if (ui->el < 0) ui->el = (int8_t)shownElement(ui); ui->op = (int8_t)(w - 5); }
        else return;
        if (ui->mode != EVKP_BTN_EDIT && ui->mode != EVKP_BTN_ENV && ui->mode != EVKP_BTN_LFO && ui->mode != EVKP_BTN_SCL && ui->mode != EVKP_BTN_FLT && ui->mode != EVKP_BTN_REC) ui->mode = EVKP_BTN_EDIT;
        build(ui);
        if (ui->page[(int)ui->mode] >= nPages) ui->page[(int)ui->mode] = 0;
        return;
    }
    const int ch = ui->multi ? ui->part : 0;
    if (vel) {
        const int n = noteFor(ui, key), v = velocity(ui, vel);
        if (ui->keyDown[key] && ui->h.note) ui->h.note(ui->h.user, ch, ui->pendingNote[key], 0);
        ui->keyDown[key] = 1; ui->pendingNote[key] = (uint8_t)n;
        if (isDrumSet(ui->rec) && ui->mode == EVKP_BTN_EDIT && ui->el < 0 && !ui->multi) { ui->drumKey = (int8_t)clampi(n - 36, 0, 60); ui->dirty = 1; }
        if (ui->h.note) ui->h.note(ui->h.user, ch, n, v);
    } else if (ui->keyDown[key]) {
        ui->keyDown[key] = 0;
        if (ui->h.note) ui->h.note(ui->h.user, ch, ui->pendingNote[key], 0);
    }
}
void evkp_ui_master(evkp_ui* ui, int v)
{
    v = clampi(v, 0, 127);
    if (ui->set.master == v) return;
    ui->set.master = (uint8_t)v;
    ui->storedFlags |= 16;
    if (ui->h.settings) ui->h.settings(ui->h.user, &ui->set);
    if (ui->mode == EVKP_BTN_HOME || ui->mode == EVKP_BTN_GLO) ui->dirty = 1;
}

static void leds(evkp_ui* ui)
{
    uint8_t* l = ui->leds;
    fill(l, 0, EVKP_UI_LEDS);
    const int m = ui->mode;
    if (m >= 0 && m < EVKP_BTN_PLAY) l[m] = EVKP_LED_ON;
    if (m == EVKP_BTN_REC) l[EVKP_BTN_REC] = EVKP_LED_ON;
    if (ui->editHeld) l[EVKP_BTN_EDIT] = EVKP_LED_ON;
    if (ui->edited && m != EVKP_BTN_SAVE) l[EVKP_BTN_SAVE] = EVKP_LED_BLINK;
    if (ui->octave < 0) l[EVKP_BTN_OCTDOWN] = EVKP_LED_ON;
    if (ui->octave > 0) l[EVKP_BTN_OCTUP] = EVKP_LED_ON;
    if (m == EVKP_BTN_SAVE) { l[EVKP_BTN_OCTUP] = EVKP_LED_BLINK; l[EVKP_BTN_OCTDOWN] = EVKP_LED_DIM; }
    if (m == EVKP_BTN_EDIT && ui->pendingMode >= 0) { l[EVKP_BTN_OCTUP] = EVKP_LED_BLINK; l[EVKP_BTN_OCTDOWN] = EVKP_LED_DIM; }
    if (ui->editHeld && !isDrumSet(ui->rec)) {
        const int n = elementCount(ui->rec), e = shownElement(ui);
        for (int w = 0; w < 11; ++w) {
            const int avail = w == 0 || (w <= n) || (w >= 5 && isFm(ui->rec, e));
            if (!avail) continue;
            const int on = (w == 0 && ui->el < 0) || (w >= 1 && w <= 4 && ui->el == w - 1) || (w >= 5 && ui->el >= 0 && isFm(ui->rec, ui->el) && ui->op == w - 5);
            l[EVKP_BTNS + kWhite[w]] = on ? EVKP_LED_ON : EVKP_LED_DIM;
        }
    } else
        for (int k = 0; k < EVKP_UI_KEYS; ++k) if (ui->keyDown[k]) l[EVKP_BTNS + k] = EVKP_LED_ON;
    if (ui->medited && ui->multi && m != EVKP_BTN_SAVE) l[EVKP_BTN_SAVE] = EVKP_LED_BLINK;
    if (ui->set.arpLatch) { l[EVKP_BTN_PLAY] = EVKP_LED_ON; l[41] = EVKP_LED_ON; }   /* (0.9.25) PLAY on: its light and the transport's */
}
void evkp_ui_battery(evkp_ui* ui, int percent, int raw)
{
    if (ui->battery != percent) { ui->battery = (int16_t)percent; ui->dirty = 1; }
    ui->batteryRaw = (int16_t)raw;
}
void evkp_ui_tick(evkp_ui* ui, uint32_t ms)
{
    const int hadPopup = ui->popup[0][0] && (int32_t)(ui->popupUntil - ui->ms) > 0;
    ui->ms = ms;
    if (ui->mode == EVKP_BTN_REC && ms - ui->flowAt >= 50u) { ui->flowAt = ms; ui->dirty = 1; }   /* (FLOW: 20 pictures a second) */
    if (hadPopup && (int32_t)(ui->popupUntil - ms) <= 0) { ui->popup[0][0] = 0; ui->dirty = 1; }
    if (ui->playHeld && !ui->playUsed && ms - ui->playDownAt >= 400u) { ui->playUsed = 1; if (ui->mode != EVKP_BTN_PLAY) openMode(ui, EVKP_BTN_PLAY); }   /* (0.9.25) */
    if (ui->gloHeld && !ui->bigHold && ms - ui->gloDownAt >= 350u) { ui->bigHold = 1; ui->dirty = 1; }   /* (0.9.18) */
    if (ui->bigK >= 0 && (int32_t)(ui->bigUntil - ms) <= 0) { ui->bigK = -1; ui->dirty = 1; }
    if (ui->saveHeld && !ui->saveUsed && ms - ui->saveDownAt > 700) {
        /* SAVE held: the edits undone */
        ui->saveUsed = 1;
        if (ui->multi && ui->medited) { loadMulti(ui); popup(ui, "Recalled", "back as stored", 900); }
        else if (!ui->multi && ui->edited) { loadVoice(ui); popup(ui, "Recalled", "back as stored", 900); }
    }
    leds(ui);
}
