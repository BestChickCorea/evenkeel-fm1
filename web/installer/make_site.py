#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
"""The Evenkeel page: web/installer/index.html with fm1link.js, the package and the sounds inside it.
  make_site.py PACKAGE.fwsc sound-tail.bin VERSION OUT.html"""
import base64, hashlib, re, sys
from pathlib import Path
here = Path(__file__).resolve().parent
pkg, tail, version, out = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], Path(sys.argv[4])
raw = pkg.read_bytes()
product = "".join(chr((raw[i * 0x30 + 0x2F] - i - 1) & 0xFF) for i in range(20) if raw[i * 0x30 + 0x2F] != 0x7D)
link = re.sub(r"^export ", "", (here / "fm1link.js").read_text(), flags=re.M)
s = (here / "index.html").read_text()
for k, v in (("@LINK@", link), ("@PKG@", base64.b64encode(raw).decode()), ("@TAIL@", base64.b64encode(tail.read_bytes()).decode()),
             ("@VERSION@", version), ("@PRODUCT@", product), ("@SHA@", hashlib.sha256(raw).hexdigest())):
    assert k in s, k
    s = s.replace(k, v)
out.write_text(s)
print(f"{out}: {len(s)} B")
