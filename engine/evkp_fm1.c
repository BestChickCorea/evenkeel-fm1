/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the instrument as one piece (see evkp_fm1.h). */
#include "evkp_fm1.h"

static void copyb(void* d, const void* s, unsigned n) { uint8_t* a = (uint8_t*)d; const uint8_t* b = (const uint8_t*)s; while (n--) *a++ = *b++; }
static void zerob(void* d, unsigned n) { uint8_t* a = (uint8_t*)d; while (n--) *a++ = 0; }
static void lock(evkp_fm1* f, int on) { if (f->lock) f->lock(on); }

/* the effects the rack plays: the global rack when the settings say so, else the voice's or the multi's own */
/* The global rack is one chain for everything: both output groups summed into it (sumGroups), then Modulation 1 ->
   Reverb 1 -> Reverb 2 (the rack's mode 2), with Modulation 2 and the stereo mixes off. */
static uint8_t globalBytes[29];
static const uint8_t* fxFor(evkp_fm1* f, const uint8_t* own)
{
    f->fx.sumGroups = (uint8_t)(f->settings.fxGlobal != 0);
    if (!f->settings.fxGlobal) return own;
    copyb(globalBytes, f->settings.globalFx, 29);
    globalBytes[0] = 2;                          /* mode 2: Mod 1 -> Rev 1 -> Rev 2 */
    globalBytes[8] = 0;                          /* Mod 2: through (group 2 is in group 1 now) */
    globalBytes[27] = globalBytes[28] = 0;       /* no stereo mixes: each unit's balance is the dry and wet */
    return globalBytes;
}
void evkp_fm1_fx_refresh(evkp_fm1* f)
{
    evkp_fx_set(&f->fx, fxFor(f, f->playingMulti ? f->multi.fx : f->voiceOk ? f->voice.fx : 0));
}

