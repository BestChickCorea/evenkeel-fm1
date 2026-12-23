/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - what the keys play (see evkp_arp.h). */
#include "evkp_arp.h"

static const float stepBeats[EVKP_ARP_RATES] = { 1.f, 0.5f, 1.f / 3.f, 0.25f, 1.f / 6.f, 0.125f };
static const uint16_t kScales[EVKP_SCALES] = { 0xFFF, 0xAB5, 0x5AD, 0x6AD, 0x6B5, 0x295, 0x4A9, 0x4E9, 0x9AD, 0x555 };
/* the chords' intervals (0xFF ends), after "none" */
static const uint8_t kChords[EVKP_CHORDS - 1][5] = { {0, 4, 7, 0xFF}, {0, 3, 7, 0xFF}, {0, 4, 7, 10, 0xFF}, {0, 4, 7, 11, 0xFF},
    {0, 3, 7, 10, 0xFF}, {0, 2, 7, 0xFF}, {0, 5, 7, 0xFF}, {0, 7, 12, 0xFF}, {0, 12, 0xFF} };

void evkp_arp_init(evkp_arp* a, float sampleRate)
{
    uint8_t* b = (uint8_t*)a; for (unsigned i = 0; i < sizeof *a; ++i) b[i] = 0;
    a->mode = EVKP_ARP_OFF; a->rate = EVKP_ARP_16; a->octaves = 1; a->latch = 0; a->channel = 0;
    a->bpm = 120.f; a->gate = 0.5f;
    a->sr = sampleRate;
    a->pos = 0; a->dir = 1; a->playing = -1;
    a->rng = 0x2545F491u;
    a->gen = EVKP_GEN_PASS; a->scale = 1; a->change = 10; a->length = 8; a->root = 48; a->playVel = 100; a->last = 48;
    a->reg = 0x5A3C; a->prevPc = -1;
}
static uint32_t rnd(evkp_arp* a) { a->rng = a->rng * 1664525u + 1013904223u; return a->rng >> 8; }
static int stepped(const evkp_arp* a) { return a->gen == EVKP_GEN_ARP || a->gen == EVKP_GEN_TURING || a->gen == EVKP_GEN_MARKOV; }

/* the scale's degrees from its key, ascending (semitones 0-11) -> how many */
static int degrees(int scale, uint8_t* out)
{
    const uint16_t m = kScales[scale >= 0 && scale < EVKP_SCALES ? scale : 0];
    int n = 0;
    for (int k = 0; k < 12; ++k) if ((m >> k) & 1) out[n++] = (uint8_t)k;
    return n;
}
int evkp_arp_chord(int chord, int scale, int key, int note, uint8_t* out)
{
    int n = 0;
    if (chord <= 0 || chord >= EVKP_CHORDS) { out[0] = (uint8_t)note; return 1; }
    if (chord >= EVKP_CHORD_SCALE3) {
        /* the scale's own chord on the key's degree (a key off the scale: the degree below it), thirds stacked */
        uint8_t d[12];
        const int c = degrees(scale, d), rel = ((note - key) % 12 + 12) % 12;
        int i = 0;
        while (i + 1 < c && d[i + 1] <= rel) ++i;
        const int base = note - rel + d[i];
        for (int k = 0; k < (chord == EVKP_CHORD_SCALE4 ? 4 : 3); ++k) {
            const int j = i + 2 * k, v = base - d[i] + 12 * (j / c) + d[j % c];
            if (v >= 0 && v <= 127) out[n++] = (uint8_t)v;
        }
        return n;
    }
    for (const uint8_t* p = kChords[chord - 1]; *p != 0xFF; ++p) if (note + *p <= 127) out[n++] = (uint8_t)(note + *p);
    return n;
}

