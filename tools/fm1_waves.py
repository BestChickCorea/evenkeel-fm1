#!/usr/bin/env python3
"""fm1_waves: builds Evenkeel FM1's wave folder from the CC0 recordings named in waves/sources.txt.

  fm1_waves.py plan  SOURCES --vcsl-list FILE --vsco-list FILE    which recordings each wave would use (from the
                                                                   libraries' file lists; nothing downloaded)
  fm1_waves.py paths SOURCES --vcsl-list FILE --vsco-list FILE    the files to fetch, one "lib<TAB>path" a line
  fm1_waves.py build SOURCES VCSL_DIR VSCO_DIR OWN_WAVES OUT_DIR  the wave folder: Evenkeel's own waves (OWN_WAVES,
                                                                   Evenkeel's Wave ROM folder) for "own", the
                                                                   recordings made into waves for the rest

The output is a folder of WAVs named as Evenkeel reads them ("026 Strings C3.wav": wave number, name, root note in
Yamaha's naming, C3 = MIDI 60; card waves "c003 ..."), 16-bit mono 44.1 kHz with a sampler chunk for the loop, which
evk_pocketrom then packs into the FM1 wave ROM.
"""
import os
import re
import shutil
import struct
import sys
import wave

import numpy as np

NOTE_RE = re.compile(r'(?<![A-Za-z])([A-G])(#?)(-?\d)(?=[_.\s]|$)')
SEMI = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
SR = 44100
# The libraries name notes the scientific way (C4 = middle C = MIDI 60); "build" checks this against the pitch it
# measures and says so where a recording disagrees.
LIB_C4 = 60
MAX_ZONES = 16          # recordings kept per wave (the ROM builder shares out the bytes anyway)
MIN_SPACING = 4         # semitones between kept recordings
# Waves the SY77 pitches an octave off the key (Evenkeel's WaveBank::presetOctave): the guitars and basses, cello and
# contrabass, sitar and a few synth waves an octave below, piccolo, xylophone and glockenspiel an octave above. Their
# files carry the shifted root, as Evenkeel's own wave folder does, so a voice plays in the octave the SY77 plays it in.
PRESET_OCTAVE = {**{n: -1 for n in (7, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 27, 28, 29, 30, 46, 47, 48, 49, 53)},
                 **{n: 1 for n in (40, 50, 51)}}
HIT_MAX = {'hit': 4.0, 'attack': 0.35}   # seconds kept of a one-shot


def parse_sources(path):
    out = []
    for line in open(path, encoding='utf-8'):
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        f = [x.strip() for x in re.split(r'\s+\|(?=\s|$)', line.rstrip('\n'))]
        w = {'wave': f[0], 'name': f[1], 'src': f[2]}
        if w['src'] != 'own':
            w['folders'] = [x.strip() for x in f[3].split(';')]
            w['pattern'] = f[4]
            w['kind'] = f[5]
        out.append(w)
    return out


def midi_of(filename):
    m = NOTE_RE.search(filename)
    if not m:
        return None
    return (int(m.group(3)) + 1) * 12 + SEMI[m.group(1)] + (1 if m.group(2) else 0) + (LIB_C4 - 60)


def yamaha_name(midi):
    return f"{NAMES[midi % 12]}{midi // 12 - 2}"


def wave_label(w):
    return f"c{int(w['wave'][1:]):03d}" if w['wave'].startswith('c') else f"{int(w['wave']):03d}"