/* ---- the panel's host */
static void hostVoice(void* user, const uint8_t* header, uint32_t headerSize, const uint8_t* record, int full)
{
    evkp_fm1* f = (evkp_fm1*)user;
    /* decoded first, outside the lock: the audio goes on meanwhile */
    const int ok = evkp_vf_voice_record(header, headerSize, record, 1376, &f->scratch);
    lock(f, 1);
    if (f->playingMulti) { if (!full) { lock(f, 0); return; } f->playingMulti = 0; f->voiceOk = 0; }   /* back from multi mode */
    if (full || !f->voiceOk || !ok) {
        evkp_arp_stop(&f->arp, &f->synth);
        if (ok) { copyb(&f->voice, &f->scratch, sizeof f->voice); evkp_set_voice(&f->synth, &f->voice); evkp_fx_set(&f->fx, fxFor(f, f->voice.fx)); }
        else { zerob(&f->voice, sizeof f->voice); evkp_set_voice(&f->synth, &f->voice); evkp_fx_set(&f->fx, fxFor(f, 0)); }
        if (!f->settings.fxGlobal) evkp_fx_reset(&f->fx);     /* (the global rack rings on across a change of voice) */
        f->voiceOk = ok;
    } else {
        /* an edit: the voice changes under the notes playing */
        copyb(&f->voice, &f->scratch, sizeof f->voice);
        f->synth.voiceGen++;                    /* (its FM elements work out their inputs again) */
        evkp_fx_set(&f->fx, fxFor(f, f->voice.fx));
    }
    lock(f, 0);
}
/* a multi: its parts' voices from the image it was stored in; the multi's effects for them all */
static void hostMulti(void* user, const uint8_t* image, uint32_t size, const uint8_t* record, int full)
{
    evkp_fm1* f = (evkp_fm1*)user;
    evkp_multi m;
    if (!evkp_vf_multi_record(image, size, record, &m)) return;
    int slot[64]; for (int i = 0; i < 64; ++i) slot[i] = -1;
    int used = 0;
    const int fresh = full || !f->playingMulti;
    if (fresh) { lock(f, 1); evkp_arp_stop(&f->arp, &f->synth); evkp_all_off(&f->synth); }
    for (int p = 0; p < 16; ++p) {
        evkp_multipart* q = &m.parts[p];
        if (q->voice == 0xFFFF || q->voice > 63) continue;
        if (slot[q->voice] < 0) {
            /* (an edit decodes into the voices playing: only a part's own voice can change, and it's the same) */
            if (!evkp_vf_voice(image, size, q->voice, &f->partVoices[used])) { q->voice = 0xFFFF; continue; }
            slot[q->voice] = used++;
        }
        q->voice = (uint16_t)slot[q->voice];
    }
    if (!fresh) lock(f, 1);
    if (fresh) {
        f->multi = m;
        evkp_set_multi(&f->synth, &f->multi, f->partVoices, used);
        evkp_fx_set(&f->fx, fxFor(f, f->multi.fx)); if (!f->settings.fxGlobal) evkp_fx_reset(&f->fx);
        f->playingMulti = 1; f->voiceOk = 0;
    } else {
        f->multi = m;
        for (int p = 0; p < 16; ++p) {
            const evkp_multipart* q = &f->multi.parts[p];
            evkp_part_voice(&f->synth, p, q->voice == 0xFFFF ? 0 : &f->partVoices[q->voice]);
            evkp_part_settings(&f->synth, p, q->volume, q->pan, q->tune, q->noteShift, q->outputs);
        }
        evkp_fx_set(&f->fx, fxFor(f, f->multi.fx));
    }
    lock(f, 0);
}
static void hostNote(void* user, int channel, int note, int vel)
{
    evkp_fm1* f = (evkp_fm1*)user;
    lock(f, 1);
    f->arp.channel = (int8_t)channel;
    if (vel) evkp_arp_note_on(&f->arp, &f->synth, note, vel); else evkp_arp_note_off(&f->arp, &f->synth, note);
    lock(f, 0);
    if (f->noteOut) f->noteOut((vel ? 0x90 : 0x80) | (channel & 15), note & 127, vel & 127);
}
int evkp_fm1_fx_quality_now(const evkp_fm1* f)
{
    const int q = f->settings.fxQuality;
    return q == 3 ? (f->fxAutoLight ? EVKP_FX_LIGHT : EVKP_FX_FULL) : q;
}
static void hostForget(void* user) { evkp_fm1* f = (evkp_fm1*)user; lock(f, 1); evkp_arp_forget(&f->arp); lock(f, 0); }
static void hostSettings(void* user, const evkp_ui_settings* s)
{
    evkp_fm1* f = (evkp_fm1*)user;
    f->settings = *s;
    const float m = (float)s->master / 127.f;
    f->gain = 6.4f * m * m;            /* 0.9.1: 14 dB over the lost 0.9 build's level (1.28 at MASTER 100), the factory voices levelled to it (tools/level_voices.py) and the output limited */
    lock(f, 1);
    if (s->fxQuality != 3) f->fxAutoLight = 0;
    evkp_fx_quality(&f->fx, evkp_fm1_fx_quality_now(f));
    evkp_fm1_fx_refresh(f);                 /* (the global rack switched on or off, or edited) */
    /* (0.9.25) PLAY: what the keys play, on (arpLatch) or straight through */
    int gen = EVKP_GEN_PASS, order = EVKP_ARP_OFF, latch = 0;
    if (s->arpLatch) switch (s->arpMode) {
        case 0: latch = 1; break;                                                      /* Hold */
        case 1: gen = EVKP_GEN_ARP; order = EVKP_ARP_UP + (s->seqClick & 7) % 5; latch = (s->seqClick >> 4) & 1; break;
        case 2: gen = EVKP_GEN_TURING; break;
        case 3: gen = EVKP_GEN_MARKOV; break;
        case 4: gen = EVKP_GEN_CHORDS; break;
        default: break;
    }
    evkp_arp_set(&f->arp, &f->synth, order, s->arpRate, s->arpOct ? s->arpOct : 1, (float)(s->arpBpm ? s->arpBpm : 120),
                 (float)(s->seqGate >= 5 ? s->seqGate : 50) / 100.f, latch);
    /* (0.9.27) the beat's tempo: MIDI clock's while it comes, else PLAY's */
    if (f->clkBpm > 0.f) f->arp.bpm = f->clkBpm < 40.f ? 40.f : f->clkBpm > 240.f ? 240.f : f->clkBpm;
    evkp_set_tempo(&f->synth, f->clkBpm > 0.f ? f->clkBpm : (float)(s->arpBpm ? s->arpBpm : 120));
    evkp_arp_gen(&f->arp, &f->synth, gen, gen == EVKP_GEN_CHORDS && !s->seqAmount ? 1 : s->seqAmount, s->seqJob & 15, s->seqJob >> 4, s->seqRecMode, s->seqPattern);
    lock(f, 0);
}
static void hostStored(void* user, int what) { (void)user; (void)what; }

