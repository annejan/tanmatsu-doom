#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""Links one engine plugin against the app (see plugin.ld).

    link_plugin.py --name doom --app application.elf --lib libcrispy_doom.a
        --lds plugin.ld --out doom.plg --cc riscv32-esp-elf-gcc --nm ... --objcopy ...

The plugin is linked to run at the app's engine area, with the app's
symbols (--just-symbols) and every --wrap that the app was linked with.
The result is a raw image whose head carries the engine's name and the
SHA-256 of the app's ELF file: the app refuses a plugin of another build.
From tanmatsu-scummvm (components/scummvm/plugin/link_plugin.py).
"""
import argparse
import hashlib
import subprocess
import sys

PLACEHOLDER = b"crispy-engine-sha-placeholder-0123456789abcdef0123456789abcdef01"
AREA = "crispy_engine_area"
# Engine symbols that must not be in the app: if one is, the app pulled an
# engine's library in, and the engine would run the app's copy.
ENGINE_ONLY = ("crispy_main", "D_DoomMain", "crispy_engine_head")
# Wrappers of the app that the engines must get: without this one an engine's
# exit() is the C library's, which aborts instead of going to the launcher.
WRAPPERS = ("__wrap_exit",)


def app_symbols(nm, app):
    out = subprocess.run([nm, "-S", "--defined-only", app], check=True, capture_output=True, text=True).stdout
    symbols = {}
    for line in out.splitlines():
        f = line.split()
        if len(f) == 4:
            symbols[f[3]] = (int(f[0], 16), int(f[1], 16))
        elif len(f) == 3:
            symbols[f[2]] = (int(f[0], 16), 0)
    return symbols


def main():
    p = argparse.ArgumentParser()
    for opt in ("name", "app", "lib", "lds", "out", "cc", "nm", "objcopy"):
        p.add_argument("--" + opt, required=True)
    a = p.parse_args()

    assert len(PLACEHOLDER) == 64
    symbols = app_symbols(a.nm, a.app)
    if AREA not in symbols:
        sys.exit(f"link_plugin: the app has no {AREA}")
    for s in ENGINE_ONLY:
        if s in symbols:
            sys.exit(f"link_plugin: the app has the engine symbol {s}: it must not link an engine library")
    for s in WRAPPERS:
        if s not in symbols:
            sys.exit(f"link_plugin: the app has no {s}: the linker dropped it (-u missing?)")
    area, size = symbols[AREA]
    wraps = sorted(s[len("__wrap_"):] for s in symbols if s.startswith("__wrap_"))

    elf = a.out + ".elf"
    cmd = [a.cc, "-nostdlib", "-nostartfiles", "-Wl,--gc-sections", "-Wl,--no-warn-rwx-segments",
           f"-Wl,--defsym=__plugin_area={area:#x}", f"-Wl,--defsym=__plugin_area_end={area + size:#x}",
           f"-Wl,-T,{a.lds}", f"-Wl,--just-symbols={a.app}", *[f"-Wl,--wrap={w}" for w in wraps],
           "-Wl,--whole-archive", a.lib, "-Wl,--no-whole-archive", "-Wl,-Map," + a.out + ".map", "-o", elf]
    r = subprocess.run(cmd)
    if r.returncode:
        sys.exit(r.returncode)
    subprocess.run([a.objcopy, "-O", "binary", elf, a.out], check=True)

    image = bytearray(open(a.out, "rb").read())
    at = image.find(PLACEHOLDER)
    if at < 0 or image.find(PLACEHOLDER, at + 1) >= 0:
        sys.exit("link_plugin: no single SHA placeholder in the head")
    sha = hashlib.sha256(open(a.app, "rb").read()).hexdigest().encode()
    image[at:at + 64] = sha
    name = a.name.encode()[:14]
    image[at + 65:at + 65 + len(name)] = name  # crispy_engine_head_t.name follows the SHA

    ends = {}
    for line in subprocess.run([a.nm, elf], check=True, capture_output=True, text=True).stdout.splitlines():
        f = line.split()
        if len(f) == 3 and f[2] in ("__plugin_file_end", "__plugin_end"):
            ends[f[2]] = int(f[0], 16)
    # objcopy stops at the last byte of data, but the loader reads up to
    # __plugin_file_end, which is aligned past it: pad to that.
    file_end = ends["__plugin_file_end"] - area
    if len(image) > file_end:
        sys.exit(f"link_plugin: {len(image)} bytes, more than __plugin_file_end ({file_end})")
    image += bytes(file_end - len(image))
    open(a.out, "wb").write(image)
    end = ends["__plugin_end"] - area
    print(f"engine {a.name}: {len(image)} bytes, {end} in memory, area {size}")


if __name__ == "__main__":
    main()
