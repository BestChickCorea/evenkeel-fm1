/* Evenkeel FM1 - the WebAssembly face of the engine, for the browser test bench (web/build.sh).
 * The page writes the wave ROM and a voice into the buffers here, then calls render for each block. */
#include "../engine/evkp.h"
#include "../engine/evkp_fx.h"
#include "../engine/evkp_arp.h"
#include "../engine/evkp_vf.h"

#define EXPORT(name) __attribute__((export_name(#name)))
#define BLOCK 128

static evkp_synth synth;
static evkp_fx fx;
static evkp_arp arp;
static uint8_t rom[640 * 1024];
static uint8_t bankMem[600 * 1024];          /* the bank: "EKPB", its voices, then its multis (desktop/PocketVoice.h) */
static const evkp_voice* bankVoices;
static const evkp_multi* bankMultis;
static int voiceCount, multiCount;
/* the SY77 memories (disk images' first 0xFE00 bytes), as the FM-1 keeps them, and the voices unpacked from them for
   the parts in play: what the device does */
enum { IMAGES = 8 };
static uint8_t images[IMAGES][EVKP_VF_IMAGE];
static evkp_voice slots[16];
static float outL[BLOCK], outR[BLOCK], meter[6], groups[4][BLOCK];
static int fxOn = 1;                /* the voice's (or multi's) own effects; 0: dry */
static const uint8_t* fxNow;        /* whose effects they are */
static void useFx(const uint8_t* b) { fxNow = b; evkp_fx_set(&fx, fxOn ? b : 0); }
static evkp_stats pending;          /* work since the page last asked */
static float peakLoad;

