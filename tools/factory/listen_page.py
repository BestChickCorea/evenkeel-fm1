#!/usr/bin/env python3
"""listen_page.py: a page for listening to factory-voice fits: for each voice, the SY77's recording, our voice, and
(for reference only, never shipped) Yamaha's own voice played by Evenkeel on the same waves.
usage: listen_page.py PILOT_DIR OUT_DIR  (reads PILOT_DIR/fit_*.txt and the WAVs beside them; writes OUT_DIR/index.html
and MP3s)"""
import glob, html, os, re, subprocess, sys

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out + '/audio', exist_ok=True)
rows = []
for txt in sorted(glob.glob(src + '/fit_*.txt')):
    key = os.path.basename(txt)[4:-4]                      # p1_01
    lines = open(txt).read().splitlines()
    m = re.match(r'voice (.*) \((.*)\), structure from preset slot (\d+)', lines[0])
    d = re.match(r'distance ([\d.]+) dB \(yardstick ([\d.]+) dB', lines[1])
    name, mode = m.group(1), m.group(2)
    bank = key[1]
    log = open(src + f'/fit_{key}.log').read()
    orig = re.search(r'structure from (.*?):', log).group(1)
    for tag, wav in (('hw', f'{src}/{key}.wav'), ('ours', f'{src}/fit_{key}.wav'), ('ref', f'{src}/fit_{key}-ref.wav')):
        subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-y', '-i', wav, '-codec:a', 'libmp3lame', '-b:a', '128k',
                        f'{out}/audio/{key}-{tag}.mp3'], check=True)
    rows.append((key, name, orig, bank, mode, float(d.group(1)), float(d.group(2))))

cards = []
for key, name, orig, bank, mode, dist, yard in rows:
    cards.append(f'''<article>
  <h2>{html.escape(name)} <small>after P{bank} "{html.escape(orig)}" · {html.escape(mode)}</small></h2>
  <div class="trio">
    <figure><figcaption>SY77 (your recording)</figcaption><audio controls preload="none" src="audio/{key}-hw.mp3"></audio></figure>
    <figure><figcaption>Ours</figcaption><audio controls preload="none" src="audio/{key}-ours.mp3"></audio></figure>
    <figure><figcaption>Yamaha's data in Evenkeel <i>(reference only)</i></figcaption><audio controls preload="none" src="audio/{key}-ref.mp3"></audio></figure>
  </div>
  <p class="num">Difference from the recording: ours {dist:.2f} dB · Yamaha's data in Evenkeel {yard:.2f} dB (the floor Evenkeel's engine and our waves allow)</p>
</article>''')

open(out + '/index.html', 'w').write(f'''<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Factory voices pilot</title>
<style>
:root {{ --bg:#f6f5f2; --ink:#1d1f22; --dim:#666b72; --card:#fff; --line:#e3e1dc; }}
@media (prefers-color-scheme: dark) {{ :root {{ --bg:#16181b; --ink:#e7e8ea; --dim:#9aa0a8; --card:#1f2226; --line:#2d3136; }} }}
body {{ margin:0; background:var(--bg); color:var(--ink); font:15px/1.5 system-ui, sans-serif; }}
main {{ max-width:980px; margin:0 auto; padding:24px 16px 48px; }}
h1 {{ font-size:1.4rem; margin:0 0 4px; }} .lede {{ color:var(--dim); margin:0 0 20px; }}
article {{ background:var(--card); border:1px solid var(--line); border-radius:10px; padding:14px 16px; margin:0 0 14px; }}
h2 {{ font-size:1.05rem; margin:0 0 10px; }} h2 small {{ color:var(--dim); font-weight:400; }}
.trio {{ display:grid; grid-template-columns:repeat(auto-fit, minmax(260px, 1fr)); gap:10px; }}
figure {{ margin:0; }} figcaption {{ font-size:.8rem; color:var(--dim); margin-bottom:4px; }} audio {{ width:100%; }}
.num {{ font-size:.8rem; color:var(--dim); margin:8px 0 0; }}
</style></head><body><main>
<h1>Factory voices: the pilot</h1>
<p class="lede">Each plays your recording's phrase: C2, C3, C4, C5, C3 soft, then a C major chord (the drum kit plays each key in turn). Ours take only the preset's layout from Yamaha's data (mode, algorithms, which waves, key ranges, effect types); every value is tuned to your recording, on the FM1's CC0 waves. The third player is for comparison only and never ships.</p>
{''.join(cards)}
</main></body></html>''')
print(len(rows), 'voices ->', out)
