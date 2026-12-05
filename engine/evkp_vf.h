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
/* voice k's name (10 characters, no end mark) and kind (the SY77's voice mode byte: 0-9, 10 drum set) */
const uint8_t* evkp_vf_voice_name(const uint8_t* image, int k);
int evkp_vf_voice_mode(const uint8_t* image, int k);

#ifdef __cplusplus
}
#endif
#endif
