// SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
// Evenkeel FM1 - what the settings do, for the MCP server's assistant: the reference topics and a line for each kind
// of setting (by its page and name, as the FM-1's panel names them).

import { MX_PRESETS } from '../../web/installer/mxpresets.js';
const MX_PRESETS_TEXT = MX_PRESETS.map(p => `"${p.name}" (${p.description})`).join('; ');
export const REFERENCE = {
  voice: `A voice has a mode and 1, 2 or 4 elements (or is a drum set):
- Modes: 1FM/2FM/4FM mono (one note at a time), 1FM/2FM poly, 1WM/2WM/4WM poly (sample elements, "WM"/"AWM"), 1FM+1WM, 2FM+2WM, drum set. Four-element voices cost the most voices and processor.
- Each element has a level, a detune, a note shift, a key range (lowest/highest note) and velocity range (so elements can split or layer), a pan, and outputs 1/2 (which effect chain it feeds).
- Common settings: volume, the wheel and aftertouch's pitch bend, portamento, random pitch, micro tuning, and the voice's effects.
- An FM element is six operators wired by an algorithm, with its own LFO, pitch envelope and two filters. A sample element plays a wave (a sampled instrument, a drum, a single cycle or a model engine) through an envelope, LFO, pitch envelope and two filters.
- Changes are heard at once; some (an envelope's shape, a wave) on the next note.`,
  fm: `FM: an operator is a sine (or other wave) oscillator with its own envelope and output level.
- The algorithm (1-45) says which operators modulate which: a carrier is heard, a modulator changes a carrier's tone. "Input 1/2 from" and the levels show the wiring; "Stores to" and "Feedback" make an operator feed back on itself or others (more feedback: buzzier, saw-like, then noise).
- A modulator's output level is its depth: higher is brighter and more complex. A carrier's output level is its loudness. Level 0-127; about 8 steps is twice or half as loud.
- Frequency: ratio (coarse 0.5, 1, 2 ... 31 times the note, fine for in-between) or fixed (Hz, the same on every key). Whole-number ratios sound harmonic (organs, brass, strings); odd ratios like 3.5 or 1.41 sound bell-like or metallic. Detune a carrier a little for chorus.
- Brightness over time comes from a modulator's envelope: a fast-decaying modulator gives a bright attack that mellows (piano, EP, plucked); a slow rise gives a swell (brass).
- Velocity sensitivity on a modulator makes harder playing brighter; on a carrier, louder.
- Keyboard scaling (break points, offsets) changes level across the keys: lower modulators high up to keep the top from getting harsh.`,
  envelopes: `Envelopes (SY77 style): rates 0-63, higher is faster; levels 0-63 (or -64..63 for pitch).
- Rate 1 goes from level 0 to level 1, rate 2 to level 2, rate 3 to level 3, rate 4 to level 4 (held while the key is down); release 1 and 2 after the key is let go. Hold/Rate 1 on sample elements can hold before the attack.
- An instant attack: rate 1 at 63. A slow swell: rate 1 around 20-35. A pluck or piano: fast attack, decaying rates 2-4 around 20-40 with level 4 at 0 (or low). An organ: everything at 63, levels at 63.
- Release rates: higher is a shorter tail. Pads: release 15-30; plucks and keys: 35-50.
- Rate scaling makes higher notes' envelopes faster (as real instruments do). Rate velocity makes harder notes' envelopes faster.
- The pitch envelope bends the pitch (levels around 0 = no bend): a short drop at the start gives a "blip" or brass attack.`,
  filters: `Each element has two filters (Filter 1 and 2), then resonance:
- Type: low-pass (thru the lows: darker as the cutoff falls), high-pass (thinner as the cutoff rises), or thru (off).
- Cutoff 0-127 (shown in Hz). "Moved by" and the filter's own envelope (levels and rates, like an amp envelope) sweep it per note: a falling filter envelope gives a pluck or "wow".
- Resonance 0-99 emphasises the cutoff: higher is more nasal, then whistling.
- Velocity: harder notes open the filter. LFO sens: the LFO wobbles the cutoff (wah).
- Keyboard scaling (break points, offsets) moves the cutoff with the key, so high notes are as bright as low ones.`,
  samples: `Sample elements ("WM"): the source and wave:
- Wave: one of 112 sampled waves (piano, strings, brass, voices, textures, noises) or the 12 drum waves; Single cycle: a short repeating wave (32 kinds); Model engine: a modelled instrument (plucked string, tonewheel organ, struck modes, scanned string, formant voice, analog, wave morph, synth drum), each with its own settings on the element's model page and presets.
- Character: drive (warmth to distortion) and crush (lo-fi).
- Its envelope, LFO, pitch envelope and filters work as an FM element's.
- An FM element can take a sample element as an input (an operator's "Input from: Sample element").`,
  effects: `Effects: two modulation units (chorus, flanger, symphonic, tremolo...) and two reverb/delay units (halls, rooms, plates, delays, early reflections, EQ, distortion...).
- Mode says how they're chained (serial or parallel); stereo mix 1/2.
- Each unit: type, balance (dry/wet), level, and its type's own settings (named as the type has them: reverb time, delay times, feedback, LPF...). Elements feed them by their outputs 1/2.
- The settings' "Effects from" can make one global rack shared by all voices.`,
  multi: `A multi: 16 parts, each a voice (Internal A1-D16) on its own MIDI channel (part n on channel n), with its own volume, pan, tune, note shift and outputs, and one effects rack for the whole multi.
- Each part answers its own channel: play_notes with channel = the part number to hear that part. The FM-1's own keys play on its keys channel (a setting), so they play one part.
- select_multi plays a multi (multi mode); select_voice goes back to playing one voice (voice mode). In multi mode, set_parameters with multi true changes the multi (part with part 1-16); a part's voice is "Voice" (an Internal slot, or off).
- To change a part's sound, change that voice: select_voice it (voice mode), edit, store_voice to its slot, then select_multi again.
- store_multi stores the multi in an Internal multi 1-16 (only when the person asks).`,
  play: `PLAY: what the FM-1's keys (and MIDI notes in) play, set in the settings (list_parameters settings true):
- play.on turns it on or off; play.kind: Hold (notes held until the next), Arpeggio, Turing (a looping random melody, length steps, change % how often a step changes, on a scale and key), Markov (learns the notes you play and wanders through them), Chords (each key plays a chord in the scale and key).
- play.tempo (bpm), play.rate (1/4 to 1/32), play.gate (how much of each step sounds); arpeggio.order, play.octaves, arpeggio.latch (keeps going after the keys are let go), play.chord.
- It plays from held notes: play_notes with long durations (a chord held 4-8 s) to hear an arpeggio or a pattern, and ask the person.`,
  matrix: `The mod matrix (a voice's, Evenkeel FM1 0.9.27 or later): 4 routes, each a source, a destination, an amount (-100..100 % of the destination's range), a curve, an element (or every), an operator (or every) and a smoothing time.
- Sources: Main LFO, Sub LFO, Pitch EG, Filter EG, Velocity, Key, Mod wheel, Wheel 2, Aftertouch, Breath, Foot, Expression, Bend, Random (per note), Tempo LFO1/2 (sine, triangle, saws, square, sample and hold, 4 bars to 1/32, on the beat or restarting at each note), Lane A/B (up to 16 steps of -100..100 on the beat, gliding or not).
- Destinations and what 100% is: Pitch 12 semitones (an octave: a lane step of 58 is a fifth, 100 an octave), Op level 24 dB, Cutoff 64 steps, Resonance its whole range, Level 24 dB, Pan full left/right, LFO speed 4 times, Vibrato/Tremolo depth 127.
- The beat: PLAY's tempo (settings: play.tempo), or MIDI clock from a DAW while it comes.
- Ids: mod-route-1.source, .destination, .amount, .curve, .element, .operator, .smooth (routes 1-4); tempo-lfos.lfo-1-rate, lfo-1-shape, lfo-1-restart (and 2); lane-a.length, .rate, .glide; lane-a-steps.step-1 .. step-16 (and lane-b). A 4FM mono voice has no lanes; a drum set no matrix.
- On the FM-1: the LFO button, pressed again for each route, the tempo LFOs and the lanes.
- Ready-made (mod_matrix preset): ${MX_PRESETS_TEXT}.`,
  recipes: `Common changes:
- Darker / mellower: lower the filters' cutoff, or lower the FM modulators' output levels (not the carriers').
- Brighter / more bite: raise the modulators' levels or the cutoff; a little resonance.
- Softer attack: lower envelope rate 1 (on the carriers, and the modulators for less click). Snappier: rate 1 at 63.
- Longer / shorter tail: lower / raise the release rates; for keys and plucks, also the decay rates 2-4.
- More motion: LFO to pitch (vibrato), amp (tremolo) or filter; detune elements a few steps against each other; chorus in the effects.
- Bell or metallic: a modulator at a non-whole ratio (3.5, 1.41, 7.07) with a fast-decaying envelope.
- Thicker: layer elements an octave apart (note shift +12/-12) or detuned; more chorus.
- More space: raise the reverb's balance or time; less: lower them.
Keep changes small (a few steps on rates and levels), play_notes, and ask the person.`,
};

