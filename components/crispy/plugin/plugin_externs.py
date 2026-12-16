#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes the linker options that keep in the app what the engines use.

    plugin_externs.py --nm riscv32-esp-elf-nm --out externs.rsp lib1.a lib2.a

The app is linked with --gc-sections: code that the app does not call
itself is dropped, even when an engine calls it. Every symbol that an
engine needs and does not define itself gets an --undefined= option, which
keeps it in the app. Each library is one engine, so a symbol counts as
defined only in the library that defines it. From tanmatsu-scummvm.
"""
import argparse
import subprocess


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--nm", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("libs", nargs="+")
    a = p.parse_args()

    needed = set()
    for lib in a.libs:
        out = subprocess.run([a.nm, "-g", "-P", lib], check=True, capture_output=True, text=True).stdout
        undefined, defined = set(), set()
        for line in out.splitlines():
            f = line.split()
            if len(f) < 2 or line.endswith(":"):
                continue
            # Weak references (w, v) count as undefined: the app must keep
            # them too, or they resolve to 0 in the engine without an error.
            (undefined if f[1] in ("U", "w", "v") else defined).add(f[0])
        needed |= undefined - defined
    # The head refers to symbols of the plugin link itself.
    needed -= {"__plugin_area", "__plugin_file_end", "__plugin_end", "__plugin_ctors", "__plugin_ctors_end"}
    text = "".join(f"--undefined={n}\n" for n in sorted(needed))
    try:
        if open(a.out).read() == text:
            return
    except OSError:
        pass
    open(a.out, "w").write(text)


if __name__ == "__main__":
    main()
