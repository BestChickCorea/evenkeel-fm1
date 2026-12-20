/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the parameter dictionary (tools/fm1-mcp): the FM-1's own panel, built to WebAssembly, asked what a
 * voice's (or a multi's) settings are. Each setting as the panel shows it: its page, its name, where it is kept in the
 * record, its range, its value in real units, and set the way a knob sets it (with whatever else a knob's turn does:
 * a model's settings taken over by the element, a card wave's source). The same tables as the FM-1's screen
 * (engine/evkp_ui.c, included here whole), so the names, ranges and units can't drift from the firmware's.
 * Built by build.sh; read by dict.mjs. */
#include "../../engine/evkp_ui.c"
#include "dict_rom.h"          /* the wave ROM's info table (the model engines' presets), from build.sh */
#include "dict_presets.h"      /* the factory Preset 1 and 2 memories (a new voice mode's elements come from them), from build.sh */

#define EXPORT(n) __attribute__((export_name(#n)))

static evkp_ui U;
typedef struct { item it; const char* page; uint8_t mode; } entry;
static entry E[256];
static int nE;
static char dtext[96];

EXPORT(dict_rec) uint8_t* dict_rec(void) { return U.rec; }
EXPORT(dict_mrec) uint8_t* dict_mrec(void) { return U.mrec; }
/* (0.9.26) the FM-1's settings (evkp_ui_settings: GLO, PLAY, the global rack), read from it and written back */
EXPORT(dict_settings) uint8_t* dict_settings(void) { return (uint8_t*)&U.set; }
EXPORT(dict_settings_size) int dict_settings_size(void) { return (int)sizeof U.set; }
static int setScope, mtxOnly;
/* (0.9.26) the Internal memory, as much of it as the names need (each voice's mode byte and name: dict.mjs fills them),
   so a multi's part reads as its voice ("A3 Hall Grand") */
static uint8_t internalImage[EVKP_VF_WIDE];
EXPORT(dict_internal) uint8_t* dict_internal(void) { return internalImage; }

static void prepare(int el, int op, int key, int multi, int part)
{
    U.h.rom = kDictRom; U.h.romBytes = sizeof kDictRom;
    U.h.images[EVKP_MEM_INTERNAL] = internalImage; U.h.sizes[EVKP_MEM_INTERNAL] = sizeof internalImage;
    U.h.images[EVKP_MEM_P1] = (uint8_t*)kDictP1; U.h.sizes[EVKP_MEM_P1] = sizeof kDictP1;
    U.h.images[EVKP_MEM_P2] = (uint8_t*)kDictP2; U.h.sizes[EVKP_MEM_P2] = sizeof kDictP2;
    U.el = (int8_t)el; U.op = (int8_t)op; U.drumKey = (int8_t)(key - 36); U.multi = (int8_t)multi; U.part = (int8_t)part;
    U.pendingMode = -1;
}
static int usable(const item* it)
{
    const prm* p = it->p;
    if (mtxOnly) return p->src == S_MTX;
    if (setScope) {
        /* the FM-1's settings: not voice or multi mode (select_voice, select_multi), not the USB port's use (the link) */
        if (it->where == W_GFX) { if (p->src == S_SET) return 0;   /* (Effects from, quality: GLO has them) */
            if (p->fmt == F_FXP) { const char* n; fxKind(baseOf(&U, it), it->at, &n); if (!n) return 0; } return 1; }
        if (p->src == S_SET) return p->off != 23 && p->off != 63;
        return 0;
    }
    if (p->src == S_SET || it->where == W_GFX) return 0;                       /* (the FM-1's settings: not the voice's) */
    if (p->src == S_SPEC) return p->off == SP_VMODE || p->off == SP_MVOICE || p->off == SP_MPRESET;   /* (the rest: the panel's own navigation) */
    if (p->fmt == F_FXP) { const char* n; fxKind(baseOf(&U, it), it->at, &n); if (!n) return 0; }
    return 1;
}
static int same(const item* a, const item* b)
{
    return a->where == b->where && a->p->src == b->p->src && a->at == b->at && a->p->sh == b->p->sh && a->p->bits == b->p->bits &&
           (a->p->src != S_SPEC || a->p->off == b->p->off);
}
static void collect(int mode)
{
    U.mode = (int8_t)mode;
    build(&U);
    for (int p = 0; p < nPages; ++p)
        for (int i = pages[p].first; i < pages[p].first + pages[p].n && nE < (int)N(E); ++i) {
            const item* it = &items[i];
            if (!usable(it)) continue;
            int dup = 0;
            for (int k = 0; k < nE && !dup; ++k) dup = same(&E[k].it, it);
            if (dup) continue;
            E[nE].it = *it; E[nE].page = pages[p].title; E[nE].mode = (uint8_t)mode; ++nE;
        }
}
/* every setting of a voice's element el (0-3, or -1 the voice's common ones), operator op (0-5, OP1 first), drum key
   key (36-96); or of the multi (multi 1) with its part part (0-15) -> how many */