/* a line for a setting, by page and name (the panel's words); null when the name says it */
const HINTS = [
  [/envelope|eg/i, /^rate|eg rate/i, 'speed of that stage: higher is faster (63 instant)'],
  [/envelope|eg/i, /^release/i, 'after the key is let go: higher is a shorter tail'],
  [/envelope|eg/i, /^level|eg level/i, 'how far that stage goes (0-63)'],
  [/envelope/i, /^delay$/i, 'waits before the envelope starts'],
  [/.*/, /rate scaling/i, 'higher notes faster'],
  [/^main$/i, /^time$/i, 'portamento time: the glide between notes (0 none, higher slower)'],
  [/^play$/i, /^tempo$/i, 'beats a minute'],
  [/^play$/i, /^gate$/i, 'how much of each step a note sounds'],
  [/^play$/i, /^change$/i, 'how often the pattern changes a note'],
  [/output level/i, /^output level$/i, 'a carrier: its loudness; a modulator: how bright (its depth)'],
  [/oscillator/i, /^coarse$/i, 'the frequency: a ratio of the note (or Hz when fixed)'],
  [/oscillator/i, /^fine$/i, 'between the coarse steps'],
  [/oscillator/i, /^detune$/i, 'a little sharp or flat: chorus against another'],
  [/algorithm/i, /^algorithm$/i, 'which operators modulate which (1-45): changes the whole wiring'],
  [/algorithm/i, /input . from/i, 'what modulates this operator'],
  [/algorithm/i, /input . level/i, 'how much'],
  [/filter/i, /^cutoff$/i, 'where the filter starts: low-pass lower is darker'],
  [/filter/i, /^type$/i, 'low-pass, high-pass or thru (off)'],
  [/resonance/i, /^resonance$/i, 'emphasis at the cutoff: nasal, then whistling'],
  [/sensitivity/i, /^velocity$/i, 'how much harder playing raises it'],
  [/lfo/i, /speed/i, 'how fast the wobble'],
  [/lfo/i, /pitch depth|pmod/i, 'vibrato'],
  [/lfo/i, /amp depth|amod/i, 'tremolo'],
  [/lfo/i, /filter depth/i, 'wah'],
  [/element/i, /^level$/i, 'the element\'s loudness in the voice'],
  [/element/i, /note shift/i, 'semitones: +12 an octave up'],
  [/element/i, /lowest|highest/i, 'the keys or velocities it plays on (splits and layers)'],
  [/effects|modulation|reverb/i, /^balance$/i, 'dry to wet'],
  [/effects|modulation|reverb/i, /^type$/i, 'the effect: its own settings follow it'],
];
export function hintFor(page, name) {
  for (const [p, n, h] of HINTS) if (p.test(page) && n.test(name)) return h;
  return null;
}
