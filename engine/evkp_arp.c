/* Evenkeel FM1 - the arpeggiator (see evkp_arp.h). */
#include "evkp_arp.h"

static const float stepBeats[EVKP_ARP_RATES] = { 1.f, 0.5f, 1.f / 3.f, 0.25f, 1.f / 6.f, 0.125f };

void evkp_arp_init(evkp_arp* a, float sampleRate)
{
    a->mode = EVKP_ARP_OFF; a->rate = EVKP_ARP_16; a->octaves = 1; a->latch = 0; a->channel = 0;
    a->bpm = 120.f; a->gate = 0.5f;
    a->sr = sampleRate;
    a->numHeld = a->keysDown = 0;
    for (int i = 0; i < 4; ++i) a->down[i] = 0;
    a->pos = 0; a->dir = 1; a->playing = -1;
    a->untilStep = a->untilOff = 0;
    a->rng = 0x2545F491u;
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

void evkp_arp_stop(evkp_arp* a, evkp_synth* s)
{
    silence(a, s);
    if (a->mode == EVKP_ARP_OFF) releaseHeld(a, s, 1);
    a->numHeld = a->keysDown = 0;
    for (int i = 0; i < 4; ++i) a->down[i] = 0;
}

void evkp_arp_set(evkp_arp* a, evkp_synth* s, int mode, int rate, int octaves, float bpm, float gate, int latch)
{
    mode = mode < 0 ? 0 : mode >= EVKP_ARP_MODES ? EVKP_ARP_MODES - 1 : mode;
    if ((mode == EVKP_ARP_OFF) != (a->mode == EVKP_ARP_OFF)) {
        /* on or off: the keys held carry over, what was sounding stops (the next step, or the next key, starts again) */
        if (a->mode == EVKP_ARP_OFF) releaseHeld(a, s, 1);
        else silence(a, s);
        a->pos = 0; a->dir = 1; a->untilStep = 0;
        if (mode == EVKP_ARP_OFF) a->numHeld = 0;
    }
    a->mode = (int8_t)mode;
    a->rate = (int8_t)(rate < 0 ? 0 : rate >= EVKP_ARP_RATES ? EVKP_ARP_RATES - 1 : rate);
    a->octaves = (int8_t)(octaves < 1 ? 1 : octaves > 4 ? 4 : octaves);
    a->bpm = bpm < 40.f ? 40.f : bpm > 240.f ? 240.f : bpm;
    a->gate = gate < 0.05f ? 0.05f : gate > 1.f ? 1.f : gate;
    if (a->mode == EVKP_ARP_OFF) { if (!latch && a->latch) releaseHeld(a, s, 0); }   /* hold off: what isn't still pressed stops */
    else if (!latch && a->latch && a->keysDown == 0) a->numHeld = 0;
    a->latch = (int8_t)(latch != 0);
}

void evkp_arp_note_on(evkp_arp* a, evkp_synth* s, int note, int vel)
{
    if (vel <= 0) { evkp_arp_note_off(a, s, note); return; }
    if (a->mode == EVKP_ARP_OFF) {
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
    }
    /* latched and every key was let go: a new chord replaces the old one */
    if (a->latch && a->keysDown == 0) a->numHeld = 0;
    ++a->keysDown;
    for (int i = 0; i < a->numHeld; ++i) if (a->held[i] == note) { a->heldVel[i] = (uint8_t)vel; return; }
    if (a->numHeld >= EVKP_ARP_HELD) {   /* full: the oldest goes */
        for (int i = 1; i < a->numHeld; ++i) { a->held[i - 1] = a->held[i]; a->heldVel[i - 1] = a->heldVel[i]; }
        --a->numHeld;
    }
    { const int at = a->numHeld & (EVKP_ARP_HELD - 1); a->held[at] = (uint8_t)note; a->heldVel[at] = (uint8_t)vel; ++a->numHeld; }
    if (a->numHeld == 1) { a->pos = 0; a->dir = 1; a->untilStep = 0; }  /* the first key starts at once */
}

void evkp_arp_note_off(evkp_arp* a, evkp_synth* s, int note)
{
    if (a->mode == EVKP_ARP_OFF) {
        if (isDown(a, note)) { setDown(a, note, 0); if (a->keysDown > 0) --a->keysDown; }
        if (a->latch) for (int i = 0; i < a->numHeld; ++i) if (a->held[i] == note && a->heldCh[i] == (uint8_t)a->channel) return;   /* held: sounds on */
        evkp_midi_note_off(s, a->channel, note);
        return;
    }
    if (a->keysDown > 0) --a->keysDown;
    if (a->latch) return;
    for (int i = 0; i < a->numHeld; ++i)
        if (a->held[i] == note) {
            for (int k = i + 1; k < a->numHeld; ++k) { a->held[k - 1] = a->held[k]; a->heldVel[k - 1] = a->heldVel[k]; }
            --a->numHeld;
            break;
        }
    if (a->numHeld == 0) silence(a, s);
}

/* the held notes, sorted (for up, down, up-down) */
static int sorted(const evkp_arp* a, uint8_t* out, uint8_t* vel)
{
    const int n = a->numHeld;
    for (int i = 0; i < n; ++i) { out[i] = a->held[i]; vel[i] = a->heldVel[i]; }
    for (int i = 1; i < n; ++i)
        for (int k = i; k > 0 && out[k - 1] > out[k]; --k) {
            uint8_t t = out[k]; out[k] = out[k - 1]; out[k - 1] = t;
            t = vel[k]; vel[k] = vel[k - 1]; vel[k - 1] = t;
        }
    return n;
}

/* the next step's note and velocity */
static void nextStep(evkp_arp* a, int* note, int* vel)
{
    uint8_t ns[EVKP_ARP_HELD], vs[EVKP_ARP_HELD];
    int n;
    if (a->mode == EVKP_ARP_PLAYED || a->mode == EVKP_ARP_RANDOM) {
        n = a->numHeld;
        for (int i = 0; i < n; ++i) { ns[i] = a->held[i]; vs[i] = a->heldVel[i]; }
    } else n = sorted(a, ns, vs);
    const int len = n * a->octaves;
    int i;
    if (a->mode == EVKP_ARP_RANDOM) {
        a->rng = a->rng * 1664525u + 1013904223u;
        i = (int)((a->rng >> 8) % (uint32_t)len);
    } else if (a->mode == EVKP_ARP_DOWN) {
        if (a->pos >= len) a->pos = 0;
        i = len - 1 - a->pos; ++a->pos;
    } else if (a->mode == EVKP_ARP_UPDOWN) {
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
    } else {
        if (a->pos >= len) a->pos = 0;
        i = a->pos; ++a->pos;
    }
    const int k = i % n, oct = i / n;
    int nn = ns[k] + 12 * oct;
    while (nn > 127) nn -= 12;
    *note = nn; *vel = vs[k];
}

int evkp_arp_run(evkp_arp* a, evkp_synth* s, int max)
{
    if (a->mode == EVKP_ARP_OFF) return max;
    const double step = (double)stepBeats[a->rate] * 60.0 / (double)a->bpm * (double)a->sr;
    if (a->playing >= 0 && a->untilOff <= 0) silence(a, s);
    if (a->untilStep <= 0) {
        if (a->numHeld > 0) {
            silence(a, s);
            int note, vel;
            nextStep(a, &note, &vel);
            evkp_midi_note_on(s, a->channel, note, vel);
            a->playing = note;
            /* a full gate ties into the next step (it is let go just before the next note) */
            a->untilOff = a->gate >= 1.f ? step + 1.0 : step * (double)a->gate;
        }
        a->untilStep += step;
        if (a->untilStep <= 0) a->untilStep = step;
    }
    double next = a->untilStep;
    if (a->playing >= 0 && a->untilOff < next) next = a->untilOff;
    int k = (int)(next + 0.999);
    if (k < 1) k = 1;
    if (k > max) k = max;
    a->untilStep -= k;
    if (a->playing >= 0) a->untilOff -= k;
    return k;
}

void evkp_arp_render(evkp_arp* a, evkp_synth* s, float* L, float* R, int numSamples)
{
    int done = 0;
    while (done < numSamples) {
        const int k = evkp_arp_run(a, s, numSamples - done);
        evkp_render(s, L + done, R + done, k);
        done += k;
    }
}

void evkp_arp_render_groups(evkp_arp* a, evkp_synth* s, float* const g[4], int numSamples)
{
    /* (through a pointer the compiler can't fold: on the FM-1 the render is in RAM, beyond a call's reach from flash) */
    void (*volatile render)(evkp_synth*, float* const*, int) = s->render ? s->render : evkp_render_groups;
    int done = 0;
    while (done < numSamples) {
        const int k = evkp_arp_run(a, s, numSamples - done);
        float* const h[4] = { g[0] + done, g[1] + done, g[2] + done, g[3] + done };
        render(s, h, k);
        done += k;
    }
}