void evkp_fm1_clock(evkp_fm1* f, int st, uint32_t ms)
{
    if (!st) {                                  /* the clock gone quiet: PLAY's tempo again */
        if (f->clkBpm > 0.f && ms - f->clkLast > 500u) { f->clkBpm = 0.f; f->clkN = 0; hostSettings(f, &f->settings); }
        return;
    }
    if (st == 0xFA) { f->clkTicks = 0; f->clkRun = 1; lock(f, 1); evkp_set_beat(&f->synth, 0, 0.f); lock(f, 0); return; }
    if (st == 0xFB) { f->clkRun = 1; return; }
    if (st == 0xFC) { f->clkRun = 0; return; }
    if (st != 0xF8) return;
    if (ms - f->clkLast > 500u) f->clkN = 0;    /* (a new stream: its first beat measured afresh) */
    f->clkLast = ms;
    float bpm = 0.f;
    if (f->clkN >= 24 && ms != f->clkAt[f->clkPos]) bpm = 60000.f / (float)(ms - f->clkAt[f->clkPos]);   /* (24 ticks: one beat) */
    f->clkAt[f->clkPos] = ms; f->clkPos = (uint8_t)((f->clkPos + 1) % 24);
    if (f->clkN < 24) ++f->clkN;
    lock(f, 1);
    if (bpm >= 20.f && bpm <= 300.f) {
        const int was = f->clkBpm > 0.f;
        f->clkBpm = was ? f->clkBpm + (bpm - f->clkBpm) * 0.25f : bpm;
        evkp_set_tempo(&f->synth, f->clkBpm);
        f->arp.bpm = f->clkBpm < 40.f ? 40.f : f->clkBpm > 240.f ? 240.f : f->clkBpm;
    }
    if (f->clkRun) {                            /* the beat drawn towards the ticks' (a jump if far off) */
        ++f->clkTicks;
        const uint32_t wW = f->clkTicks / 24u; const float wF = (float)(f->clkTicks % 24u) / 24.f;
        const float d = (float)(int32_t)(wW - f->synth.beatW) + (wF - f->synth.beatF);
        if (d > 1.f || d < -1.f) evkp_set_beat(&f->synth, wW, wF); else evkp_beat_add(&f->synth, d * 0.5f);
    }
    lock(f, 0);
}

