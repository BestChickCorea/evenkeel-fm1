# SPDX-License-Identifier: AGPL-3.0-or-later
# usage: names.py IMAGE.J01img ...   (an image with P1 in its name gets Preset 1's names, any other Preset 2's; no image: just the checks)
# Evenkeel FM1 factory names: original names in place of the ones that echoed the SY77's presets slot for slot.
import sys, re
P1 = ["Hall Grand","Silk Air","Tine Keys","Smoky Alto","Horn Choir","Campfire","Sea Glass","Mellow Hrn",
      "Saloon Pno","Upright","Quartet","Lounge Org","Snarl Lead","Shapeshift","Daydream","Howl Voice",
      "Bright Grd","Wheel Grd","Octave Pno","Stage Pno","Wide Pno","Stack EP","CrystalPno","Velvet EP",
      "Wah Clav","Snap Clav","Music Box","Baroque Kb","Drawbars","Nave Pipes","Bright Tp","Two Tps",
      "Cup Mute","Swing Band","Brass Sect","Retro Brs","Fanfare","Poly Brass","Saw Brass","Punch Brs",
      "Soft Horns","Sweep Brs","Horn Line","Breathy Sx","Gritty Ten","Silver Fl","Woody Clar","Shawm",
      "Big Score","Vintage EP","Lush EP","Groove Org","Soft Organ","Bass Pipes","Panpipes","Feedback",
      "Power 5th","Pop Bass","Hard Sync","Big Strgs","Stereo Str","Movie Strg","Vowel Oo","Overture"]
P2 = ["Sax Four","Strummer","Thick Gtr","Twang Gtr","Jangle","Classical","Palm Mute","Archtop",
      "Plectrum B","Unfretted","Round Bass","Mono Bass","Rubber Bs","Pocket Bs","Walking B","Airy Bass",
      "Solo Vln","Plucked St","Low Bows","Warm Cello","Smooth Str","Analog Str","Bright Str","Vowel Ah",
      "Ghosts","Cantor","Vibraphone","Rosewood","Delay Pick","Soft Mallt","Steel Tine","Wind Chime",
      "Sanshin","Zither","Drone Lute","Calypso","Concert Hp","Musette","Blues Harp","Arp Harp",
      "Sitar Clav","Jungle","Soft Bell","Whistler","Square Ld","Strap Lead","Glide Lead","Nomad",
      "Horns+Str","New Era","Release","Haze","Deep Space","Brimstone","Battle Pad","Sea Voice",
      "Filter Swp","Sync Pad","Warm Saw","Sparkle","Velvet Pad","Ring Mod","Studio Kit","Room Kit"]