def choose(w, listing):
    """The recordings for one wave: files in its folders matching its pattern, one per note, thinned."""
    by_note, unpitched = {}, []
    for folder in w['folders']:
        pre = folder + '/'
        for p in sorted(listing):
            if not p.startswith(pre) or not p.lower().endswith('.wav'):
                continue
            rel = p[len(pre):]                       # the path inside the folder: patterns can name subfolders
            if w['pattern'] and not re.search(w['pattern'], rel):
                continue
            n = midi_of(rel.split('/')[-1])
            if n is None:
                unpitched.append(p)
            elif n not in by_note:
                by_note[n] = p
    if not by_note:
        return [(None, unpitched[-1])] if unpitched else []   # (the last by name: usually the loudest layer)
    notes = sorted(by_note)
    keep = [notes[0]]
    for n in notes[1:]:
        if n - keep[-1] >= MIN_SPACING:
            keep.append(n)
    if notes[-1] != keep[-1] and notes[-1] - keep[-1] >= 2:
        keep.append(notes[-1])
    while len(keep) > MAX_ZONES:   # drop every other inner one until it fits
        keep = keep[:1] + keep[1:-1][1::2] + keep[-1:]
    return [(n, by_note[n]) for n in keep]


def listings(args):
    lists = {}
    for lib in ('vcsl', 'vsco'):
        k = args.index(f'--{lib}-list')
        lists[lib] = [x for x in open(args[k + 1], encoding='utf-8').read().split('\n') if x]
    return lists


# ---- audio ----

def read_wav(path):
    with wave.open(path, 'rb') as f:
        ch, width, rate, n = f.getnchannels(), f.getsampwidth(), f.getframerate(), f.getnframes()
        raw = f.readframes(n)
    if width == 2:
        x = np.frombuffer(raw, '<i2').astype(np.float64) / 32768
    elif width == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
        x = ((b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)) << 8 >> 8) / 8388608.0
    elif width == 4:
        x = np.frombuffer(raw, '<i4').astype(np.float64) / 2147483648.0
    else:
        x = (np.frombuffer(raw, np.uint8).astype(np.float64) - 128) / 128
    return x.reshape(-1, ch).mean(axis=1), rate


def read_any(path):
    try:
        return read_wav(path)
    except wave.Error:
        # 32-bit float or other formats the wave module refuses: scipy reads them
        from scipy.io import wavfile
        rate, x = wavfile.read(path)
        x = x.astype(np.float64)
        if x.ndim > 1:
            x = x.mean(axis=1)
        if np.issubdtype(x.dtype, np.integer):
            x /= np.iinfo(x.dtype).max
        return x, rate


def resample(x, rate):
    if rate == SR:
        return x
    from scipy.signal import resample_poly
    from math import gcd
    g = gcd(rate, SR)
    return resample_poly(x, SR // g, rate // g)


def measure_pitch(x):
    """The fundamental of the steadiest part, in MIDI note numbers (None if it has no clear pitch)."""
    n = len(x)
    if n < 8192:
        return None
    seg = x[n // 4: n // 4 + 8192] if n > 16384 else x[: 8192]
    seg = seg - seg.mean()
    if np.max(np.abs(seg)) < 1e-4:
        return None
    ac = np.fft.irfft(np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 32768)) ** 2)[:4000]
    lo, hi = int(SR / 2000), int(SR / 25)
    ac /= ac[0]
    k = lo + int(np.argmax(ac[lo:hi]))
    if ac[k] < 0.5:
        return None
    # the first peak close to the best one is the period (avoids octave-low picks)
    for d in range(1, 5):
        kk = k // (d + 1)
        if kk >= lo and ac[kk - 2:kk + 3].max() > 0.9 * ac[k]:
            k = kk - 2 + int(np.argmax(ac[kk - 2:kk + 3]))
    if 0 < k < len(ac) - 1:   # parabolic refinement
        a, b, c = ac[k - 1], ac[k], ac[k + 1]
        k = k + 0.5 * (a - c) / (a - 2 * b + c + 1e-12)
    if not np.isfinite(k) or k <= 1:
        return None
    return 69 + 12 * np.log2(SR / k / 440)


def rings(x):
    """Seconds from the peak until the sound has fallen 40 dB below it (for good). Levels over 50 ms, so a click
    doesn't count as the peak."""
    win = 2205
    rms = np.sqrt(np.convolve(x * x, np.ones(win) / win, mode='same')) + 1e-12
    p = int(np.argmax(rms))
    above = np.nonzero(rms[p:] > rms[p] * 0.01)[0]
    return (above[-1] if len(above) else 0) / SR


