#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
"""The Evenkeel page: web/installer/index.html with fm1link.js, the package and the sounds inside it, and (0.9.19) the
wave ROM whole and wavrom.js, for swapping the wave ROM for your own WAV files.
  make_site.py PACKAGE.fwsc sound-tail.bin VERSION OUT.html ROM.ekpr [--embed]
(0.9.29) --embed: the copy the emulator page holds: its Library, Edit and Sequencer, talking to the emulator; without
the package, the sounds and the wave ROM (Install, the sounds and Your waves need a real FM-1)."""
import base64, hashlib, json, re, sys
from pathlib import Path
here = Path(__file__).resolve().parent
embed = '--embed' in sys.argv
sys.argv = [a for a in sys.argv if a != '--embed']
pkg, tail, version, out, rom = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], Path(sys.argv[4]), Path(sys.argv[5])
raw = pkg.read_bytes()
product = "".join(chr((raw[i * 0x30 + 0x2F] - i - 1) & 0xFF) for i in range(20) if raw[i * 0x30 + 0x2F] != 0x7D)
link = re.sub(r"^export ", "", (here / "fm1link.js").read_text(), flags=re.M)
# wavrom.js in a scope of its own (its names stay out of the page's): WR.assign, WR.build, ...
wr_src = (here / "wavrom.js").read_text()
wr_names = re.findall(r"^export (?:async )?(?:function|const) (\w+)", wr_src, flags=re.M)
wavrom = "const WR = (() => {\n" + re.sub(r"^export ", "", wr_src, flags=re.M) + "\nreturn { " + ", ".join(wr_names) + " };\n})();"
# (0.9.22) library.js the same way: LIB.readAny, LIB.putVoice, ...
lib_src = (here / "library.js").read_text()
lib_names = re.findall(r"^export (?:async )?(?:function|const|class) (\w+)", lib_src, flags=re.M)
lib_names += [n for line in re.findall(r"^export const (.+);$", lib_src, flags=re.M) for n in re.findall(r"(?:^|, )(\w+) =", line)]
library = "const LIB = (() => {\n" + re.sub(r"^export ", "", lib_src, flags=re.M) + "\nreturn { " + ", ".join(sorted(set(lib_names))) + " };\n})();"
# (0.9.24) sequencer.js: SEQ.readDiskSong, SEQ.timeline, ...
seq_src = (here / "sequencer.js").read_text()
seq_names = re.findall(r"^export (?:async )?(?:function|const|class) (\w+)", seq_src, flags=re.M)
seq_names += [n for line in re.findall(r"^export const (.+);$", seq_src, flags=re.M) for n in re.findall(r"(?:^|, )(\w+) =", line)]
sequencer = "const SEQ = (() => {\n" + re.sub(r"^export ", "", seq_src, flags=re.M) + "\nreturn { " + ", ".join(sorted(set(seq_names))) + " };\n})();"
# (0.9.27) mxpresets.js: MX.mxRead, MX.MX_PRESETS, ...
mx_src = (here / "mxpresets.js").read_text()
mx_names = re.findall(r"^export (?:async )?(?:function|const|class) (\w+)", mx_src, flags=re.M)
mxpresets = "const MX = (() => {\n" + re.sub(r"^export ", "", mx_src, flags=re.M) + "\nreturn { " + ", ".join(sorted(set(mx_names))) + " };\n})();"
# (the one-screen editor) the FM-1's own settings list: tools/fm1-mcp's dictionary (dictcore.mjs and dict.wasm, built
# from engine/evkp_ui.c by its build.sh), the descriptions, and the editor itself (editapp.js, inlined as it is)
dc_src = (here.parent.parent / "tools" / "fm1-mcp" / "dictcore.mjs").read_text()
dictcore = "const DICTCORE = (() => {\n" + re.sub(r"^export ", "", dc_src, flags=re.M) + "\nreturn { makeDictionary, MODE_ID };\n})();\nconst DICT_WASM = '" + base64.b64encode((here.parent.parent / "tools" / "fm1-mcp" / "dict.wasm").read_bytes()).decode() + "';"
ds_src = (here / "descriptions.js").read_text()
descriptions = "const { DESCRIBE, PART_TEXT } = (() => {\n" + re.sub(r"^export ", "", ds_src, flags=re.M) + "\nreturn { DESCRIBE: describe, PART_TEXT };\n})();"
editapp = (here / "editapp.js").read_text()
# the waves' names, as the FM-1 shows them (engine/evkp_ui.c kWaves, kCard)
ui = (here.parent.parent / "engine" / "evkp_ui.c").read_text()
def strings(name):
    m = re.search(r"%s\[\d+\] = \{(.*?)\};" % name, ui, flags=re.S)
    return re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))
names = strings("kWaves") + strings("kCard")
assert len(names) == 124, len(names)
s = (here / "index.html").read_text()
b64 = lambda b: "" if embed else base64.b64encode(b).decode()
for k, v in (("@LINK@", link), ("@PKG@", b64(raw)), ("@TAIL@", b64(tail.read_bytes())), ("@EMBED@", "true" if embed else "false"),
             ("@VERSION@", version), ("@WAVROM@", wavrom), ("@ROM@", b64(rom.read_bytes())),
             ("@NAMES@", json.dumps(names)), ("@LIBRARY@", library), ("@SEQUENCER@", sequencer), ("@MXPRESETS@", mxpresets), ("@DICTCORE@", dictcore), ("@DESCRIPTIONS@", descriptions), ("@EDITAPP@", editapp), ("@PRODUCT@", product), ("@SHA@", hashlib.sha256(raw).hexdigest())):
    assert k in s, k
    s = s.replace(k, v)
out.write_text(s)
print(f"{out}: {len(s)} B")