static int isDown(const evkp_arp* a, int n) { return (a->down[(n >> 5) & 3] >> (n & 31)) & 1u; }
static void setDown(evkp_arp* a, int n, int on) { const uint32_t b = 1u << (n & 31); if (on) a->down[(n >> 5) & 3] |= b; else a->down[(n >> 5) & 3] &= ~b; }
/* hold (the mode off): let go of the held notes, all of them or only those whose keys are up */
static void releaseHeld(evkp_arp* a, evkp_synth* s, int all)
{
    int k = 0;
    for (int i = 0; i < a->numHeld; ++i) {
        if (!all && isDown(a, a->held[i])) { a->held[k] = a->held[i]; a->heldVel[k] = a->heldVel[i]; a->heldCh[k] = a->heldCh[i]; ++k; continue; }
        evkp_midi_note_off(s, a->heldCh[i], a->held[i]);
    }
    a->numHeld = (int8_t)k;
}
static void silence(evkp_arp* a, evkp_synth* s)
{
    if (a->playing >= 0) evkp_midi_note_off(s, a->channel, a->playing);
    a->playing = -1;
}
static void releaseChords(evkp_arp* a, evkp_synth* s)
{
    for (int i = 0; i < a->numChords; ++i)
        for (int k = 0; k < EVKP_ARP_CHORD && a->chordNotes[i][k] != 0xFF; ++k) evkp_midi_note_off(s, a->channel, a->chordNotes[i][k]);
    a->numChords = 0;
}

void evkp_arp_stop(evkp_arp* a, evkp_synth* s)
{
    silence(a, s);
    releaseChords(a, s);
    if (a->gen == EVKP_GEN_PASS || a->gen == EVKP_GEN_MARKOV) releaseHeld(a, s, 1);
    a->numHeld = a->keysDown = 0;
    for (int i = 0; i < 4; ++i) a->down[i] = 0;
}

void evkp_arp_set(evkp_arp* a, evkp_synth* s, int mode, int rate, int octaves, float bpm, float gate, int latch)
{
    mode = mode < 0 ? 0 : mode >= EVKP_ARP_MODES ? EVKP_ARP_MODES - 1 : mode;
    if (a->gen == EVKP_GEN_PASS || a->gen == EVKP_GEN_ARP) {
        const int gen = mode == EVKP_ARP_OFF ? EVKP_GEN_PASS : EVKP_GEN_ARP;
        if (gen != a->gen) {
            /* on or off: the keys held carry over, what was sounding stops (the next step, or the next key, starts again) */
            if (a->gen == EVKP_GEN_PASS) releaseHeld(a, s, 1);
            else silence(a, s);
            a->pos = 0; a->dir = 1; a->untilStep = 0;
            if (gen == EVKP_GEN_PASS) a->numHeld = 0;
            a->gen = (int8_t)gen;
        }
    }
    a->mode = (int8_t)mode;
    a->rate = (int8_t)(rate < 0 ? 0 : rate >= EVKP_ARP_RATES ? EVKP_ARP_RATES - 1 : rate);
    a->octaves = (int8_t)(octaves < 1 ? 1 : octaves > 4 ? 4 : octaves);
    a->bpm = bpm < 40.f ? 40.f : bpm > 240.f ? 240.f : bpm;
    a->gate = gate < 0.05f ? 0.05f : gate > 1.f ? 1.f : gate;
    if (a->gen == EVKP_GEN_PASS) { if (!latch && a->latch) releaseHeld(a, s, 0); }   /* hold off: what isn't still pressed stops */
    else if (!latch && a->latch && a->keysDown == 0) a->numHeld = 0;
    a->latch = (int8_t)(latch != 0);
}
void evkp_arp_gen(evkp_arp* a, evkp_synth* s, int gen, int chord, int scale, int key, int change, int length)
{
    gen = gen < 0 || gen >= EVKP_GENS ? EVKP_GEN_PASS : gen;
    if (gen != a->gen) {
        /* another kind: everything sounding stops, the keys start afresh */
        evkp_arp_stop(a, s);
        a->gen = (int8_t)gen; a->pos = 0; a->dir = 1; a->untilStep = 0;
    }
    a->chord = (int8_t)(chord < 0 ? 0 : chord >= EVKP_CHORDS ? 0 : chord);
    a->scale = (int8_t)(scale < 0 || scale >= EVKP_SCALES ? 0 : scale);
    a->key = (int8_t)(((key % 12) + 12) % 12);
    a->change = (int8_t)(change < 0 ? 0 : change > 100 ? 100 : change);
    a->length = (int8_t)(length < 2 ? 2 : length > 16 ? 16 : length);
}
void evkp_arp_forget(evkp_arp* a) { for (int i = 0; i < 12; ++i) for (int k = 0; k < 12; ++k) a->learned[i][k] = 0; a->prevPc = -1; }