def trim_start(x):
    peak = np.max(np.abs(x)) + 1e-12
    i = int(np.argmax(np.abs(x) > peak * 10 ** (-45 / 20)))
    return x[max(0, i - 32):]


def fade_end(x, seconds):
    n = min(len(x), int(seconds * SR))
    x = x[:n].copy()
    # end where it falls below -60 dB of its peak, with a short fade
    env = np.abs(x)
    peak = env.max() + 1e-12
    above = np.nonzero(env > peak * 1e-3)[0]
    end = min(n, (above[-1] + 1) if len(above) else n)
    x = x[:end]
    f = min(len(x), int(0.02 * SR))
    if f > 1:
        x[-f:] *= np.linspace(1, 0, f)
    return x


def held_decay(x):
    """A struck or plucked sound held at a level a little way into its decay, so it can loop (the element's EG puts
    the rest of the decay back), as the SY77's own waves for these sounds do: they ring on for about half a second,
    then loop. It is held from 0.4 s after the peak, or from where it has fallen 12 dB, whichever comes first.
    Returns (x, a, b): the span to loop in."""
    win = 512
    rms = np.sqrt(np.convolve(x * x, np.ones(win) / win, mode='same')) + 1e-9
    p = int(np.argmax(rms))
    after = np.nonzero(rms[p:] < rms[p] * 10 ** (-12 / 20))[0]
    s0 = p + min(int(0.4 * SR), int(after[0]) if len(after) else int(0.4 * SR))
    s0 = max(s0, p + int(0.03 * SR))
    end = min(len(x), s0 + int(0.5 * SR))
    if end - s0 < SR // 5:
        return x, -1, -1
    y = x[:end].copy()
    gain = np.minimum(rms[s0] / rms[s0:end], 30.0)
    ramp = np.minimum(1.0, np.arange(end - s0) / (0.01 * SR))
    y[s0:end] *= 1 + (gain - 1) * ramp
    return y, s0 + int(0.05 * SR), end - 256