M1 = ["Evenkeel Band","Keys and Strings","Keyboard Rack","Brass and Winds","Stage Mix","Winds and Strings","Keys Galore"]
M2 = ["Global Band","Strings and Bass","Mallets and Voices","World Instruments","Cinematic Pads","Synth Leads","Chamber Orchestra"]
# the SY77's own 128 preset names (Owner's Manual voice list), kept only as hashes: SHA-1 of the name in lower case with
# everything but letters and digits taken out, first 12 hex digits. Ours must not match them.
YAMAHA_SHA1 = {
    '00cc954bfc8d', '015e429180dd', '02567b7a33d1', '04a10fcf5fb6', '04e2f76d80a4', '059a5bc2ebf5', '05ab5c35696d',
    '06384a70e1eb', '07c000bec02d', '0b859a6ffc34', '0bcd9af79f2d', '14d83bd44a01', '1578c1797032', '15d3dc59d218',
    '1c163470c90c', '1d256e9ad20c', '1d2754f2d537', '1f86e515aa56', '200d55b81edb', '201f8040fd9c', '21fd08c6c931',
    '247712204a1d', '26cc0fd5d687', '280c0797bf4c', '287e4b7ccd71', '2a6e445c4bbf', '2bdf3ecbc5f9', '2cb0ac5f2a86',
    '2f1c08d42307', '30fdf48a7ea7', '37709c092a36', '3afe4fe5b4f4', '3cf883f1e149', '3f4910d70375', '43d14102c46e',
    '4807dce27db1', '49588ea9d788', '4a6537a06899', '4b1cda466a80', '4d77834cdc66', '4f8fbcc58252', '50ac320b0f5d',
    '50f55a1b0e48', '51e3dd481a75', '52ac1caebdbc', '567966bab733', '5dce146d846c', '5de3cea13e32', '5f6d90dd0675',
    '60c0e0ff7430', '63f6370d2bb4', '65c5a25f7c16', '66e2d3fb0651', '6858c0437293', '698123a0c887', '6a4e2cb17ae7',
    '6c69fdad86a7', '6ceb89624449', '6cfd988f50d4', '6d8afe47232c', '7820fb00e942', '792883c4eebc', '79d6405737c7',
    '7b3c086b3ded', '7b3d8359214c', '7d718f09a6bf', '7f047b90d1d9', '8031612e64d6', '82b2baee395d', '861c09eaa3e8',
    '866f2bc0e72d', '8731d0c888ac', '8f0881387e93', '9032fec2ef71', '92de9ca83635', '95991043db7b', '983f0a6499dd',
    '996bdc034cd0', '99aae87d36d5', '9bd4c6f36d87', '9c7269a55c75', '9ea73fe64555', '9eed57b20b83', '9ef230a9d9e8',
    '9f5c23823523', 'a3c41e8445b1', 'a48c3a57b904', 'a500d5ca76c6', 'a9210a7612f9', 'aa8c05be452d', 'ab89fc557040',
    'ad1a6566df98', 'b0c98d66c5e0', 'b1015aa66ba2', 'ba6665281a61', 'bc2af7bf1ecf', 'bd71e4040766', 'c3e37f7f192b',
    'c8e1adda0cf0', 'c915cf8ff42a', 'c93e9c3ae64e', 'ca491ed46c51', 'caa37490df17', 'cb2342d96ce5', 'ce46fed269f9',
    'ce9f80f84191', 'cef81f7db6fe', 'd1391a0e8e22', 'd1d1aab7f6e9', 'd1f7d0e0943c', 'd28127f98038', 'd70abc6a9aa0',
    'dbb9e9393a54', 'dd6d22b2f6e7', 'dedef2ce6048', 'e3204ed39f89', 'e64baf08899f', 'ea594529470e', 'ea99fb849eee',
    'ed953e516ddc', 'f0813c186619', 'f135d22cc387', 'f2b97fd2e491', 'f460d77361bd', 'f4ab232b78d0', 'f67a1883f392',
    'f843a0b6cb5a', 'fcf95c90149b'}
MODELS = ["Koto","Nylon","Pizz","Harp","Shamisen","Harpsi","Jazz Perc","Full Organ","Gospel","Onions","Whiter","Flute 8'","Principal",
          "Full Pipes","Flute Pipe","Marimba","Vibes","Glock","Bell","Glass","Tine","Plate","Drum","Scan Pluck","Scan Hammer",
          "Scan Drift","Scan Grit","Bass Ah","Tenor Oh","Alto Ee","Soprano Ah","Choir Oo"]
norm = lambda s: re.sub(r'[^a-z0-9]', '', s.lower())
def check():
    allv = P1 + P2; bad = 0
    assert len(P1) == 64 and len(P2) == 64
    for n in allv:
        if len(n) > 10: print('too long', n); bad += 1
    for n in set(allv):
        if allv.count(n) > 1: print('dup', n); bad += 1
    import hashlib
    h = lambda x: hashlib.sha1(norm(x).encode()).hexdigest()[:12]
    for n in allv + M1 + M2:
        if h(n) in YAMAHA_SHA1: print('same as an SY77 preset', n); bad += 1
    for n in allv:
        if norm(n) in {norm(m) for m in MODELS}: print('same as a model preset', n); bad += 1
    for n in set(M1 + M2):
        if (M1 + M2).count(n) > 1: print('dup multi', n); bad += 1
    return bad
def off(k): return 0x2000 + 720 * k if k < 48 else 0xA800 + 1376 * (k - 48)
def patch(path, names, multis):
    b = bytearray(open(path, 'rb').read())
    for k, n in enumerate(names):
        o = off(k)
        assert b[o] != 0xFF
        b[o + 1:o + 11] = n.ljust(10).encode('ascii')
    for k, n in enumerate(multis):
        o = 0x1000 + 170 * k
        b[o:o + 20] = n.ljust(20).encode('ascii')
    open(path, 'wb').write(b)
if __name__ == '__main__':
    n = check(); print('problems:', n)
    if n == 0 and len(sys.argv) > 1:
        for path in sys.argv[1:]:
            patch(path, P1 if 'P1' in path else P2, M1 if 'P1' in path else M2); print('patched', path)