/* a key held, in the order played (arp, Turing: which keys; Markov: those that sound) */
static void hold(evkp_arp* a, int note, int vel)
{
    if (a->latch && a->keysDown == 0 && a->gen == EVKP_GEN_ARP) a->numHeld = 0;   /* latched, every key let go: a new chord */
    ++a->keysDown;
    for (int i = 0; i < a->numHeld; ++i) if (a->held[i] == note) { a->heldVel[i] = (uint8_t)vel; return; }
    if (a->numHeld >= EVKP_ARP_HELD) {   /* full: the oldest goes */
        for (int i = 1; i < a->numHeld; ++i) { a->held[i - 1] = a->held[i]; a->heldVel[i - 1] = a->heldVel[i]; }
        --a->numHeld;
    }
    a->held[a->numHeld] = (uint8_t)note; a->heldVel[a->numHeld] = (uint8_t)vel; ++a->numHeld;
}
static void unhold(evkp_arp* a, int note)
{
    if (a->keysDown > 0) --a->keysDown;
    if (a->latch && a->gen == EVKP_GEN_ARP) return;
    for (int i = 0; i < a->numHeld; ++i)
        if (a->held[i] == note) {
            for (int k = i + 1; k < a->numHeld; ++k) { a->held[k - 1] = a->held[k]; a->heldVel[k - 1] = a->heldVel[k]; }
            --a->numHeld;
            break;
        }
}
static void setRoot(evkp_arp* a, int note)
{
    int r = note;
    for (int i = 0; i < a->numHeld; ++i) if (a->held[i] < r) r = a->held[i];
    a->root = (int8_t)r;
}

void evkp_arp_note_on(evkp_arp* a, evkp_synth* s, int note, int vel)
{
    if (vel <= 0) { evkp_arp_note_off(a, s, note); return; }
    switch (a->gen) {
    case EVKP_GEN_PASS:
        if (a->latch) {
            /* hold: the first key after all were let go starts a new chord, the old one stops */
            if (a->keysDown == 0) releaseHeld(a, s, 1);
            int at = -1;
            for (int i = 0; i < a->numHeld; ++i) if (a->held[i] == note && a->heldCh[i] == (uint8_t)a->channel) at = i;
            if (at >= 0) evkp_midi_note_off(s, a->channel, note);          /* (pressed again while held: once more) */
            else {
                if (a->numHeld >= EVKP_ARP_HELD) {   /* full: the oldest stops */
                    evkp_midi_note_off(s, a->heldCh[0], a->held[0]);
                    for (int i = 1; i < a->numHeld; ++i) { a->held[i - 1] = a->held[i]; a->heldVel[i - 1] = a->heldVel[i]; a->heldCh[i - 1] = a->heldCh[i]; }
                    --a->numHeld;
                }
                at = a->numHeld++;
                a->held[at] = (uint8_t)note; a->heldCh[at] = (uint8_t)a->channel;
            }
            a->heldVel[at] = (uint8_t)vel;
        }
        if (!isDown(a, note)) { setDown(a, note, 1); ++a->keysDown; }
        evkp_midi_note_on(s, a->channel, note, vel);
        return;
    case EVKP_GEN_ARP:
        hold(a, note, vel);
        if (a->numHeld == 1) { a->pos = 0; a->dir = 1; a->untilStep = 0; }  /* the first key starts at once */
        return;
    case EVKP_GEN_TURING:
        hold(a, note, vel); setRoot(a, note); a->playVel = (int8_t)vel;
        return;
    case EVKP_GEN_MARKOV: {
        /* it sounds, and is learned: this pitch class after the last one played */
        const int pc = note % 12;
        if (a->prevPc >= 0) {
            uint8_t* row = a->learned[(int)a->prevPc];
            if (row[pc] == 255) for (int k = 0; k < 12; ++k) row[k] >>= 1;
            ++row[pc];
        }
        a->prevPc = (int8_t)pc;
        hold(a, note, vel); setRoot(a, note); a->playVel = (int8_t)vel; a->last = (int8_t)note;
        evkp_midi_note_on(s, a->channel, note, vel);
        return;
    }
    case EVKP_GEN_CHORDS: {
        if (a->numChords >= EVKP_ARP_HELD) return;
        uint8_t ns[EVKP_ARP_CHORD];
        const int n = evkp_arp_chord(a->chord ? a->chord : 1, a->scale, a->key, note, ns);
        const int at = a->numChords++;
        a->chordKey[at] = (uint8_t)note;
        for (int k = 0; k < EVKP_ARP_CHORD; ++k) a->chordNotes[at][k] = k < n ? ns[k] : 0xFF;
        for (int k = 0; k < n; ++k) evkp_midi_note_on(s, a->channel, ns[k], vel);
        return;
    }
    default: return;
    }
}