def find_loop(x, midi, span=None):
    """A sustain loop in the steady part: whole periods, where the two ends match best. Returns (x, start, end)."""
    n = len(x)
    if span:
        a, b = span
    else:
        win = 1024
        rms = np.sqrt(np.convolve(x * x, np.ones(win) / win, mode='same'))
        peak = rms.max() + 1e-12
        steady = np.nonzero(rms > peak * 0.5)[0]
        if len(steady) < SR // 4:
            return x, -1, -1
        a, b = steady[0] + SR // 10, steady[-1] - SR // 20
        if b - a < SR // 5:
            return x, -1, -1
    period = SR / (440 * 2 ** ((midi - 69) / 12)) if midi is not None else None
    # the loop starts soon after the attack (a), so the wave is its attack and then the loop, which keeps it short
    # for the ROM: up to 0.6 s of loop, long enough to keep some life in it
    target = min(b - a, int(0.6 * SR))
    best, best_err = None, 1e9
    if period:
        k = max(1, int(round(target / period)))
        for kk in range(max(1, k - 6), k + 1):
            length = int(round(kk * period))
            for s in range(a, min(a + 3000, b - length), 4):
                e = s + length
                if e + 64 > n:
                    break
                err = np.sum((x[s:s + 64] - x[e:e + 64]) ** 2)
                if err < best_err:
                    best_err, best = err, (s, e)
    else:
        for s in range(a, a + 2000, 4):
            for e in range(s + target - 1500, min(s + target, n - 64), 2):
                err = np.sum((x[s:s + 64] - x[e:e + 64]) ** 2)
                if err < best_err:
                    best_err, best = err, (s, e)
    if not best:
        return x, -1, -1
    s, e = best
    # crossfade the loop's end into its start so the seam is smooth
    xf = min(1024, (e - s) // 4)
    y = x[:e].copy()
    ramp = np.linspace(0, 1, xf)
    y[e - xf:e] = y[e - xf:e] * (1 - ramp) + x[s - xf:s] * ramp
    return y, s, e


def note_of_file(f):
    """The root note of a file in Evenkeel's naming ("026 Strings F#3.wav" -> 66)."""
    m = re.search(r' ([A-G]#?)(-?\d+)\.wav$', f)
    return (int(m.group(2)) + 2) * 12 + SEMI[m.group(1)[0]] + (1 if '#' in m.group(1) else 0) if m else 60


def loudness(x):
    """RMS over the first half second after the attack: what the ear takes as the wave's level."""
    a = int(np.argmax(np.abs(x) > np.max(np.abs(x)) * 0.1)) if len(x) else 0
    seg = x[a: a + SR // 2]
    return float(np.sqrt(np.mean(seg * seg))) if len(seg) else 0.0


def write_wav(path, x, midi, loop):
    pcm = np.clip(np.round(x * 32767), -32767, 32767).astype('<i2').tobytes()
    chunks = b'fmt ' + struct.pack('<IHHIIHH', 16, 1, 1, SR, SR * 2, 2, 16) + b'data' + struct.pack('<I', len(pcm)) + pcm
    if len(pcm) % 2:
        chunks += b'\0'
    s, e = loop
    unity = midi if midi is not None else 60
    if s >= 0:
        smpl = struct.pack('<IIIIIIIII', 0, 0, int(1e9 / SR), unity, 0, 0, 0, 1, 0) + struct.pack('<IIIIII', 0, 0, s, e - 1, 0, 0)
    else:
        smpl = struct.pack('<IIIIIIIII', 0, 0, int(1e9 / SR), unity, 0, 0, 0, 0, 0)
    chunks += b'smpl' + struct.pack('<I', len(smpl)) + smpl
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks)


def build(sources, roots, own_dir, out_dir):
    ws = parse_sources(sources)
    os.makedirs(out_dir, exist_ok=True)
    for f in os.listdir(out_dir):
        if f.lower().endswith('.wav'):
            os.remove(os.path.join(out_dir, f))
    own_files = sorted(os.listdir(own_dir))
    # Evenkeel's folder-wide level ("+10.2" dB: its waves are kept 16-bit below full scale); every file here is
    # levelled against Evenkeel's own, so the same gain applies to all of them
    if os.path.exists(os.path.join(own_dir, 'gain.txt')):
        shutil.copy(os.path.join(own_dir, 'gain.txt'), os.path.join(out_dir, 'gain.txt'))
    listing = {lib: [os.path.relpath(os.path.join(d, f), root).replace(os.sep, '/')
                     for d, _, fs in os.walk(root) for f in fs] for lib, root in roots.items()}
    report = []
    for w in ws:
        label = wave_label(w)
        if w['src'] == 'own':
            for f in own_files:
                if f.startswith(label + ' '):
                    shutil.copy(os.path.join(own_dir, f), os.path.join(out_dir, f))
            continue
        picks = choose(w, listing[w['src']])
        if not picks:
            report.append(f"{label} {w['name']}: no recordings found, Evenkeel's own wave kept")
            for f in own_files:
                if f.startswith(label + ' '):
                    shutil.copy(os.path.join(own_dir, f), os.path.join(out_dir, f))
            continue
        # the recordings, and the octave they really sound in: some folders name middle C "C3", some "C4", so the
        # names give the note and the measured pitch the octave (the commonest answer across the wave's recordings)
        raw, votes = [], []
        for midi, rel in picks:
            x, rate = read_any(os.path.join(roots[w['src']], rel))
            x = trim_start(resample(x, rate))
            raw.append((midi, rel, x))
            m = measure_pitch(x) if midi is not None else None
            if m is not None:
                d = m - midi
                k = int(round(d / 12))
                if abs(d - 12 * k) < 0.5:
                    votes.append(k)
        shift = 12 * max(set(votes), key=votes.count) if votes else 0
        if shift:
            report.append(f"{label} {w['name']}: the file names are {shift // 12:+d} octave{'s' if abs(shift) > 12 else ''} off the pitch; corrected")
        octave = 0 if w['wave'].startswith('c') else PRESET_OCTAVE.get(int(w['wave']), 0)
        kind = w['kind']
        if kind == 'auto':
            # the rule, the same for every wave: a sound that rings or holds (more than 0.6 s before it falls 40 dB
            # below its peak) loops; a short hit plays once. Judged on the median of the wave's recordings, so a wave is
            # one or the other across the keyboard and one odd take doesn't decide.
            kind = 'loop' if float(np.median([rings(r[2]) for r in raw])) > 0.6 else 'hit'
        zones = []
        for midi, rel, x in raw:
            midi = midi + shift if midi is not None else None
            if kind == 'loop':
                y, s0, e0 = find_loop(x, midi)
                if s0 < 0:
                    held, a, b = held_decay(x)
                    if a >= 0:
                        y, s0, e0 = find_loop(held, midi, (a, b))
                if s0 < 0:
                    y = fade_end(x, 4.0)
                    report.append(f"{label} {w['name']}: {os.path.basename(rel)} couldn't be looped, kept as a one-shot")
                zones.append((midi, y, (s0, e0)))
            else:
                zones.append((midi, fade_end(x, HIT_MAX[kind]), (-1, -1)))
        if kind == 'loop' and len(zones) > 1:
            # sustained waves: every recording at the same loudness, so the wave keeps one level across the keyboard
            # (a section pooled from cellos to violins, or one recorded at different distances, would jump otherwise),
            # and whichever recording the FM1's ROM keeps stands for the rest
            ref_level = np.median([loudness(z[1]) for z in zones])
            zones = [(m, x * (ref_level / max(loudness(x), 1e-9)), lp) for m, x, lp in zones]
        peak = max(np.max(np.abs(z[1])) for z in zones) + 1e-12
        # level: as loud as Evenkeel's own wave of the same number, whose level was matched to the SY77's (measured
        # on recordings of it), so the voices keep their balance between elements
        own = [f for f in own_files if f.startswith(label + ' ')]
        gain = 0.89 / peak
        if own:
            ref = min(own, key=lambda f: abs(note_of_file(f) - 60))
            rx, rr = read_any(os.path.join(own_dir, ref))
            ours = min(zones, key=lambda z: abs((z[0] if z[0] is not None else 60) - 12 * octave - 60))
            want, have = loudness(rx), loudness(ours[1] * gain)
            if want > 0 and have > 0:
                g = want / have
                gain *= min(g, 0.95 / (peak * gain))   # never past full scale
        for midi, x, loop in zones:
            if midi is not None:
                midi -= 12 * octave
            note = yamaha_name(midi) if midi is not None else 'C3'
            write_wav(os.path.join(out_dir, f"{label} {w['name']} {note}.wav"), x * gain, midi, loop)
        report.append(f"{label} {w['name']}: {len(zones)} recording{'s' if len(zones) != 1 else ''} ({w['src']}), {'looped' if kind == 'loop' else 'one-shot'}")
    return report


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 1
    cmd, sources = argv[1], argv[2]
    if cmd in ('plan', 'paths'):
        lists = listings(argv)
        for w in parse_sources(sources):
            if w['src'] == 'own':
                if cmd == 'plan':
                    print(f"{wave_label(w)} {w['name']:<11} own")
                continue
            picks = choose(w, lists[w['src']])
            if cmd == 'plan':
                notes = ' '.join(yamaha_name(n) if n is not None else '-' for n, _ in picks)
                print(f"{wave_label(w)} {w['name']:<11} {w['src']} {len(picks):2} {notes if picks else 'NOTHING MATCHES'}")
            else:
                for _, p in picks:
                    print(f"{w['src']}\t{p}")
        return 0
    if cmd == 'build' and len(argv) >= 7:
        for line in build(sources, {'vcsl': argv[3], 'vsco': argv[4]}, argv[5], argv[6]):
            print(line)
        return 0
    print(__doc__)
    return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