void evkp_fm1_init(evkp_fm1* f, float sr, const uint8_t* rom, uint32_t romBytes, uint8_t* const images[3], const uint32_t sizes[3], uint16_t* fb)
{
    void (*keep)(int) = f->lock;
    zerob(f, sizeof *f);
    f->lock = keep;
    f->gain = f->gainNow = 0.8f;
    evkp_init(&f->synth, sr, rom, romBytes);
    evkp_fx_init(&f->fx, sr);
    evkp_arp_init(&f->arp, sr);
    evkp_set_limits(&f->synth, 16, 16);
    evkp_ui_host h;
    zerob(&h, sizeof h);
    for (int m = 0; m < EVKP_MEMS; ++m) { h.images[m] = images[m]; h.sizes[m] = sizes[m]; }
    h.rom = rom; h.romBytes = romBytes;
    h.scope = f->scope; h.scopeAt = &f->scopeAt;
    h.user = f; h.voice = hostVoice; h.multi = hostMulti; h.note = hostNote; h.settings = hostSettings; h.forget = hostForget; h.stored = hostStored;
    evkp_ui_init(&f->ui, &h, fb, 0);
    f->settings = f->ui.set;
}
void evkp_fm1_rom_tail(evkp_fm1* f, const uint8_t* tail, uint32_t split) { lock(f, 1); evkp_set_rom_tail(&f->synth, tail, split); lock(f, 0); }
/* (0.9.19) a swapped wave ROM (0: the built-in one again): what plays stops first, since its waves are going */
void evkp_fm1_rom_swap(evkp_fm1* f, const uint8_t* swap, uint32_t bytes, const char* names)
{
    lock(f, 1);
    evkp_all_off(&f->synth);
    evkp_set_rom_swap(&f->synth, swap, bytes);
    f->ui.h.rom = f->synth.romSwap ? f->synth.romSwap : f->synth.rom;
    f->ui.h.romBytes = f->synth.romSwap ? f->synth.romSwapBytes : f->synth.romBytes;
    f->ui.h.waveNames = f->synth.romSwap ? names : 0;
    f->ui.dirty = 1;
    lock(f, 0);
}
void evkp_fm1_settings(evkp_fm1* f, const evkp_ui_settings* given)
{
    evkp_ui_settings m = *given;
    if (!evkp_ui_settings_migrate(&m)) return;
    const evkp_ui_settings* s = &m;
    f->ui.set = *s; f->ui.octave = (int8_t)s->octave;
    f->ui.mmem = (int8_t)(s->multiMem / 16 % EVKP_MEMS); f->ui.mk = (int8_t)(s->multiMem % 16);
    if (f->ui.set.seqGate < 5) f->ui.set.seqGate = 50;
    f->ui.set.arpLatch = 0; m.arpLatch = 0;    /* (PLAY starts off at power-on; its kind stays as chosen) */
    hostSettings(f, s); f->ui.dirty = 1;
}
void evkp_fm1_start(evkp_fm1* f, int state)
{
    evkp_ui_start(&f->ui, state / 64 % EVKP_MEMS, state % 64);
}

/* MIDI in (TRS or USB), as the settings say: the receive channel (or all), notes through the arpeggiator; in multi
   mode each channel plays its part */
void evkp_fm1_midi(evkp_fm1* f, int st, int d1, int d2)
{
    const evkp_ui_settings* u = &f->settings;
    const int type = st & 0xF0, ch = st & 15;
    if (u->rxCh && ch != u->rxCh - 1) return;
    if (type == 0xC0) { if (u->progChange && !f->ui.multi) evkp_ui_start(&f->ui, f->ui.mem, d1 & 63); return; }
    lock(f, 1);
    switch (type) {
        case 0x90: if (u->notesRx == 0) { f->arp.channel = (int8_t)ch; if (d2) evkp_arp_note_on(&f->arp, &f->synth, d1, d2); else evkp_arp_note_off(&f->arp, &f->synth, d1); } break;
        case 0x80: if (u->notesRx == 0) { f->arp.channel = (int8_t)ch; evkp_arp_note_off(&f->arp, &f->synth, d1); } break;
        case 0xB0: evkp_midi_controller(&f->synth, ch, d1 == u->wheel2Cc ? 13 : d1, d2); break;
        case 0xD0: evkp_midi_pressure(&f->synth, ch, d1); break;
        case 0xE0: evkp_midi_pitch_bend(&f->synth, ch, d1 | d2 << 7); break;
        default: break;
    }
    lock(f, 0);
}

void evkp_fm1_render_voices(evkp_fm1* f, float* const g[4], int n)
{
    if (n > EVKP_FM1_BLOCK) n = EVKP_FM1_BLOCK;
    evkp_arp_render_groups(&f->arp, &f->synth, g, n);     /* (the mode off: the whole block in one render) */
}
/* The output's dynamics (0.9.1), after the master gain, in runs of 16: the run's peak first, so the gain is down
 * before the peak passes (16 samples of look at no delay). Glue: 3:1 above 0.35 (9 dB under full scale) with 3 dB
 * back, softly (the level followed with a 5 ms attack, 150 ms release); the limiter: never past 1.8 (the codec clips at
 * 2), down at once, back over 80 ms. A few dozen operations a run. */