void evkp_arp_note_off(evkp_arp* a, evkp_synth* s, int note)
{
    switch (a->gen) {
    case EVKP_GEN_PASS:
        if (isDown(a, note)) { setDown(a, note, 0); if (a->keysDown > 0) --a->keysDown; }
        if (a->latch) for (int i = 0; i < a->numHeld; ++i) if (a->held[i] == note && a->heldCh[i] == (uint8_t)a->channel) return;   /* held: sounds on */
        evkp_midi_note_off(s, a->channel, note);
        return;
    case EVKP_GEN_ARP:
        unhold(a, note);
        if (a->numHeld == 0) silence(a, s);
        return;
    case EVKP_GEN_TURING: unhold(a, note); return;
    case EVKP_GEN_MARKOV: unhold(a, note); evkp_midi_note_off(s, a->channel, note); return;
    case EVKP_GEN_CHORDS:
        for (int i = 0; i < a->numChords; ++i)
            if (a->chordKey[i] == note) {
                for (int k = 0; k < EVKP_ARP_CHORD && a->chordNotes[i][k] != 0xFF; ++k) evkp_midi_note_off(s, a->channel, a->chordNotes[i][k]);
                for (int j = i + 1; j < a->numChords; ++j) { a->chordKey[j - 1] = a->chordKey[j]; for (int k = 0; k < EVKP_ARP_CHORD; ++k) a->chordNotes[j - 1][k] = a->chordNotes[j][k]; }
                --a->numChords;
                return;
            }
        return;
    default: return;
    }
}

