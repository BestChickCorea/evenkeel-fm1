#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception
"""Build Evenkeel FM1 for the M-VAVE FM-1: the app, the update loader (felucca-bsp's), the installable package.

  firmware/build.py ROM.ekpr P1.img P2.img [--out DIR] [--id FM-1_7073]

Needs the JieLi Linux toolchain (JIELI_TOOLCHAIN, default ~/.jieli/toolchain; Linux x86-64) and the three JieLi AC79 SDK
files the package carries (AC79_SDK, default ~/fw-AC79_AIoT_SDK: cpu/wl82/tools/uboot.boot, cfg_tool.bin,
cfg/eq_cfg_hw.bin; Apache-2.0).

Writes to DIR (default firmware/build):
  evenkeel-fm1.fwsc   the package: any FM-1 installer (the Evenkeel page, The Firmware Hub's, fm1_install.py) installs it
  sound-tail.bin      the wave ROM's part that doesn't fit the package: the Evenkeel page sends it after the install
  app.bin, loader.bin, ota.bin, app.elf, app.map-ish symbol list, SHA256SUMS

The app slot is 0x8DFBC bytes: the code, then the sound data (.evk_sound): a header, Preset 1, Preset 2 and as much of
the wave ROM as fits (whole waves; the rest is the tail, at flash 0x93000 on the device).
"""
import argparse, hashlib, os, re, struct, subprocess, sys, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BSP = HERE / "bsp"
TC = Path(os.environ.get("JIELI_TOOLCHAIN", Path.home() / ".jieli" / "toolchain"))
APP_BASE, APP_SLOT = 0x02000120, 0x8DFBC
IMAGE = 0xFE00
TAIL_AT, TAIL_END = 0x93000, 0xE0000
LOADER_LOAD, LOADER_NAME = 0x01C0A800, b"usb_hid_ota.bin"
ENGINE = ["evkp.c", "evkp_fx.c", "evkp_arp.c", "evkp_vf.c", "evkp_models.c", "evkp_ui.c", "evkp_fm1.c"]
PROF = "-DEVKP_PROF=0x10804u"      # where the time goes (evkp.h): TIMER4's count, 24 MHz
FAST = {"evkp.c", "evkp_fx.c", "evkp_models.c", "evkp_arp.c", "evkp_fm1.c"}     # the audio: speed before size
CFLAGS = ["-target", "pi32v2", "-mcpu=r3", "-ffunction-sections", "-fno-builtin", "-std=c11", "-Wall", "-Wno-unused-function"]
INC = [f"-I{BSP / 'chip'}", f"-I{BSP / 'boards' / 'fm1'}", f"-I{ROOT / 'engine'}"]


