/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the step sequencer (see evkp_seq.h). */
#include "evkp_seq.h"

float evkp_seq_step_beats(int rate)
{
    static const float b[EVKP_ARP_RATES] = {1.f, 0.5f, 1.f / 3.f, 0.25f, 1.f / 6.f, 0.125f};
    return rate >= 0 && rate < EVKP_ARP_RATES ? b[rate] : 0.25f;
}
static void clearStep(evkp_step* st) { for (int i = 0; i < EVKP_SEQ_NOTES; ++i) st->note[i] = EVKP_SEQ_NONE; st->vel = 100; st->gate = 50; st->flags = 0; }
void evkp_seq_song_init(evkp_song* song)
{
    song->magic[0] = 'E'; song->magic[1] = 'K'; song->magic[2] = 'S'; song->magic[3] = '1';
    for (int p = 0; p < EVKP_SEQ_PATTERNS; ++p) {
        evkp_pattern* P = &song->pat[p];
        P->length = 16; P->rate = EVKP_ARP_16; P->swing = 50; P->pad = 0;
        for (int i = 0; i < EVKP_SEQ_STEPS; ++i) clearStep(&P->step[i]);
    }
}
int evkp_seq_song_valid(const evkp_song* song) { return song->magic[0] == 'E' && song->magic[1] == 'K' && song->magic[2] == 'S' && song->magic[3] == '1'; }

