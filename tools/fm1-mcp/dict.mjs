// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - the parameter dictionary: the FM-1's panel (dict.wasm, built from engine/evkp_ui.c) asked about a
// voice's or a multi's settings. A scope says which settings:
//   { element: 'common' }                        the voice's own (mode, volume, controllers, pitch, effects, drum keys)
//   { element: 1-4, operator: 1-6 }              an element's (an FM element's operator: 1-6, OP1 first)
//   { element: 'common', key: 36-96 }            a drum set's key
//   { multi: true, part: 1-16 }                  the multi's (its name aside: parts, effects)
//   { settings: true }                           (0.9.26) the FM-1's own: GLO, PLAY (every kind's), the global rack;
//                                                "play.on" is PLAY's button (what the keys play on or off)
// The voice's mode (MODE_ID, among the common settings, first) remakes the elements as the FM-1 does: those of a kind
// the new mode keeps stay, new ones come from the factory voices.
// Each setting: { id, page, name, value, text, min, max, choices? }: value the number the panel turns, text what it
// reads as (real units), choices for a list (each value's text). Ids are the page and the name, lower case:
// "oscillator.coarse", "filter-1.cutoff", "envelope.rate-1".
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { makeDictionary } from './dictcore.mjs';
export { MODE_ID, makeDictionary } from './dictcore.mjs';

const here = fileURLToPath(new URL('.', import.meta.url));
export async function loadDictionary(wasmPath = here + 'dict.wasm') { return makeDictionary(readFileSync(wasmPath)); }