def run(*a, quiet=False):
    r = subprocess.run([str(x) for x in a], capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit(f"build: {Path(str(a[0])).name} failed")
    if r.stderr.strip() and not quiet:
        sys.stderr.write(r.stderr)
    return r.stdout


def cc(*a): return run(TC / "pi32v2" / "bin" / "clang", *a)


# (0.9.20) the app built by the open LLVM toolchain (jvitkauskas/pi32v2-llvm: a release's bin directory, --llvm DIR,
# else $PI32V2_LLVM, else ~/.pi32v2-llvm/bin), the default; --compiler jieli for JieLi's. The update loader is
# built by it too. LLVM None: JieLi's toolchain throughout. (JieLi's AC79 SDK's three files, Apache-2.0, still make the
# package: the first-stage loader and two config blobs.)
LLVM = None
COMPILER = "?"           # the compiler, as the build prints it
FP = ["-ffp-contract=off"]       # (LLVM: no fused multiply-adds, so the float results stay as JieLi's compiler has them)
# (0.9.23) calls between the flash and the RAM code: pi32v2-llvm 23.1.8-2's linker adds a long-call thunk only where a
# 4-byte call can't reach (-pi32v2-far-thunks); 23.1.8-1 has no such option, so every call is the 6-byte call.xl there
# (-pi32v2-large-program). FAR is set once the linker is known.
FAR = []
def app_cc(*a): return run(LLVM / "clang", *a) if LLVM else cc(*a)
def app_cflags(): return CFLAGS + (FP + FAR[1] if LLVM else [])


def syms(elf):
    out = {}
    for ln in run(LLVM / "llvm-objdump" if LLVM else TC / "common" / "bin" / "objdump", "-t", elf).splitlines():
        p = ln.split()
        if len(p) >= 2 and re.fullmatch(r"[0-9a-f]{8}", p[0]):
            out[p[-1]] = int(p[0], 16)
    return out


def sections(elf):
    """name -> (vma, lma, size) for the allocated sections (an ELF32 read here: the toolchain's objdump has no LMA)"""
    b = Path(elf).read_bytes()
    shoff, phoff = struct.unpack_from("<I", b, 0x20)[0], struct.unpack_from("<I", b, 0x1C)[0]
    phentsize, phnum, shentsize, shnum, shstrndx = struct.unpack_from("<HHHHH", b, 0x2A)
    segs = [struct.unpack_from("<8I", b, phoff + i * phentsize) for i in range(phnum)]   # type off vaddr paddr filesz memsz
    shs = [struct.unpack_from("<10I", b, shoff + i * shentsize) for i in range(shnum)]
    stro = shs[shstrndx][4]
    out = {}
    for sh in shs:
        name = b[stro + sh[0]:b.index(b"\0", stro + sh[0])].decode()
        flags, addr, off, size = sh[2], sh[3], sh[4], sh[5]
        if not (flags & 2) or not size:
            continue
        lma = addr
        for sg in segs:
            if sg[0] == 1 and sg[1] <= off < sg[1] + max(sg[4], 1) and sh[1] != 8:
                lma = sg[3] + (off - sg[1]); break
        out[name] = (addr, lma, size)
    return out


# ---- the sound data
def rom_split(rom, budget):
    """the largest offset <= budget at which no wave's data crosses: (split, head bytes)"""
    n = struct.unpack_from("<H", rom, 6)[0]
    starts = set()
    for k in range(n):
        e = rom[12 + 24 * k:12 + 24 * (k + 1)]
        if not (e[1] & 4):                                  # (a model engine: no samples)
            starts.add(struct.unpack_from("<I", e, 18)[0])
    starts = sorted(starts)
    head_end = 12 + 24 * n
    ok = [s for s in starts if s <= budget] + ([len(rom)] if len(rom) <= budget else [])
    split = max(ok) if ok else head_end
    if split < head_end:
        raise SystemExit("build: no room even for the wave ROM's index")
    return split


def sound_blob(rom, p1, p2, room, keep=0):
    """header (40 B), Preset 1, Preset 2, the ROM's first part (to the split); the tail after it. keep: split there
    (if it fits), so the tail stays the one an earlier build's FM-1 already has (no new Send the sounds)"""
    hdr_len = 40
    budget = room - hdr_len - 2 * IMAGE
    split = rom_split(rom, min(budget, keep) if keep else budget)
    if keep and split != keep:
        raise SystemExit(f"build: can't split the ROM at {keep} (it would be {split})")
    head, tail = rom[:split], rom[split:]
    p1o, p2o, romo = hdr_len, hdr_len + IMAGE, hdr_len + 2 * IMAGE
    hdr = struct.pack("<4s9I", b"EKSD", 1, p1o, p2o, romo, len(head), split, len(tail),
                      zlib.crc32(tail) & 0xFFFFFFFF, len(rom))
    assert len(hdr) == hdr_len
    return hdr + p1[:IMAGE] + p2[:IMAGE] + head, tail, split


# ---- LZ4 block (the SPL takes the loader in LZ4 blocks)
def lz4_block(src):
    out, i, anchor, n, table = bytearray(), 0, 0, len(src), {}

    def emit(lit, mlen, off):
        ll = len(lit)
        tok = (min(ll, 15) << 4) | (min(mlen - 4, 15) if mlen else 0)
        out.append(tok)
        if ll >= 15:
            r = ll - 15
            while r >= 255: out.append(255); r -= 255
            out.append(r)
        out.extend(lit)
        if mlen:
            out.extend(struct.pack("<H", off))
            if mlen - 4 >= 15:
                r = mlen - 4 - 15
                while r >= 255: out.append(255); r -= 255
                out.append(r)
    limit = n - 12                                          # the last 12 bytes: literals (the format's rule)
    while i < limit:
        key = src[i:i + 4]
        j = table.get(key)
        table[key] = i
        if j is not None and i - j < 65536 and src[j:j + 4] == key:
            m = 4
            while i + m < n - 5 and src[j + m] == src[i + m]:
                m += 1
            emit(src[anchor:i], m, i - j)
            i += m
            anchor = i
        else:
            i += 1
    emit(src[anchor:], 0, 0)
    return bytes(out)


def lz4_check(c, raw):
    out, i = bytearray(), 0
    while i < len(c):
        tok = c[i]; i += 1
        ll = tok >> 4
        if ll == 15:
            while True:
                b = c[i]; i += 1; ll += b
                if b != 255: break
        out += c[i:i + ll]; i += ll
        if i >= len(c): break
        off = c[i] | c[i + 1] << 8; i += 2
        ml = (tok & 15) + 4
        if (tok & 15) == 15:
            while True:
                b = c[i]; i += 1; ml += b
                if b != 255: break
        for _ in range(ml): out.append(out[-off])
    return bytes(out) == raw


def crc16(d, c=0):
    for b in d:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) if c & 0x8000 else c << 1
        c &= 0xFFFF
    return c


