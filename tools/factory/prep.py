#!/usr/bin/env python3
"""prep.py: a preset recording (from the collecting sessions) as the factory-voice fitter reads it.
usage: prep.py MANIFEST.json RECORDINGS_DIR "NN Name" OUT_PREFIX [RATE]
Writes OUT_PREFIX.wav (stereo, 16-bit, RATE, default 24000) and OUT_PREFIX.ev (one event a line: seconds status d1 d2),
the events moved by the session's measured latency so they line up with the audio."""
import json, subprocess, sys
man, folder, name, out = sys.argv[1:5]
rate = int(sys.argv[5]) if len(sys.argv) > 5 else 24000
m = json.load(open(man))
take = next(t for t in m['takes'] if t['file'].split('/')[-1] == name + '.flac')
subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-y', '-i', f'{folder}/{name}.flac', '-ar', str(rate), '-ac', '2',
                '-c:a', 'pcm_s16le', out + '.wav'], check=True)
lat = m.get('latencyMs', 0.0) / 1000.0
with open(out + '.ev', 'w') as f:
    for e in take['events']:
        b = [int(x, 16) for x in e['midi'].split()]
        f.write(f"{e['ms'] / 1000.0 + lat:.5f} {b[0]} {b[1]} {b[2] if len(b) > 2 else 0}\n")
print(out, take['description'], f"{take['lengthMs'] / 1000:.1f} s")