void evkp_seq_init(evkp_seq* q, evkp_song* song, float sr)
{
    uint8_t* b = (uint8_t*)q; for (unsigned i = 0; i < sizeof *q; ++i) b[i] = 0;
    q->song = song; q->sr = sr; q->bpm = 120.f; q->pos = -1; q->untilOff = -1.f;
    q->clickInc = 1000.f / sr;
    if (!evkp_seq_song_valid(song)) evkp_seq_song_init(song);
}
void evkp_seq_set(evkp_seq* q, float bpm, int pattern, int click, int replace)
{
    q->bpm = bpm < 20.f ? 20.f : bpm > 300.f ? 300.f : bpm;
    q->pattern = (int8_t)(pattern < 0 ? 0 : pattern >= EVKP_SEQ_PATTERNS ? EVKP_SEQ_PATTERNS - 1 : pattern);
    q->click = (int8_t)click; q->replace = (int8_t)replace;
}
static evkp_pattern* pat(evkp_seq* q) { return &q->song->pat[q->pattern]; }
static int length(evkp_seq* q) { const int n = pat(q)->length; return n < 1 ? 1 : n > EVKP_SEQ_STEPS ? EVKP_SEQ_STEPS : n; }
static float stepSamples(evkp_seq* q, int pos)
{
    const evkp_pattern* P = pat(q);
    const float step = q->sr * 60.f / q->bpm * evkp_seq_step_beats(P->rate);
    const float sw = (float)(P->swing < 50 ? 50 : P->swing > 75 ? 75 : P->swing) / 100.f;
    return step * 2.f * ((pos & 1) ? 1.f - sw : sw);
}
static void release(evkp_seq* q, evkp_synth* s)
{
    for (int i = 0; i < q->nSounding; ++i) evkp_midi_note_off(s, q->channel, q->sounding[i]);
    q->nSounding = 0;
}
void evkp_seq_play(evkp_seq* q, evkp_synth* s, int on)
{
    release(q, s);
    q->playing = (int8_t)(on != 0);
    q->pos = -1; q->untilStep = 0.f; q->untilOff = -1.f;
    q->written[0] = q->written[1] = 0;
}
/* the step at pos starts now */
static void fire(evkp_seq* q, evkp_synth* s)
{
    const int n = length(q);
    q->pos = (int16_t)(q->pos + 1 >= n ? 0 : q->pos + 1);
    if (q->pos == 0) q->written[0] = q->written[1] = 0;
    evkp_pattern* P = pat(q);
    const evkp_step* st = &P->step[q->pos];
    if (!(st->flags & EVKP_SEQ_TIE)) {
        release(q, s);
        for (int i = 0; i < EVKP_SEQ_NOTES; ++i)
            if (st->note[i] != EVKP_SEQ_NONE) { evkp_midi_note_on(s, q->channel, st->note[i], st->vel ? st->vel : 100); q->sounding[q->nSounding++] = st->note[i]; }
    }
    q->dur = stepSamples(q, q->pos);
    q->untilStep += q->dur;
    const evkp_step* next = &P->step[q->pos + 1 >= n ? 0 : q->pos + 1];
    if ((next->flags & EVKP_SEQ_TIE) && n > 1) q->untilOff = -1.f;
    else { const int g = st->gate < 5 ? 5 : st->gate > 100 ? 100 : st->gate; q->untilOff = q->dur * (float)g / 100.f - (g >= 100 ? 1.f : 0.f); }
    /* the click: on each beat, higher on the pattern's first */
    const float beats = evkp_seq_step_beats(P->rate);
    const int perBeat = beats >= 1.f ? 1 : (int)(1.f / beats + 0.5f);
    if ((q->click == 2 || (q->click == 1 && q->recording)) && q->pos % perBeat == 0) {
        q->clickEnv = 0.35f; q->clickPh = 0.f; q->clickInc = (q->pos == 0 ? 2000.f : 1000.f) / q->sr;
    }
}
void evkp_seq_record(evkp_seq* q, int note, int vel, int gate)
{
    if (!q->playing || !q->recording || vel <= 0 || note < 0 || note > 127) return;
    const int n = length(q);
    int at = q->pos < 0 ? 0 : q->pos;
    if (q->pos >= 0 && q->dur > 0.f && q->dur - q->untilStep > q->dur * 0.5f) at = at + 1 >= n ? 0 : at + 1;   /* nearer the next step */
    evkp_step* st = &pat(q)->step[at];
    const uint32_t bit = 1u << (at & 31);
    if (q->replace && !(q->written[at >> 5] & bit)) { for (int i = 0; i < EVKP_SEQ_NOTES; ++i) st->note[i] = EVKP_SEQ_NONE; st->flags = 0; }
    q->written[at >> 5] |= bit;
    st->flags &= (uint8_t)~EVKP_SEQ_TIE;
    for (int i = 0; i < EVKP_SEQ_NOTES; ++i) if (st->note[i] == note) return;
    for (int i = 0; i < EVKP_SEQ_NOTES; ++i)
        if (st->note[i] == EVKP_SEQ_NONE) { st->note[i] = (uint8_t)note; st->vel = (uint8_t)vel; st->gate = (uint8_t)(gate < 5 ? 5 : gate > 100 ? 100 : gate); q->changed = 1; return; }
}
void evkp_seq_render_groups(evkp_seq* q, evkp_arp* a, evkp_synth* s, float* const g[4], int n)
{
    if (q->request) { evkp_seq_play(q, s, q->request == 1); q->request = 0; }
    int done = 0;
    while (done < n) {
        int k = n - done;
        if (q->playing) {
            while (q->untilStep <= 0.f) fire(q, s);
            if (q->untilOff >= 0.f && q->untilOff <= 0.f) { release(q, s); q->untilOff = -1.f; }
            float next = q->untilStep;
            if (q->untilOff > 0.f && q->untilOff < next) next = q->untilOff;
            const int ks = (int)next + ((float)(int)next < next ? 1 : 0);
            if (ks < k) k = ks < 1 ? 1 : ks;
        }
        float* const gg[4] = {g[0] + done, g[1] + done, g[2] + done, g[3] + done};
        evkp_arp_render_groups(a, s, gg, k);
        if (q->clickEnv > 0.0005f)
            for (int i = 0; i < k; ++i) {
                float ph = q->clickPh; ph -= (float)(int)ph;
                const float tri = ph < 0.5f ? 4.f * ph - 1.f : 3.f - 4.f * ph;
                const float v = tri * q->clickEnv;
                gg[0][i] += v; gg[1][i] += v;
                q->clickPh = ph + q->clickInc; q->clickEnv *= 0.9985f;
            }
        if (q->playing) { q->untilStep -= (float)k; if (q->untilOff > 0.f) { q->untilOff -= (float)k; if (q->untilOff <= 0.f) q->untilOff = 0.f; } }
        done += k;
    }
}
