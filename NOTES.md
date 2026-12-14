# Tanmatsu Doom: producer notes

## The human's answers

- 2026-12-14: "tanmatsu-tadoom exists, but I think we can do better." Do a
  shootout, test TaDoom, decide whether to base on it or on something else.
  Write a friendly write-up: cavac (René Schickbauer, TaDoom's author) is our friend.
- Game data, all Steam, in `~/.local/share/Steam/steamapps/common/`:
  - `Ultimate Doom/base/DOOM.WAD` (md5 c4fe9fd9…, Ultimate Doom 1.9)
  - `Doom 2/base/DOOM2.WAD` (md5 25e1459c…, Doom II 1.9), `finaldoombase/TNT.WAD`, `PLUTONIA.WAD`
  - `Ultimate Doom/base/master/wads/*.WAD` (Master Levels), `rerelease/` (KEX: sigil, nerve, id1…)
  - `Hexen/base/HEXEN.WAD` (md5 abb033ca…, 1.1), `Hexen Deathkings…/base/HEXDD.WAD`
  - `Hexen 2/data1/pak0.pak`, `pak1.pak`
  - `Heretic + Hexen/` is empty (2026-12-14): no HERETIC.WAD yet.
- Shareware `doom1.wad` (v1.9) is in TaDoom's metadata (freeware, may ship as an asset).

## Decisions

- Shootout candidates (cloned in `candidates/`, git-ignored):
  1. TaDoom 0.8.0 (nullislandspace/tanmatsu-tadoom 2118383): PrBoom 2.5, vendored.
     Builds only with ESP-IDF 5.5.1 (GCC 15/C23 breaks `()` prototypes).
     `-Og` build (no optimisation set), CPU scale+rotate to RGB888 per pixel.
  2. doomgeneric (ozkl e257a09) on tanmatsu-port-kit: `shootout/doomgeneric/`.
  3. Crispy Doom (fabiangreffrath 4556710): Doom, Heretic, Hexen, Strife; SDL only
     in its `i_*.c` platform files plus a few headers.
  - Desk only: Chocolate Doom (subset of Crispy), dsda-doom (any resolution,
    all three games, but 5 C++ files, libzip, more SDL), uhexen2 (Hexen II,
    Quake lineage: base on tanmatsu-quake later).
- Bench: same WAD for all (shareware doom1.wad), `-timedemo demo1`, sound off
  where the engine allows.

## Badge protocol

- MCP server: badge_claim with sd_folders `/sd/doom`. Other sessions seen
  2026-12-14: "Qwen (OpenDUNE)", "ponycamp-demo-2027".

## Builds

- bins/tadoom-stock.bin: TaDoom HEAD, IDF 5.5.1, unchanged.
- bins/tadoom-bench.bin: same + `-timedemo demo1` + present timer (printf "BENCH present").
- bins/doomgeneric.bin: build 1 of the doomgeneric candidate.

## Lessons for the skill
