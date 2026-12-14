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

## Results (2026-12-14, Tanmatsu, shareware doom1.wad 1.9, `-timedemo demo1`, 5026 gametics each)

| Candidate | Build | fps | Notes |
|---|---|---|---|
| TaDoom 0.8.0 | IDF 5.5.1, -Og | 10.9 (5026 in 16099 realtics) | present 80.7 ms/frame (CPU scale+rotate to RGB888, blocking blit); OPL music on |
| doomgeneric e257a09 | port kit, IDF 6.0.2, -O2, .bss+stack in PSRAM | 97.9 (1796 realtics) | convert 1.9 ms/frame, panel 60.0 shown, -nosound |
| Crispy Doom 4556710, 320x200 | port kit, -O2, .bss in PSRAM | 74.4 (2363 realtics) | convert 2.0 ms, panel 60.0 shown |
| Crispy Doom, `-hires -wide` 800x400 | same | 22.2 (7930 realtics) | convert 10.2 ms/frame on the game core |
| TaDoom 0.8.0 at -O2 (only change) | IDF 5.5.1 | ~14.5 (heartbeat, run stopped early) | present 59 ms/frame |

- doomgeneric build 1 never reached the SD mount: its 225 KB .bss in internal RAM left
  49 KB DIRAM; moved to PSRAM (linker.lf) and the 64 KB stack to PSRAM: runs.

- After the run: AppFS 6400K/8128K. Amiga's cached AppFS copy deleted (human: "remove
  whatever from appfs"; it stays on /sd/apps/com.annejan.amiga). Left installed:
  com.annejan.doom-dg (768K), /sd/doom/args.txt = play args.

## Lessons for the skill

- An engine .bss of 225 KB in internal RAM (doomgeneric: visplanes 85 KB, openings 40 KB,
  ticdata 20 KB) left 49 KB DIRAM and the app went back to the launcher before mounting
  the card, three runs, no log. Moved to PSRAM with linker.lf: ran at 97.9 fps.
  Source: shootout/doomgeneric (4237296). Badge: yes. Belongs: storage-memory.md.
- TaDoom's per-pixel CPU scale+rotate to RGB888 plus a blocking blit costs 80.7 ms a frame
  at -Og, 59 ms at -O2; Doom's own frame is about 10 ms. Source: candidates/tanmatsu-tadoom
  main/i_video_tanmatsu.c:317-357 (2118383). Badge: yes. Belongs: display.md.
- console_read's `until` regex "timed" also matches "-timedemo" in an argument log line:
  use "timed [0-9]". Badge: yes. Belongs: diagnostics.md.
- Write-up: docs/shootout.html, published https://claude.ai/artifact/GamMi7ntQgox8HiGfjst6v (private to owner).
