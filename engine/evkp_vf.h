/* Evenkeel FM1 - the SY77's own memory, read as the synth stores it.
 * The FM1 keeps its voices, multis, pan memories and micro tunings the way the SY77 does: an image of the synth's
 * internal memory, laid out as the SY77's own "All" / "Synth All" disk files (their first 0xFE00 bytes: micro tunings
 * at 0x200 and 0x310, pan memories at 0x800, multis at 0x1000, voices 1-48 at 0x2000 in 720-byte records and 49-64
 * at 0xA800 in 1,376-byte records). 64 voices take 56.6 KB of flash, as on the SY77; a voice is unpacked into the
 * engine's form (evkp_voice, 2.3 KB of memory) when a part takes it. Plain C, no allocation. */
#ifndef EVKP_VF_H
#define EVKP_VF_H
#include "evkp.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { EVKP_VF_IMAGE = 0xFE00, EVKP_VF_WIDE = 0x2000 + 64 * 1376, EVKP_VF_RECORD = 1376, EVKP_MODEL_AT = 1312 };     /* the bytes an image needs (the rest of a disk file is songs) */

/* voice k (0-63) of the image, as the engine plays it; 0 if the slot holds no voice the engine knows */
int evkp_vf_voice(const uint8_t* image, uint32_t size, int k, evkp_voice* out);
/* the same from a record on its own (720 or 1376 bytes); image: the memory its pan and micro tunings come from */
int evkp_vf_voice_record(const uint8_t* image, uint32_t imageSize, const uint8_t* record, uint32_t recordSize, evkp_voice* out);
/* where voice k's record is in an image of this size (EVKP_VF_IMAGE: the SY77's layout; EVKP_VF_WIDE: the FM1's) */
uint32_t evkp_vf_record_offset(uint32_t imageSize, int k);
uint32_t evkp_vf_record_size(uint32_t imageSize, int k);
/* multi k (0-15): parts on internal voices point at those voices (0-63), parts on card or preset voices are off */
int evkp_vf_multi(const uint8_t* image, uint32_t size, int k, evkp_multi* out);
/* the same from a multi's record (170 bytes, as at its place in the image: the panel's edit buffer); where multi k is */
int evkp_vf_multi_record(const uint8_t* image, uint32_t size, const uint8_t* record, evkp_multi* out);
uint32_t evkp_vf_multi_offset(int k);
enum { EVKP_VF_MULTI = 170 };
/* (0.9.27) the mod matrix in a voice's record (Evenkeel FM1's own; the SY77 never reads these bytes): at 1216 (57
 * bytes: the routes, the tempo LFOs, the step lanes) in a wide record, or at 1354 in a 4FM mono voice's (21 bytes: no
 * step lanes; its fourth element fills the record to there). Not in a drum set. Layout from its start:
 *   0-1   'M' 0x31 (the mark)
 *   2-17  4 routes, 4 bytes each: source (bits 0-4) | curve << 5; destination (0-3) | smooth << 4; amount (-100..100);
 *         element (0 every, 1-4: bits 0-2) | operator << 3 (0 every, 1-6)
 *   18-19 the tempo LFOs: division (0-13: 4 bars .. 1/32) | shape << 4 (0-5) | restart at each note << 7
 *   20-55 the step lanes A and B, 18 bytes each: length - 1 (0-15) | glide << 7; division; 16 steps (-100..100)
 *   then  a check byte: the bytes before it added up, plus 0x5A (a block that doesn't add up is no matrix)
 * evkp_mx_at: where it goes (-1 none: a drum set or no voice); evkp_mx_len: its length there; evkp_mx_valid: it's
 * there; evkp_mx_init: an empty one put there (nothing routed); evkp_mx_seal: its check byte set after a change;
 * evkp_mx_read: it read (0 when there's none: m->on 0) */
enum { EVKP_MX_AT = 1216, EVKP_MX_AT4FM = 1354, EVKP_MX_LONG = 57, EVKP_MX_SHORT = 21 };
int evkp_mx_at(const uint8_t* rec, uint32_t size);
int evkp_mx_len(const uint8_t* rec, uint32_t size);
int evkp_mx_valid(const uint8_t* rec, uint32_t size);
void evkp_mx_init(uint8_t* rec, uint32_t size);
void evkp_mx_seal(uint8_t* rec, uint32_t size);
int evkp_mx_read(const uint8_t* rec, uint32_t size, evkp_matrix* m);
void evkp_mx_carry(const uint8_t* old, uint8_t* rec);   /* a voice's matrix, kept through a change of mode (old: the voice before) */
extern const uint8_t evkp_mx_empty[EVKP_MX_LONG];   /* an empty block, as evkp_mx_init writes it (before its check byte) */
/* voice k's name (10 characters, no end mark) and kind (the SY77's voice mode byte: 0-9, 10 drum set) */
const uint8_t* evkp_vf_voice_name(const uint8_t* image, int k);
int evkp_vf_voice_mode(const uint8_t* image, int k);

#ifdef __cplusplus
}
#endif
#endif