static float lg2f(float x) { union { float f; uint32_t i; } u = {x}; const float e = (float)((int)((u.i >> 23) & 255) - 128); u.i = (u.i & 0x007FFFFFu) | 0x3F800000u; return e + (-0.34484843f * u.f + 2.02466578f) * u.f - 0.67487759f; }
static float ex2f(float x) { if (x < -60.f) return 0.f; const float fl = (float)(int)(x < 0 ? x - 1.f : x), fr = x - fl; union { float f; uint32_t i; } u; u.i = (uint32_t)((int)fl + 127) << 23; return u.f * (1.f + fr * (0.6960656f + fr * (0.2244544f + fr * 0.0794776f))); }
static void dynamics(evkp_fm1* f, float* L, float* R, int n)
{
    const int mode = f->settings.output;
    if (mode >= 2) return;
    for (int o = 0; o < n; o += 16) {
        const int m = n - o < 16 ? n - o : 16;
        float pk = 0.f;
        for (int i = o; i < o + m; ++i) { const float a = L[i] < 0 ? -L[i] : L[i], b = R[i] < 0 ? -R[i] : R[i]; if (a > pk) pk = a; if (b > pk) pk = b; }
        float target = 1.f;
        if (mode == 1) {
            f->dynEnv += (pk - f->dynEnv) * (pk > f->dynEnv ? 0.077f : 0.0024f);   /* (16 samples: 5 ms up, 150 ms down) */
            if (f->dynEnv > 0.35f) target = ex2f((lg2f(0.35f) - lg2f(f->dynEnv)) * (2.f / 3.f));
            target *= 1.41f;
        }
        if (pk * target > 1.8f) target = 1.8f / pk;                 /* the limiter */
        const float g0 = f->dynGain > 0.f ? f->dynGain : target;
        float g, dg;
        if (target < g0) { g = target; dg = 0.f; }                  /* down at once (the whole run: its peak is in it) */
        else { g = g0; dg = (target - g0) * (mode == 1 ? 0.05f : 0.0122f) / (float)m; }   /* back up: glue 20 runs, limiter 80 ms */
        for (int i = o; i < o + m; ++i) { g += dg; L[i] *= g; R[i] *= g; }
        f->dynGain = g;
    }
}
void evkp_fm1_render_fx(evkp_fm1* f, const float* const g[4], float* outL, float* outR, int n)
{
    if (n > EVKP_FM1_BLOCK) n = EVKP_FM1_BLOCK;
    if (f->fxBypass) for (int i = 0; i < n; ++i) { outL[i] = g[0][i] + g[2][i]; outR[i] = g[1][i] + g[3][i]; }
    else evkp_fx_process(&f->fx, g, outL, outR, n);
    const float target = f->gain, step = (target - f->gainNow) / (float)n;
    for (int i = 0; i < n; ++i) { f->gainNow += step; outL[i] *= f->gainNow; outR[i] *= f->gainNow; }
    f->gainNow = target;
    dynamics(f, outL, outR, n);
    /* (0.9.17) FLOW's live picture: every second sample, mono */
    uint32_t at = f->scopeAt;
    for (int i = (int)(f->scopePhase & 1u); i < n; i += 2) {
        float v = (outL[i] + outR[i]) * 16383.f;
        v = v > 32767.f ? 32767.f : v < -32767.f ? -32767.f : v;
        f->scope[at % EVKP_SCOPE_N] = (int16_t)v; ++at;
    }
    f->scopePhase += (uint32_t)n;
    f->scopeAt = at;
}
void evkp_fm1_render(evkp_fm1* f, int n)
{
    if (n > EVKP_FM1_BLOCK) n = EVKP_FM1_BLOCK;
    float* const g[4] = {f->groups[0], f->groups[1], f->groups[2], f->groups[3]};
    evkp_fm1_render_voices(f, g, n);
    evkp_fm1_render_fx(f, (const float* const*)g, f->outL, f->outR, n);
}

