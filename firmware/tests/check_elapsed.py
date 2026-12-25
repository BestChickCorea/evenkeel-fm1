# SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
"""Elapsed-time checks against a stamp that can be ahead of the frame's clock (0.9.30).

The main loop reads the clock once (`now = fm1_ms`) and compares stamps with it. A stamp taken from the live clock
somewhere else (`x = fm1_ms` in an interrupt, or in the middle of a long setup) can be a millisecond or more AHEAD of
that `now`. `now - x` in uint32_t then wraps to about 4 billion, and a check like `now - x > 3000u` or
`now - x < 100u` gives the opposite answer: "long ago" for something that just happened. Compared signed,
`(int32_t)(now - x) > 3000`, an early stamp counts as recent. (Found in another FM-1 firmware: a remote's "the computer
has gone" check, stamped `plat_ms() | 1u`, let go of its held buttons mid-press. Evenkeel FM1's link has no such check:
the computer can't press buttons or turn knobs here, so that test has no equivalent. This checks the rule instead.)

This finds every variable assigned straight from the live clock (`= fm1_ms`) in the firmware, and fails if one of them
is compared unsigned against a clock value read earlier (the loop's `now`, a function's `now` argument). Two cases are
safe and aren't checked: a stamp taken from the loop's own `now` (it can't be ahead of it), and `fm1_ms - x` read at
the check itself (the clock is read after the stamp; usb_host.c's waits, all in the main loop).
It fails on 0.9.29's firmware (four checks: main.c's effects stamps, usb_host.c's hub poll).

  python3 firmware/tests/check_elapsed.py
"""
import re, sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
files = [root / "main.c", root / "evk_edit.c", root / "evk_page.c"] + sorted((root / "bsp" / "chip").glob("*.c")) + \
        sorted((root / "bsp" / "chip").glob("*.h"))
src = {f: f.read_text() for f in files if f.exists()}

stamps = set()
for text in src.values():
    for m in re.finditer(r"([A-Za-z_][\w.]*(?:->\w+)?)\s*(?:\[[^\]]*\])?\s*=\s*fm1_ms\b", text):
        name = m.group(1)
        if name.split(".")[-1] != "now":          # (the frame's clock itself)
            stamps.add(name)

bad, checked = [], 0
for f, text in src.items():
    for name in stamps:
        pat = re.compile(r"(\(int32_t\)\s*\(\s*)?\b([\w.]+)\s*-\s*" + re.escape(name) + r"\b\s*\)?\s*(<=|>=|<|>)")
        for m in pat.finditer(text):
            if m.group(2) == "fm1_ms":                # (read at the check: after the stamp)
                continue
            checked += 1
            if not m.group(1):
                line = text.count("\n", 0, m.start()) + 1
                bad.append(f"{f.relative_to(root.parent)}:{line}: `{m.group(0).strip()}` compares {name} unsigned")

print(f"stamps from the live clock: {', '.join(sorted(stamps))}")
print(f"elapsed checks against them: {checked}")
for b in bad:
    print("FAIL", b)
print("all ok" if not bad else f"{len(bad)} unsigned")
sys.exit(1 if bad else 0)