EXPORT(rom_buffer) uint8_t* rom_buffer(void) { return rom; }
EXPORT(rom_capacity) int rom_capacity(void) { return (int)sizeof rom; }
EXPORT(bank_buffer) uint8_t* bank_buffer(void) { return bankMem; }
EXPORT(bank_capacity) int bank_capacity(void) { return (int)sizeof bankMem; }
EXPORT(voice_size) int voice_size(void) { return (int)sizeof(evkp_voice); }
/* after the page writes the bank into bank_buffer: how many voices it has (0: not a bank this engine reads) */
EXPORT(load_bank) int load_bank(int bytes)
{
    voiceCount = multiCount = 0;
    if (bytes < 12 || bankMem[0] != 'E' || bankMem[1] != 'K' || bankMem[2] != 'P' || bankMem[3] != 'B' || bankMem[4] < 3) return 0;
    const int n = bankMem[6] | bankMem[7] << 8, size = bankMem[8] | bankMem[9] << 8, nm = bankMem[4] >= 2 ? (bankMem[10] | bankMem[11] << 8) : 0;
    if (size != (int)sizeof(evkp_voice) || 12 + n * size + nm * (int)sizeof(evkp_multi) > bytes) return 0;
    bankVoices = (const evkp_voice*)(bankMem + 12);
    bankMultis = (const evkp_multi*)(bankMem + 12 + n * size);
    voiceCount = n; multiCount = nm;
    return n;
}
EXPORT(multi_count) int multi_count(void) { return multiCount; }
EXPORT(image_buffer) uint8_t* image_buffer(int i) { return i >= 0 && i < IMAGES ? images[i] : 0; }
EXPORT(image_size) int image_size(void) { return EVKP_VF_IMAGE; }
/* voice k (0-63) of memory d, unpacked into slot (0-15): for the page to match the bank against */
EXPORT(vf_unpack) evkp_voice* vf_unpack(int d, int k, int slot)
{
    if (d < 0 || d >= IMAGES || slot < 0 || slot > 15) return 0;
    return evkp_vf_voice(images[d], EVKP_VF_IMAGE, k, &slots[slot]) ? &slots[slot] : 0;
}
/* play voice k of memory d, as the FM-1 would: unpacked into slot 0 */
EXPORT(vf_voice) int vf_voice(int d, int k)
{
    if (!vf_unpack(d, k, 0)) return 0;
    evkp_arp_stop(&arp, &synth);
    evkp_set_voice(&synth, &slots[0]);
    useFx(slots[0].fx);
    return 1;
}
/* play multi k of memory d: each part's voice unpacked into its own slot */
EXPORT(vf_multi) int vf_multi(int d, int k)
{
    evkp_multi m;
    if (d < 0 || d >= IMAGES || !evkp_vf_multi(images[d], EVKP_VF_IMAGE, k, &m)) return 0;
    for (int c = 0; c < 16; ++c)
        if (m.parts[c].voice != 0xFFFF) {
            if (evkp_vf_voice(images[d], EVKP_VF_IMAGE, m.parts[c].voice, &slots[c])) m.parts[c].voice = (uint16_t)c;
            else m.parts[c].voice = 0xFFFF;
        }
    evkp_arp_stop(&arp, &synth);
    evkp_set_multi(&synth, &m, slots, 16);
    static uint8_t multiFx[EVKP_FX_BYTES];
    for (int i = 0; i < EVKP_FX_BYTES; ++i) multiFx[i] = m.fx[i];
    useFx(multiFx);
    return 1;
}
EXPORT(multi_size) int multi_size(void) { return (int)sizeof(evkp_multi); }
EXPORT(synth_bytes) int synth_bytes(void) { return (int)sizeof synth; }
EXPORT(fx_bytes) int fx_bytes(void) { return (int)sizeof fx; }
EXPORT(left) float* left(void) { return outL; }
EXPORT(right) float* right(void) { return outR; }
EXPORT(init) void init(float sr, int romBytes)
{
    evkp_init(&synth, sr, romBytes > 0 ? rom : 0, (uint32_t)(romBytes > 0 ? romBytes : 0));
    evkp_fx_init(&fx, sr);
    evkp_arp_init(&arp, sr);
}
EXPORT(set_voice) void set_voice(int i) { if (i >= 0 && i < voiceCount) { evkp_arp_stop(&arp, &synth); evkp_set_voice(&synth, &bankVoices[i]); useFx(bankVoices[i].fx); } }
EXPORT(set_multi) void set_multi(int k) { if (k >= 0 && k < multiCount) { evkp_arp_stop(&arp, &synth); evkp_set_multi(&synth, &bankMultis[k], bankVoices, voiceCount); useFx(bankMultis[k].fx); } }
EXPORT(set_limits) void set_limits(int fm, int wm) { evkp_set_limits(&synth, fm, wm); }
EXPORT(set_savings) void set_savings(int on) { evkp_set_savings(&synth, on); }
/* notes by channel: the arpeggiator takes the channel's notes (it follows the channel played last) */
EXPORT(note_on) void note_on(int ch, int note, int vel)
{
    if (ch != arp.channel) { evkp_arp_stop(&arp, &synth); arp.channel = (int8_t)(ch & 15); }
    evkp_arp_note_on(&arp, &synth, note, vel);
}
EXPORT(note_off) void note_off(int ch, int note) { if (ch == arp.channel) evkp_arp_note_off(&arp, &synth, note); else evkp_midi_note_off(&synth, ch, note); }
/* the sequenced notes (the A/B's phrase, a song): straight to the engine, past the arpeggiator */
EXPORT(seq_note_on) void seq_note_on(int ch, int note, int vel) { evkp_midi_note_on(&synth, ch, note, vel); }
EXPORT(seq_note_off) void seq_note_off(int ch, int note) { evkp_midi_note_off(&synth, ch, note); }
/* the arpeggiator: mode 0 off, 1 up, 2 down, 3 up-down, 4 as played, 5 random; rate 0 1/4 .. 5 1/32 */
EXPORT(arp_set) void arp_set(int mode, int rate, int octaves, float bpm, float gate, int latch) { evkp_arp_set(&arp, &synth, mode, rate, octaves, bpm, gate, latch); }
EXPORT(controller) void controller(int ch, int cc, int value) { evkp_midi_controller(&synth, ch, cc, value); }
EXPORT(pitch_bend) void pitch_bend(int ch, int v) { evkp_midi_pitch_bend(&synth, ch, v); }
EXPORT(pressure) void pressure(int ch, int v) { evkp_midi_pressure(&synth, ch, v); }
EXPORT(all_off) void all_off(void) { evkp_arp_stop(&arp, &synth); evkp_all_off(&synth); }
/* the effects on (the voice's or the multi's own) or off (dry) */
EXPORT(set_fx) void set_fx(int on) { fxOn = on != 0; evkp_fx_set(&fx, fxOn ? fxNow : 0); evkp_fx_reset(&fx); }
/* what the effects are: the 29 bytes now in use (all zero when off), and whether each reverb unit runs at half rate */
EXPORT(fx_now) const uint8_t* fx_now(void) { static const uint8_t off[EVKP_FX_BYTES] = {0}; return fxOn && fxNow ? fxNow : off; }
EXPORT(fx_half) int fx_half(int k) { return evkp_fx_unit_half(&fx, k); }
EXPORT(render) void render(int n)
{
    if (n > BLOCK) n = BLOCK;
    float* const g[4] = { groups[0], groups[1], groups[2], groups[3] };
    evkp_arp_render_groups(&arp, &synth, g, n);
    evkp_stats st;
    evkp_take_stats(&synth, &st);
    const float l = evkp_load(&st, synth.sr);
    if (l > peakLoad) peakLoad = l;
    pending.samples += st.samples; pending.fmElementSamples += st.fmElementSamples; pending.operatorSamples += st.operatorSamples;
    pending.sampleElementSamples += st.sampleElementSamples; pending.filterSamples += st.filterSamples;
    evkp_fx_process(&fx, (const float* const*)g, outL, outR, n);
}
/* the load model since the last call: the average, and the busiest block (then both start again) */
EXPORT(take_load) float take_load(void) { const float l = evkp_load(&pending, synth.sr); pending.samples = pending.fmElementSamples = pending.operatorSamples = pending.sampleElementSamples = pending.filterSamples = 0; return l; }
EXPORT(take_peak) float take_peak(void) { const float p = peakLoad; peakLoad = 0; return p; }
/* the effects' share of the FM-1, from each unit's measured desktop cost (tools/pocket_cost) */
EXPORT(fx_load) float fx_load(void) { return evkp_effects_load(evkp_fx_ns(&fx)); }
EXPORT(active_fm) int active_fm(void) { int f = 0; evkp_active_elements(&synth, &f, 0); return f; }
EXPORT(active_wm) int active_wm(void) { int a = 0; evkp_active_elements(&synth, 0, &a); return a; }
EXPORT(meter_levels) float* meter_levels(void) { evkp_meter(&synth, meter); return meter; }