void evkp_fm1_widen_internal(uint8_t* internal)
{
    static uint8_t rec[1376];
    for (int k = 63; k >= 0; --k) {
        const uint32_t at = evkp_vf_record_offset(EVKP_VF_IMAGE, k), n = evkp_vf_record_size(EVKP_VF_IMAGE, k);
        evkp_ui_widen(internal + at, n, rec);
        copyb(internal + evkp_vf_record_offset(EVKP_VF_WIDE, k), rec, 1376);
    }
}
void evkp_fm1_empty_slots(uint8_t* internal, int from, int n)
{
    for (int k = from; k < from + n && k < 64; ++k) {
        uint8_t* r = internal + evkp_vf_record_offset(EVKP_VF_WIDE, k);
        zerob(r, 1376);
        r[0] = 0xFF; copyb(r + 1, "Empty     ", 10);
    }
}

int evkp_fm1_fix_sustain_voice(uint8_t* r, uint32_t size)
{
    static const char* const kLayout[10] = {"F", "FF", "FFFF", "F", "FF", "W", "WW", "WWWW", "FW", "FFWW"};
    if (r[0] > 9) return 0;                                    /* (a drum set or an empty slot) */
    const char* l = kLayout[r[0]];
    int at = size > 720u ? 102 : 84, n = 0;                    /* (bank D's and Internal's wide records: four switch blocks) */
    for (int e = 0; l[e]; ++e) {
        if (l[e] == 'F') for (int o = 0; o < 6; ++o) {
            uint8_t* op = r + at + 39 * o;                     /* R1-R4 at 0-3, L1-L4 at 6-9 */
            if (op[3] == 63 && op[9] == 63 && op[8] < 63) { op[9] = op[8]; ++n; }
        }
        at += l[e] == 'F' ? 313 : 99;
    }
    return n;
}
int evkp_fm1_fix_sustain_internal(uint8_t* internal, uint32_t internalSize, const uint8_t* const presets[2], const uint32_t presetSizes[2])
{
    int done = 0;
    for (int k = 0; k < 64; ++k) {
        const uint32_t sz = evkp_vf_record_size(internalSize, k);
        uint8_t* r = internal + evkp_vf_record_offset(internalSize, k);
        if (r[0] > 9) continue;
        int copyOf = 0;
        for (int b = 0; b < 2 && !copyOf; ++b) {
            if (!presets[b]) continue;
            for (int j = 0; j < 64 && !copyOf; ++j) {
                const uint8_t* q = presets[b] + evkp_vf_record_offset(presetSizes[b], j);
                int same = q[0] == r[0];
                for (int i = 1; i <= 10 && same; ++i) same = q[i] == r[i];
                copyOf = same;
            }
        }
        if (copyOf && evkp_fm1_fix_sustain_voice(r, sz)) ++done;
    }
    return done;
}

int evkp_fm1_relevel_internal(uint8_t* internal, uint32_t internalSize, const uint8_t* const presets[2], const uint32_t presetSizes[2])
{
    static const int8_t kElements[10] = {1, 2, 4, 1, 2, 1, 2, 4, 2, 4};       /* by voice mode (10: a drum set) */
    int done = 0;
    for (int k = 0; k < 64; ++k) {
        uint8_t* r = internal + evkp_vf_record_offset(internalSize, k);
        const int mode = r[0];
        if (mode > 10) continue;
        for (int b = 0; b < 2; ++b) {
            if (!presets[b]) continue;
            int found = -1;
            for (int j = 0; j < 64 && found < 0; ++j) {
                const uint8_t* q = presets[b] + evkp_vf_record_offset(presetSizes[b], j);
                int same = q[0] == mode;
                for (int i = 1; i <= 10 && same; ++i) same = q[i] == r[i];
                if (same) found = j;
            }
            if (found < 0) continue;
            const uint8_t* q = presets[b] + evkp_vf_record_offset(presetSizes[b], found);
            r[63] = q[63];
            if (mode == 10) for (int i = 0; i < 61; ++i) r[66 + 7 * i + 3] = q[66 + 7 * i + 3];
            else for (int i = 0; i < kElements[mode]; ++i) r[66 + 9 * i] = q[66 + 9 * i];
            ++done;
            break;
        }
    }
    return done;
}