def ldr_head(dcrc, a, b, attr, name):
    body = struct.pack("<HIIBBH16s", dcrc, a, b, attr, 0, 0, name)
    return struct.pack("<H", crc16(body)) + body


def loader_wrap(image):
    """ota.bin: an outer JLFS head, an inner head (load address), then [clen][dlen][LZ4 block] per 4 KiB"""
    blocks = bytearray()
    for i in range(0, len(image), 4096):
        raw = image[i:i + 4096]
        c = lz4_block(raw)
        if len(c) > 4096 or not lz4_check(c, raw):
            raise SystemExit(f"loader: block {i // 4096} does not compress below 4096 B")
        blocks += struct.pack("<II", len(c), len(raw)) + c
    inner = ldr_head(crc16(image), len(image), LOADER_LOAD, 0, LOADER_NAME)
    body = inner + bytes(blocks)
    return ldr_head(crc16(body), 0x20, len(body), 0x41, LOADER_NAME) + body


def build_loader(out):
    d = out / "loader"; d.mkdir(parents=True, exist_ok=True)
    flags = ["-target", "pi32v2", "-Os", "-ffunction-sections", "-fno-builtin", "-Wall", "-Wno-unused-function", *INC[:2]]
    app_cc("-target", "pi32v2", "-c", BSP / "loader" / "crt0_ldr.S", "-o", d / "crt0_ldr.o")
    app_cc(*flags, *(FP + ["-mllvm", "-pi32v2-large-program=true"] if LLVM else []), "-c", BSP / "loader" / "loader.c", "-o", d / "loader.o")   # (as 0.9.20 built it)
    elf = d / "loader.elf"
    run(LLVM / "ld.lld" if LLVM else TC / "pi32v2" / "bin" / "ld", "--gc-sections", "-e", "_start", "-T", BSP / "loader" / "loader.ld", d / "crt0_ldr.o", d / "loader.o", "-o", elf)
    for name, (vma, _, size) in sections(elf).items():
        if size and vma >= 0x02000000:
            raise SystemExit(f"loader: {name} at {vma:#x} is outside RAM")
    run(LLVM / "llvm-objcopy" if LLVM else TC / "common" / "bin" / "objcopy", "-O", "binary", "-j", ".text", elf, d / "loader.bin")
    image = (d / "loader.bin").read_bytes()
    if not image or len(image) > 0x14000:
        raise SystemExit("loader: image empty or too big")
    ota = loader_wrap(image)
    (out / "ota.bin").write_bytes(ota)
    return ota


