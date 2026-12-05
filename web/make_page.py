#!/usr/bin/env python3
# Puts the wasm, the pocket wave ROM, the bank (base64), the quality-test report (JSON, from tools/pocket_qa) and the
# multis' report and songs (from tools/pocket_multi_test) into the test bench page (web/page.html).
# usage: make_page.py page.html evkp.wasm POCKET.ekpr BANK.ekpb REPORT.json OUT.html [MULTI_DIR]
#   MULTI_DIR: pocket_multi_test's output folder (multis.json, songs/K.json); without it the page has no multi tests
#   then DISK ...: the SY77 disk files, whose memories (first 0xFE00 bytes) the page keeps as the FM-1 does
import base64, json, sys

import os
page, wasm, rom, bank, report, out = sys.argv[1:7]
mdir = sys.argv[7] if len(sys.argv) > 7 and sys.argv[7] != "-" else None
html = open(page, encoding="utf-8").read()
for key, path in (("WASM_B64", wasm), ("ROM_B64", rom), ("BANK_B64", bank)):
    token = "/*" + key + "*/"
    if token not in html:
        sys.exit("page.html has no " + token)
    html = html.replace(token, base64.b64encode(open(path, "rb").read()).decode("ascii"))
rows = json.load(open(report, encoding="utf-8")) if report != "-" else []
html = html.replace("/*REPORT_JSON*/", json.dumps(rows, separators=(",", ":")).replace("</", "<\\/"))
mrows, songs = [], []
if mdir:
    mrows = json.load(open(os.path.join(mdir, "multis.json"), encoding="utf-8"))
    for k in range(1 + max([r["disk"] for r in mrows] or [-1])):
        f = os.path.join(mdir, "songs", f"{k}.json")
        songs.append(json.load(open(f)) if os.path.exists(f) else None)
html = html.replace("/*MULTIS_JSON*/", json.dumps(mrows, separators=(",", ":")).replace("</", "<\\/"))
html = html.replace("/*SONGS_JSON*/", json.dumps(songs, separators=(",", ":")))
images = [base64.b64encode(open(d, "rb").read()[:0xFE00]).decode() for d in sys.argv[8:]]
html = html.replace("/*IMAGES_B64*/", json.dumps(images))
html = html.replace("/*ELEM_SIZE*/", os.environ.get("EVKP_ELEM_SIZE", "409")).replace("/*MULTI_SIZE*/", os.environ.get("EVKP_MULTI_SIZE", "172"))
open(out, "w", encoding="utf-8").write(html)
