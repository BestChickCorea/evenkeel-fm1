/* pocket_arp_test: the arpeggiator's steps, against what each mode should play. The synth is replaced by a recorder. */
#include <stdio.h>
#include <string.h>
#include "../engine/evkp.h"
static int evOn[256], evAt[256], nEv; static long clock_;
static void recOn(evkp_synth* s, int ch, int n, int v) { (void)s; (void)ch; (void)v; if (nEv < 256) { evOn[nEv] = n; evAt[nEv++] = (int)clock_; } }
static void recOff(evkp_synth* s, int ch, int n) { (void)s; (void)ch; (void)n; }
static void recRender(evkp_synth* s, float* l, float* r, int n) { (void)s; (void)l; (void)r; clock_ += n; }
static void recGroups(evkp_synth* s, float* const g[4], int n) { (void)s; (void)g; clock_ += n; }
#define evkp_midi_note_on recOn
#define evkp_midi_note_off recOff
#define evkp_render recRender
#define evkp_render_groups recGroups
#include "../engine/evkp_arp.c"

static int check(const char* name, int mode, int oct, const int* keys, int nk, const int* want, int nw)
{
    evkp_arp a; evkp_synth* s = 0; float L[128], R[128];
    evkp_arp_init(&a, 44100.f);
    evkp_arp_set(&a, s, mode, EVKP_ARP_16, oct, 120.f, 0.5f, 0);
    nEv = 0; clock_ = 0;
    for (int i = 0; i < nk; ++i) evkp_arp_note_on(&a, s, keys[i], 100);
    for (int b = 0; b < 400; ++b) evkp_arp_render(&a, s, L, R, 128);
    int ok = nEv >= nw;
    for (int i = 0; i < nw && ok; ++i) ok = evOn[i] == want[i];
    /* a 16th at 120 bpm is 5512.5 samples */
    for (int i = 1; i < nw && ok; ++i) { const int d = evAt[i] - evAt[i - 1]; ok = d == 5512 || d == 5513; }
    printf("%-10s %s:", name, ok ? "ok" : "FAILED");
    for (int i = 0; i < nw && i < nEv; ++i) printf(" %d@%d", evOn[i], evAt[i]);
    printf("\n");
    return ok;
}

int main(void)
{
    const int chord[] = { 64, 60, 67 };
    const int up[] = { 60, 64, 67, 72, 76, 79, 60 }, down[] = { 79, 76, 72, 67, 64, 60, 79 };
    const int ud[] = { 60, 64, 67, 64, 60, 64, 67 }, played[] = { 64, 60, 67, 64, 60, 67 };
    int ok = 1;
    ok &= check("up x2", EVKP_ARP_UP, 2, chord, 3, up, 7);
    ok &= check("down x2", EVKP_ARP_DOWN, 2, chord, 3, down, 7);
    ok &= check("up-down", EVKP_ARP_UPDOWN, 1, chord, 3, ud, 7);
    ok &= check("as played", EVKP_ARP_PLAYED, 1, chord, 3, played, 6);
    /* off passes notes straight through */
    { evkp_arp a; evkp_arp_init(&a, 44100.f); nEv = 0; evkp_arp_note_on(&a, 0, 61, 90); ok &= nEv == 1 && evOn[0] == 61; printf("off        %s\n", nEv == 1 ? "ok" : "FAILED"); }
    return ok ? 0 : 1;
}