EXPORT(dict_collect) int dict_collect(int el, int op, int key, int multi, int part)
{
    nE = 0;
    prepare(el, op, key, multi, part);
    setScope = el == -2;
    if (setScope) {
        /* GLO; PLAY with every kind's own settings (the kind's own page first, shared ones under the first that has
           them); the global rack, as FX shows it when the effects come from it */
        U.el = -1;
        collect(EVKP_BTN_GLO);
        const uint8_t kind = U.set.arpMode, from = U.set.fxGlobal;
        for (int k = 0; k <= 4; ++k) { U.set.arpMode = (uint8_t)k; collect(EVKP_BTN_PLAY); }
        U.set.arpMode = kind;
        U.set.fxGlobal = 1; collect(EVKP_BTN_FX); U.set.fxGlobal = from;
        return nE;
    }
    if (multi) { collect(EVKP_BTN_HOME); collect(EVKP_BTN_EDIT); collect(EVKP_BTN_MIX); collect(EVKP_BTN_FX); return nE; }
    if (el < 0) {
        collect(EVKP_BTN_HOME); collect(EVKP_BTN_EDIT); collect(EVKP_BTN_SCL); collect(EVKP_BTN_FX);
        /* (0.9.27) the voice's mod matrix: on the LFO button's pages after an element's LFO (an element shown for them) */
        if (evkp_mx_at(U.rec, 1376) >= 0 && elementCount(U.rec) > 0) { mtxOnly = 1; U.el = 0; collect(EVKP_BTN_LFO); U.el = -1; mtxOnly = 0; }
        return nE;
    }
    /* an element: its own pages (the filters from FLT, which names them 1 and 2), then the mix's view of it */
    collect(EVKP_BTN_FLT);
    collect(EVKP_BTN_EDIT);
    collect(EVKP_BTN_SCL);
    return nE;
}
static item* at(int i) { return i >= 0 && i < nE ? &E[i].it : 0; }
EXPORT(dict_page) const char* dict_page(int i) { return i >= 0 && i < nE ? E[i].page : ""; }
EXPORT(dict_label) const char* dict_label(int i) { const item* it = at(i); return it ? labelOf(&U, it) : ""; }
EXPORT(dict_where) int dict_where(int i) { const item* it = at(i); return it ? (it->p->src == S_MODEL ? 3 : it->where) : -1; }   /* 0 voice, 1 multi fx, 2 multi, 3 model */
EXPORT(dict_at) int dict_at(int i) { const item* it = at(i); return it ? it->at : -1; }
EXPORT(dict_bits) int dict_bits(int i) { const item* it = at(i); return it ? (it->p->bits | it->p->sh << 8) : 0; }
EXPORT(dict_lo) int dict_lo(int i) { const item* it = at(i); int lo = 0; if (it) itemRange(&U, it, &lo); return lo; }
EXPORT(dict_hi) int dict_hi(int i) { const item* it = at(i); int lo; return it ? itemRange(&U, it, &lo) : 0; }
EXPORT(dict_get) int dict_get(int i) { const item* it = at(i); return it ? getValue(&U, it) : 0; }
EXPORT(dict_is_list) int dict_is_list(int i) { const item* it = at(i); return it && (it->p->fmt == F_LIST || it->p->fmt == F_WAVE || it->p->fmt == F_ALG); }
EXPORT(dict_text) const char* dict_text(int i) { const item* it = at(i); dtext[0] = 0; if (it) valueText(&U, it, dtext); return dtext; }
/* the setting moved to v as a knob moves it (step by step: the same side effects) -> the value it reached */
EXPORT(dict_set) int dict_set(int i, int v)
{
    const item* it = at(i);
    if (!it) return 0;
    if (it->p->src == S_SPEC && it->p->off == SP_VMODE) {
        /* the voice's mode, at once (the panel asks OCT+ first): the elements of a kind the new mode keeps stay, new
           ones come from the factory voices, as the FM-1 makes them */
        if (v >= 0 && v <= 10 && v != U.rec[0]) applyMode(&U, v);
        U.pendingMode = -1;
        return U.rec[0];
    }
    int lo, hi = itemRange(&U, it, &lo);
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    for (int guard = 0; guard < 600; ++guard) {
        const int cur = getValue(&U, it);
        if (cur == v) break;
        turn(&U, it, v > cur ? 1 : -1);
        if (getValue(&U, it) == cur) break;            /* (it won't go further) */
    }
    return getValue(&U, it);
}
/* what value v would read as (the records put back after) */
static uint8_t keepRec[1376], keepM[170];
static evkp_ui_settings keepSet;
EXPORT(dict_text_of) const char* dict_text_of(int i, int v)
{
    const item* it = at(i);
    dtext[0] = 0;
    if (!it) return dtext;
    copy(keepRec, U.rec, sizeof keepRec); copy(keepM, U.mrec, sizeof keepM); keepSet = U.set;
    const int8_t ed = U.edited, med = U.medited;
    dict_set(i, v);
    valueText(&U, it, dtext);
    copy(U.rec, keepRec, sizeof keepRec); copy(U.mrec, keepM, sizeof keepM); U.set = keepSet;
    U.edited = ed; U.medited = med;
    return dtext;
}
/* the voice's shape: its mode (0-10, -1 empty), how many elements, and whether element e is FM */
EXPORT(dict_mode) int dict_mode(void) { return validMode(U.rec[0]) ? U.rec[0] : -1; }
EXPORT(dict_elements) int dict_elements(void) { return elementCount(U.rec); }
EXPORT(dict_is_fm) int dict_is_fm(int e) { return e >= 0 && e < elementCount(U.rec) && isFm(U.rec, e); }
EXPORT(dict_mode_name) const char* dict_mode_name(int m) { return m >= 0 && m <= 10 ? kVoiceModes[m] : "Empty"; }
EXPORT(dict_wave_name) const char* dict_wave_name(int v) { return waveName(&U, v, dtext); }