/* the arpeggiator's notes: the held ones (each a chord, if one is set; at most 32), sorted for up, down, up-down */
static int arpNotes(const evkp_arp* a, uint8_t* out, uint8_t* vel)
{
    int n = 0;
    for (int i = 0; i < a->numHeld; ++i) {
        uint8_t c[EVKP_ARP_CHORD];
        const int m = evkp_arp_chord(a->chord, a->scale, a->key, a->held[i], c);
        for (int k = 0; k < m && n < 32; ++k) {
            int dup = 0;
            for (int j = 0; j < n; ++j) dup |= out[j] == c[k];
            if (!dup) { out[n] = c[k]; vel[n] = a->heldVel[i]; ++n; }
        }
    }
    if (a->mode != EVKP_ARP_PLAYED && a->mode != EVKP_ARP_RANDOM)
        for (int i = 1; i < n; ++i)
            for (int k = i; k > 0 && out[k - 1] > out[k]; --k) {
                uint8_t t = out[k]; out[k] = out[k - 1]; out[k - 1] = t;
                t = vel[k]; vel[k] = vel[k - 1]; vel[k - 1] = t;
            }
    return n;
}
/* the arpeggiator's next note; -1 none */
static int arpStep(evkp_arp* a, int* vel)
{
    uint8_t ns[32], vs[32];
    const int n = arpNotes(a, ns, vs);
    if (!n) return -1;
    const int len = n * a->octaves;
    int i;
    if (a->mode == EVKP_ARP_RANDOM) i = (int)(rnd(a) % (uint32_t)len);
    else if (a->mode == EVKP_ARP_DOWN) { if (a->pos >= len) a->pos = 0; i = len - 1 - a->pos; ++a->pos; }
    else if (a->mode == EVKP_ARP_UPDOWN) {
        /* up then down, the ends not repeated */
        if (len == 1) i = 0;
        else {
            if (a->pos >= len) a->pos = len - 1;
            if (a->pos < 0) a->pos = 0;
            i = a->pos;
            if (a->dir > 0 && a->pos == len - 1) a->dir = -1;
            else if (a->dir < 0 && a->pos == 0) a->dir = 1;
            a->pos += a->dir;
        }
    } else { if (a->pos >= len) a->pos = 0; i = a->pos; ++a->pos; }
    const int k = i % n, oct = i / n;
    int nn = ns[k] + 12 * oct;
    while (nn > 127) nn -= 12;
    *vel = vs[k];
    return nn;
}
/* the Turing machine: the loop turned one step (its outgoing bit over, by chance), read as a note of the scale */
static int turingStep(evkp_arp* a, int* vel)
{
    const int L = a->length;
    const uint32_t mask = (1u << L) - 1u;
    uint32_t r = a->reg & mask, b = (r >> (L - 1)) & 1u;
    if ((int)(rnd(a) % 100u) < a->change) b ^= 1u;
    r = ((r << 1) | b) & mask;
    a->reg = (uint16_t)r;
    const uint32_t v = L >= 8 ? (r & 0xFFu) : r * 255u / mask;            /* 0-255 */
    uint8_t d[12];
    const int c = degrees(a->scale, d), total = c * a->octaves;
    const int idx = (int)(v * (uint32_t)total / 256u);
    const int base = a->root - ((a->root - a->key) % 12 + 12) % 12;      /* the key's note at or below the root */
    int nn = base + 12 * (idx / c) + d[idx % c];
    while (nn > 127) nn -= 12;
    while (nn < 0) nn += 12;
    *vel = a->playVel;
    return nn;
}
/* Markov: the next pitch class from what followed the last one (by chance any of the scale), the octave nearest */
static int markovStep(evkp_arp* a, int* vel)
{
    const int last = a->last, pc0 = ((last % 12) + 12) % 12;
    const uint8_t* row = a->learned[pc0];
    uint32_t sum = 0;
    for (int k = 0; k < 12; ++k) sum += row[k];
    int pc = -1;
    if (sum && (int)(rnd(a) % 100u) >= a->change) {
        uint32_t r = rnd(a) % sum;
        for (int k = 0; k < 12; ++k) { if (r < row[k]) { pc = k; break; } r -= row[k]; }
    }
    if (pc < 0) { uint8_t d[12]; const int c = degrees(a->scale, d); pc = (a->key + d[rnd(a) % (uint32_t)c]) % 12; }
    const int lo = a->root - 6 * a->octaves, hi = a->root + 6 * a->octaves + 1;   /* (around where you play) */
    int best = -1;
    for (int n = lo < 0 ? 0 : lo; n < hi && n <= 127; ++n)
        if (n % 12 == pc && (best < 0 || (n > last ? n - last : last - n) < (best > last ? best - last : last - best))) best = n;
    if (best < 0) best = (lo < 0 ? 0 : lo) + ((pc - (lo < 0 ? 0 : lo) % 12) + 12) % 12;
    a->last = (int8_t)best;
    *vel = a->playVel;
    return best;
}

/* the steps that have fallen due: at the block's start */
static void steps(evkp_arp* a, evkp_synth* s)
{
    if (!stepped(a)) return;
    const int32_t step = (int32_t)(stepBeats[a->rate] * 60.f / a->bpm * a->sr * 256.f + 0.5f);   /* (256ths of a sample) */
    if (a->playing >= 0 && a->untilOff <= 0) silence(a, s);
    while (a->untilStep <= 0) {
        int vel = 100;
        const int note = a->gen == EVKP_GEN_ARP ? arpStep(a, &vel) : a->gen == EVKP_GEN_TURING ? turingStep(a, &vel) : markovStep(a, &vel);
        if (note >= 0) {
            silence(a, s);
            evkp_midi_note_on(s, a->channel, note, vel > 0 ? vel : 100);
            a->playing = note;
            /* a full gate ties into the next step (it is let go just before the next note) */
            a->untilOff = a->gate >= 1.f ? step + 256 : (int32_t)((float)step * a->gate);
        }
        a->untilStep += step;
    }
}
void evkp_arp_render_groups(evkp_arp* a, evkp_synth* s, float* const g[4], int numSamples)
{
    /* (through a pointer the compiler can't fold: on the FM-1 the render is in RAM, beyond a call's reach from flash) */
    void (*volatile render)(evkp_synth*, float* const*, int) = s->render ? s->render : evkp_render_groups;
    steps(a, s);
    render(s, g, numSamples);
    if (stepped(a)) { a->untilStep -= numSamples * 256; if (a->playing >= 0) a->untilOff -= numSamples * 256; }
}