# ---- the app
def build_app(out, blob, ident, version="0.9.17"):
    o = out / "obj"; o.mkdir(parents=True, exist_ok=True)
    (o / "sound.bin").write_bytes(blob)
    (o / "sound.S").write_text('\t.section .evk_sound,"a",@progbits\n\t.p2align 2\n\t.globl evk_sound\nevk_sound:\n'
                               f'\t.incbin "{o / "sound.bin"}"\n')
    objs = []
    for s in ("crt0.S", "fm1_vec.S", "fm1_isr.S", "fm1_cpu1.S"):
        app_cc("-target", "pi32v2", "-c", BSP / "chip" / s, "-o", o / (s + ".o")); objs.append(o / (s + ".o"))
    app_cc("-target", "pi32v2", "-c", o / "sound.S", "-o", o / "sound.o"); objs.append(o / "sound.o")
    for f in ENGINE:
        app_cc(*app_cflags(), *(["-fno-unroll-loops"] if LLVM and f == "evkp.c" else []),   # (LLVM: unrolled, evkp.c's RAM code is 3.7 KB more than RAMTEXT has)
               "-O2" if f in FAST else "-Os", "-DEVKP_RAM_WAVES", "-DEVKP_REP=1", PROF, '-DEVKP_HOT=__attribute__((section(".ram_text.evkp")))', *INC, "-c", ROOT / "engine" / f, "-o", o / (f + ".o"))
        objs.append(o / (f + ".o"))
    app_cc(*app_cflags(), "-Os", PROF, "-DEVKP_REP=1", "-DFM1_CPU1=1", "-DFM1_CPU1_FALLBACK=1", *INC, f'-DEVK_ID="{ident}"', "-DEVK_VERSION=" + version.replace(".", ","), "-c", HERE / "main.c", "-o", o / "main.o")
    objs.append(o / "main.o")
    elf = out / "app.elf"
    if LLVM:
        rt = LLVM.parent / "lib" / "clang" / "23" / "lib" / "pi32v2" / "libclang_rt.builtins.a"
        run(LLVM / "ld.lld", *FAR[0], "--gc-sections", "-e", "_start", "-T", HERE / "app.ld", *objs, rt, "-o", elf)
    else:
        rt = TC / "pi32v2" / "lib" / "r3" / "libcompiler_rt.a"
        run(TC / "pi32v2" / "bin" / "ld", "--gc-sections", "-e", "_start", "-T", HERE / "app.ld", *objs, rt, "-o", elf)
    s, sec = syms(elf), sections(elf)
    assert s["_start"] == APP_BASE, hex(s["_start"])
    # (0.9.28) the chip's FPU is single precision: no software doubles and no 64-bit helpers anywhere in the app (the
    # audio's deadline is 2.9 ms; a double there costs tens of cycles an operation). A build that links one stops here.
    soft = sorted(n for n in s if re.fullmatch(r"(__PI32V2Thunk_)?__\w*?(df|di)[0-9]?\w*", n))
    if soft: sys.exit("build: software doubles or 64-bit helpers linked (find their callers with llvm-objdump -d): " + ", ".join(soft))
    # the image: each section that loads into XIP, at its load address
    img = bytearray()
    parts = []
    for name in (".text", ".ram_text", ".data", ".evk_sound"):
        if name in sec and sec[name][2]:
            run(LLVM / "llvm-objcopy" if LLVM else TC / "common" / "bin" / "objcopy", "-O", "binary", "-j", name, elf, o / (name[1:] + ".bin"))
            parts.append((sec[name][1], (o / (name[1:] + ".bin")).read_bytes(), name))
    for at, part, name in sorted(parts):
        off = at - APP_BASE
        if off < len(img):
            raise SystemExit(f"build: {name} overlaps")
        img += b"\xff" * (off - len(img)) + part
    img += b"\xff" * (-len(img) % 4)
    if len(img) > APP_SLOT:
        raise SystemExit(f"build: the app is {len(img)} B, the slot {APP_SLOT} B")
    return bytes(img), s, sec


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rom", type=Path); ap.add_argument("p1", type=Path); ap.add_argument("p2", type=Path)
    ap.add_argument("--out", type=Path, default=HERE / "build")
    ap.add_argument("--id", default="FM-1_7073")
    ap.add_argument("--version", default="0.9.17", help="the version the FM-1 tells the page (major.minor.patch)")
    ap.add_argument("--keep-split", type=int, default=0, help="split the ROM at this offset (an earlier build's, "
                    "as it printed it: its sound-tail.bin then stays the same)")
    ap.add_argument("--compiler", choices=("llvm", "jieli"), default="llvm", help="the app's compiler: the open pi32v2-llvm "
                    "(the default) or JieLi's")
    ap.add_argument("--llvm", type=Path, help="pi32v2-llvm's bin directory (else $PI32V2_LLVM, else ~/.pi32v2-llvm/bin)")
    ap.add_argument("--loader-llvm", type=Path, help="(0.9.23) another pi32v2-llvm for the update loader alone: the "
                    "loader as an earlier release built it, byte for byte, until a new compiler's loader is tried on an FM-1")
    a = ap.parse_args()
    global LLVM, COMPILER
    if a.compiler == "llvm":
        LLVM = (a.llvm or Path(os.environ.get("PI32V2_LLVM", Path.home() / ".pi32v2-llvm" / "bin"))).resolve()
        if not (LLVM / "clang").exists():
            raise SystemExit(f"build: no pi32v2-llvm in {LLVM} (--llvm, PI32V2_LLVM; or --compiler jieli)")
        ver = (LLVM.parent / "VERSION").read_text().splitlines() if (LLVM.parent / "VERSION").exists() else []
        m = re.search(r"clang version (\S+) \(\S+ ([0-9a-f]{7})", " ".join(ver))
        COMPILER = f"pi32v2-llvm {LLVM.parent.name.replace('pi32v2-llvm-', '').split('-linux')[0].split('-macos')[0]}" + (f" ({m.group(1)}, {m.group(2)})" if m else "")
    else:
        COMPILER = f"JieLi clang ({TC.resolve().name})"   # (JIELI_TOOLCHAIN, else ~/.jieli/toolchain; not needed with LLVM)
    if LLVM:
        far = subprocess.run([LLVM / "ld.lld", "-mllvm", "-pi32v2-far-thunks", "--version"], capture_output=True).returncode == 0
        FAR[:] = [["-mllvm", "-pi32v2-far-thunks"], []] if far else [[], ["-mllvm", "-pi32v2-large-program=true"]]
    COMPILER = COMPILER[:47]
    print(f"compiler {COMPILER}")
    out = a.out; out.mkdir(parents=True, exist_ok=True)
    if not LLVM and not (TC / "pi32v2" / "bin" / "clang").exists():
        raise SystemExit(f"build: no JieLi toolchain in {TC} (JIELI_TOOLCHAIN)")
    rom, p1, p2 = a.rom.read_bytes(), a.p1.read_bytes(), a.p2.read_bytes()
    if rom[:4] != b"EKPR":
        raise SystemExit("build: the ROM isn't an EKPR")
    # pass 1: where the sound data starts (the code doesn't depend on its size)
    _, s, sec = build_app(out, sound_blob(rom, p1, p2, 1 << 20)[0][:40], a.id, a.version)
    start = sec[".evk_sound"][1]
    room = APP_BASE + APP_SLOT - start
    blob, tail, split = sound_blob(rom, p1, p2, room, a.keep_split)
    if TAIL_AT + len(tail) > TAIL_END:
        raise SystemExit(f"build: the tail ({len(tail)} B) doesn't fit its flash")
    img, s2, sec2 = build_app(out, blob, a.id, a.version)
    assert sec2[".evk_sound"][1] == start, "the sound data moved"
    (out / "app.bin").write_bytes(img)
    (out / "sound-tail.bin").write_bytes(tail)
    if a.loader_llvm and LLVM:
        keep = LLVM; LLVM = a.loader_llvm.resolve(); ota = build_loader(out); LLVM = keep
    else:
        ota = build_loader(out)
    env = dict(os.environ)
    env.setdefault("AC79_SDK", str(Path.home() / "fw-AC79_AIoT_SDK"))
    r = subprocess.run([sys.executable, str(BSP / "tools" / "fm1pkg.py"), str(out / "app.bin"), str(out / "ota.bin"),
                        str(out / "evenkeel-fm1.fwsc"), "--product", a.id], capture_output=True, text=True, env=env)
    if r.returncode:
        raise SystemExit(r.stdout + r.stderr)
    code = start - APP_BASE
    bss = s2.get("_bss_end", 0) - 0x01C08000
    sums = "".join(f"{hashlib.sha256((out / f).read_bytes()).hexdigest()}  {f}\n" for f in ("evenkeel-fm1.fwsc", "sound-tail.bin"))
    (out / "SHA256SUMS").write_text(sums)
    print(f"app      {len(img)} B of {APP_SLOT} (code and constants {code} B, sound data {len(blob)} B)")
    print(f"RAM      {bss} B of {0x6C000} (data and bss)")
    print(f"ROM      {len(rom)} B: {split} B in the package, {len(tail)} B the tail (flash {TAIL_AT:#x}..{TAIL_AT + len(tail):#x})")
    print(f"loader   {len(ota)} B")
    print(r.stdout.strip())
    print(sums.strip())


if __name__ == "__main__":
    main()
