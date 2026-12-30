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

## Sound (2026-12-15, not yet heard on the badge)

- Effects: `components/crispy/port/i_sound_tanmatsu.c`, i_sdlsound.c's rules (DMX/WAV
  lumps, `(254-sep)*vol/127` panning, crispy pitch shift, 32 channels), linear
  interpolation from 11025 Hz to 44100 Hz, mixed on the tpk_audio task (core 1).
- Music: crispy's own `i_oplmusic.c` (GENMIDI of the WAD, DMX voice rules, `-opl3` as
  crispy's default) and `opl/opl.c`, on the port's driver `port/opl_tanmatsu.c`, which
  runs the chip and the song's timer queue on the audio task. Emulator: DOSBox OPL3
  (`components/dbopl`, from libADLMIDI 117a2d7) at 44100 Hz, no resampling.
- Host measurement (`tools/opltime/build.sh`; Ryzen AI 7 PRO 350, gcc -O2, one core
  pinned, best of 5, 60 s of music, shareware doom1.wad, OPL3 mode, Doom's default
  music volume):

| Emulator | Rate | D_E1M1 | D_INTRO |
|---|---|---|---|
| DOSBox OPL3 (dbopl) | 22050 | 73 ms | 152 ms |
| DOSBox OPL3 (dbopl) | 44100 | 142 ms | 297 ms |
| Nuked OPL3-fast (crispy opl3.c, 49716 inside) | 44100 | 702 ms | 749 ms |
| DOSBox, OPL2 mode | 44100 | 76 ms | 123 ms |
| Nuked, OPL2 mode | 44100 | 479 ms | 481 ms |

  Descent's ratio (libADLMIDI DOSBox, 787 ms per 60 s on the PC, 22-35% of core 1 on
  the badge: about 17-27x) gives DOSBox at 44100 about 4-13% of core 1 and Nuked
  about 20-34%. Same event timing in both (envelope correlation 0.96, lag 0) and the
  same pitch (E2 peaks at 81-82 Hz in D_E1M1). DOSBox is about 30% quieter in OPL3 mode
  (rms 290 against 410) and has more energy above 11 kHz (20% against 13%). WAVs:
  `opltime-dosbox doom1.wad D_E1M1 30 44100 out.wav`.
- Heartbeat from the audio task, every 10 s, tag `sound`: codec rate, music us/block
  and % of core 1, effects us/block, channels, gaps (call > 2.5 blocks late), slow blocks.
- Not checked: Heretic and Hexen music (no WAD here); anything on the badge.

## Questions for the human (overnight 2026-12-14/15; work goes on without the answers)

1. ~~One launcher entry?~~ The human (2026-12-15): "let's do a single app where you choose
   which". Done in b10: engines as plugins from the SD card (see Builds).
2. ~~WADs on the card~~ Done 2026-12-15 by card reader: `/doom` has doom1, doom, doom2, tnt,
   plutonia, nerve, masterlevels, sigil, sigil2 (KEX rerelease, 42 MB with music), freedoom1/2;
   `/heretic` has heretic1 and heretic (DOS 1.3); `/hexen` has hexen and hexdd (DOS).
   All seen on the badge 2026-12-15 (b9, see Builds).
3. ~~TaDoom PR~~ Yes (2026-12-15): nullislandspace/tanmatsu-tadoom#4 from annejan:faster-present.
   The human saw the PR build on the panel: "looks good".
4. ~~Push~~ Yes (2026-12-15): github.com/annejan/tanmatsu-doom, public; CI green. Tag v0.1.0
   after the human plays the release build.

## TaDoom patch for cavac (PR #4)

candidates/tanmatsu-tadoom, branch faster-present (6db482f on 2118383): RGB565 framebuffer
and BSP format, palette as RGB565 in DRAM, per-column row offsets, two 32-bit stores per
four pixels, CONFIG_COMPILER_OPTIMIZATION_PERF. Branch faster-present-bench adds the local
BENCH timer; bins/tadoom-fastpresent-bench.bin. Baseline: 10.9 fps (-Og), 14.5 (-O2 only),
present 80.7 / 59 ms. Badge 2026-12-15 ~01:55: timed 5026 gametics in 7518 realtics =
23.4 fps (stock 10.9, 2.15x); present 33.2-33.4 ms a frame, steady (the blit seems to wait
for the panel). Picture not checked with the camera.

## Playtest brief for the human (build 10, one app)

The release build with the quit fix is on the card as the app repository installs it, in
/apps/com.annejan.doom (app and engines, 2026-12-16 09:55, make install-sd RELEASE=1). Start
"Doom" in the launcher; it copies the app to AppFS itself (7 pages). Every WAD is on the card.
1. Start Doom: one list with every Doom, Heretic and Hexen game. Up/Down, Enter.
2. Play a level of each engine: Doom, Heretic, Hexen. Arrows, Ctrl fire, middle space bar use,
   Alt strafe, Shift run. Music and sounds?
3. Volume keys: does "VOLUME n%" show, and is it kept after you quit and start again?
4. Esc > Options > Crispness: "High Resolution Rendering" on and off. Smooth?
5. A USB pad or mouse, if one is at hand.
6. Power button: back to the launcher. Start the same game again: are its settings kept?

Result, 2026-12-16, the release build of 09:55 started from the launcher (so its copy from the
card to AppFS works): the human answered "done" to step 1, "yes" to the volume message and the
hires toggle, "done" to the USB pad or mouse, and then "all tested". They reported no faults.
They asked how to open a door: the middle space bar was not obvious. This is the go for v0.1.0.

Release, 2026-12-16: v0.1.0 (tag 4ba64e1), built by hand-started run 49906243662 because Docker Hub
refused the tag's own run. The CI files are on the card in /apps/com.annejan.doom and in
bins/v0.1.0/. Badge, unattended, 20 s each: Doom (doom1.wad), Heretic and Hexen start and quit to
the launcher. App repository: Nicolai-Electronics/app-repository#319. The metadata there has
`external_only` and every licence text (3070653, after the tag; not compiled in).

## Decisions (2026-12-14, after "Let's go .. best doom ever on Tanmatsu")

- Base: Crispy Doom 4556710, unchanged submodule `components/crispy/crispy-doom`;
  port kit pinned at `port-kit` ae58c7b.
- Video defaults (i_main_tanmatsu.c, before the config is read): lowres, widescreen
  "match screen" = 400x200 to 800x480, uncapped with fpslimit 60. Menu changes persist.
  Hires (800x400) converts through the PPA's L8 blend (components/esp_driver_ppa from
  tanmatsu-descent); lowres through an IRAM CPU loop.
- Sound: crispy's i_oplmusic.c + opl/opl.c unchanged, port driver opl_tanmatsu.c with
  the DOSBox OPL3 (components/dbopl) on the tpk_audio task, core 1. SFX mixer in
  i_sound_tanmatsu.c, 32 channels, 44100 Hz.
- Input + picker: i_input_tanmatsu.c (badge keys, Fn layer, USB kbd/mouse/pad via
  tpk_badge_hid), main/game_picker.c (IWADs per folder, per-game save/config folder).
- Unattended switches in args.txt: `-quitafter N`, `-volume N`.
- Keep every installed build's ELF in bins/ (build 3's was overwritten; rebuilt b272ec1
  to recover it).

## Builds (port)

- b2 (4d1ca83): video defaults, PPA L8. Badge: timedemo 400x200 wide 63.2 fps
  (2782 realtics); hires-wide 24.4 fps (7205 realtics), PPA convert 6.6 ms vs CPU 10.2 ms.
- b3 (b272ec1): + input and picker. Badge: attract demo ran, 38 to 52 fps shown, USB host up.
- b4: + sound and music (merge). Not run on its own (b5 has it).
- b5 (d889010): + -quitafter/-volume. Badge 2026-12-15 00:27, doom1.wad attract demo, 75 s,
  volume 15: 50 to 57 frames/s made and shown, convert 2.3-2.5 ms; codec takes 44088-44146 Hz
  for 44100; music (dbopl) 1.7-3.8 ms per block = 14-33% of core 1; effects up to 8 channels,
  0.1-0.2 ms per block; 0 gaps, 0 slow blocks; internal RAM 30259 free, PSRAM 6.56 MB free
  (zone 16 MiB). -quitafter reached the launcher. The microphone heard nothing over the room
  at volume 15.
- b6 (ae61598): review fixes. Heretic first boot 2026-12-15 00:5x, heretic1.wad shareware
  (/sd/heretic), attract demo 60 s, volume 15: 50 to 51 frames/s made and shown, convert 2.4 ms;
  music 2.4-4.0 ms per block = 21-34% of core 1; effects up to 8 channels; 0 gaps; internal RAM
  76435 free, PSRAM 5.70 MB free. -quitafter now asks the game: I_Quit 130 ms later, config
  saved, then the launcher. Steam's Heretic + Hexen has the DOS WADs in dos/base/: HERETIC.WAD
  1.3 (66d686b1...), HEXEN.WAD 1.1 (abb033ca...), HEXDD.WAD (78d5898e...).
- b7 (305602f): Hexen first boot 2026-12-15 ~01:25, HEXEN.WAD 1.1 in /sd/hexen: start-up,
  music and title at 35 fps, then MAP01 failed: "I_Realloc: failed on reallocation of 1644800
  bytes", exit(-1), back to the launcher. 245 effects cached left 1.68 MB PSRAM (Doom 8.0 MB,
  Heretic 7.1 MB).
- b8 (9cbd710): 8-bit effects stay 8-bit (Hexen saves 3.2 MB). Badge 2026-12-15 ~01:40,
  Hexen MAP01 demo, 60 s: PSRAM 5.28 MB free after the effects (was 1.68), 3.45 MB in the
  level; 39 to 54 frames/s made; music 20-35% of core 1, effects up to 8 channels, 0 gaps;
  -quitafter to the launcher. All three games now run on the badge.
- b8 picker, 2026-12-15 02:10, camera: "CRISPY DOOM / Which game?" lists The Ultimate Doom,
  Doom II: Hell on Earth, Doom (shareware), "Saves: /sd/doom/doom", and "Up/Down: choose
  Enter: start Esc: leave". The picker has no time-out: badge_recover after a look.
- AppFS rule from 2026-12-15 (broker): remove com.annejan.doom/.heretic/.hexen before each
  badge_release unless the human keeps one for a playtest.
- b9 (309b698): volume keys (5% steps, VOLUME n% message, /sd/doom/volume.txt). Not pressed yet.
  - SIGIL II, 2026-12-15 ~14:10: -iwad doom.wad -file sigil2.wad (KEX 42 MB): "merging
    sigil2.wad", D_INTRO and D_E6M1 from sigil2.wad, E6M1 attract demo; 27-49 fps (36-49 once
    in play), music 34-39% of core 1, 8 channels, 0 gaps; PSRAM 5.41 MB free in the level.
  - Deathkings, 2026-12-15 ~14:50: -iwad hexen.wad -file hexdd.wad: "merging hexdd.wad", MAP41
    demo; 35-49 fps, music 22-34%, 8 channels, 0 gaps (1 slow block); PSRAM 3.45 MB free.
  - Heretic 1.3 (Shadow of the Serpent Riders), 2026-12-15 ~14:55: E2M9 and E1M1 demos,
    33-54 fps, music 16-30%, 0 gaps; PSRAM 5.83 MB free. exit(0) at 37 s through the menu: the
    human quit it at the badge ("heretic ran, the quit was me").
  - Doom II, 2026-12-15 ~15:00: "[No Rest for the Living] adding NERVE.WAD", "[The Master
    Levels] adding MASTERLEVELS.WAD" (KEX files); MAP11 demo 50-52 fps, music 12-25%, 0 gaps;
    PSRAM 6.19 MB free.
  - TNT, ~15:05: MAP01 demo 50-52 fps, music 15-25%, 0 gaps; PSRAM 6.27 MB free.
  - Plutonia, ~15:10: MAP17 demo 45-55 fps, music 8-27%, 0 gaps; PSRAM 6.29 MB free.
  Every WAD on the card has now started on the badge. Not tested unattended: NERVE and Master
  Levels maps themselves (menu choice), SIGIL (1), Freedoom.
- b10 (db26e03): one app, three engine plugins (doom.plg, heretic.plg, hexen.plg) loaded from
  the SD card into a 3.5 MB PSRAM area at 0x48000000, linked against the app (scheme from
  tanmatsu-scummvm). App 620 KB (debug), 454 KB (release); it was 1.35 MB per game.
  - Badge 2026-12-16 ~02:10-02:25, each run unattended at volume 15:
    Doom (doom1 attract) 50 fps, 0 gaps, internal RAM 169 KB free (30 KB before), PSRAM 5.95 MB;
    full Heretic 51-57 fps, 0 gaps, PSRAM 4.62 MB; Hexen + Deathkings MAP41 43-50 fps, 0 gaps,
    PSRAM 2.38 MB.
  - `-timedemo demo1` 400x200 wide: 2540 realtics, 69.3 fps (b2: 2782, 63.2 fps). The engine's
    .data in PSRAM costs nothing here, and the game stack is in internal RAM again.
  - Release build, its own plugins: 2533 realtics, 69.4 fps. The release writes no SD log; its
    stdout goes to the console.
  - Mismatch test: the debug app with the release build's doom.plg refuses it ("made for another
    build of the app") and starts the error screen, no crash (console only; the screen itself was
    not seen). It waits there for a key. So app and engines must always be installed together.
- b11/b12 (f894484, ab6834d): key script for tests. b11 found that every quit of the plugin build
  ended in abort() (b10 too: the runs above were watched only up to "time is up") and that the
  volume was not saved; fixed in b12. Badge 2026-12-16, scripted keys, SIGIL II from the picker:
  12 games listed, wraps both ways, new game, volume keys 5 > 15%, power quit to the launcher;
  second start: the picker on the last game, volume 15 and screen size kept.
  Heretic E1M1 and Hexen MAP01 the same way: 50 and 44-55 fps, 0 gaps, volume keys, clean quit.
- Release on the card (/sd/apps/com.annejan.doom): the engine loads from there and it leaves clean.
  `badgelink start` does not know apps on the card ("not found"); the launcher's own copy from the
  card to AppFS is not tested yet (needs the launcher's menu).

## Strife (2026-12-29, branch strife)

Data (owner's Strife: Veteran Edition, Steam; read only):

| File | Bytes | MD5 | |
|---|---|---|---|
| DOS/C/STRIFE/strife1.wad (also in the top folder) | 28377364 | 2fed2031a5b03892106e0f117f17901f | runs: 34 maps, 136 effects; version.txt says 1.3 |
| DOS/C/STRIFE/voices.wad (also in the top folder) | 27319149 | 082234d6a3f7086424856478b5aa9e95 | runs: 371 voices, 74 KB on average, the largest 309 KB |
| DOS/C/STRF1295/STRIFE0.WAD | 9605955 | c35492fb1b3eb8feeb60b5396abe5024 | December 1995 demo: Crispy stops with "R_TextureNumForName: GLASS01 not found" (tried on the PC). No picker entry |
| SVE.wad | 102 MB | | the Veteran Edition's own maps and graphics: not for Crispy, not tried |

Decisions:

- Fourth plug-in from the same engine.cmake (components/crispy_strife). Crispy is unchanged: four of
  its files get strife_hooks.h force-included, which sends their save calls and two start-up calls to
  components/crispy/port/strife/.
- Saves (strife_save.c). A slot is a folder of files. Upstream empties the slot, copies the played
  game into it, writes the current map a tic later and looks at no write error; when the save file
  cannot be opened it calls itself again without end. Now: written to strfsav<n>.new, checked, then
  two renames; the start repairs what a power cut left. Loading works the same way with the played
  slot (strfsav6). A map change on a full card goes on, with a message.
- Voices: one in memory at a time, freed when it ends. Kept like the effects they could grow to 27 MB.
- Gamepad (strife_input.c): Crispy has no joystick setting for the objective, status and key pages,
  the surgery kit, the item name and drop: they press the configuration's keys. In a menu a button
  counts once per press, and one that was down when the menu opened or closed does nothing until let
  go: use and "yes" are both A. The name of a character can be made with the d-pad.
- Keys: [ and ] for the inventory (upstream: Insert, Delete), R, F, V to look (Page Up, Page Down).
- Everything in shared files is inside `#ifdef CRISPY_GAME_STRIFE`, except the pad's button numbers
  (moved to pad_buttons.h) and TXT_GetXY in txt_main.h.
- Port kit: pin kept (ae58c7b); nothing from v0.2.0 was needed.

PC test (tools/hosttest, 32 bits, address and undefined-behaviour sanitizers; the clock, card,
keyboard, pad, mouse, panel and codec are stand-ins, the rest is the badge's code). All pass:

- keys: name, new game, Rowan's four dialogs to the first mission, objective and status pages, a
  shop, inventory, med patch, drop, look, jump, shoot, MAP02 to MAP01 and back with the state kept,
  save, quit. The player is put in front of people and switches by a test command, not walked there.
- load: a new process loads that save, changes map, quits by the power button.
- pad: the same without a keyboard, a held A at both ends of a conversation, unplugging, save, quit.
- mouse: talk, answers, turn, fire, wheel.
- death: "use" starts the map again, on the first map and after a map change.
- full: 11 sizes of free space from 0 to 400000 bytes: a message and the older save, or the new one.
- loadfull, hubfull: loading and changing map on a full card.
- cut: the power goes at each of the 35 writes of a save over an older one. Each time the slot loads:
  27 times the older save, 8 times the new one.
- The sanitizer reports only upstream's own code: reads of visplane[-1] (padding) and
  ammo[am_noammo], the address of inventory[-1], and an overflow in p_mobj.c:1063. Left as they are.

Memory (Hexen: measured on the badge; Strife: estimated):

| | Hexen | Strife |
|---|---|---|
| Plug-in file, release | 694928 | 578000 |
| Plug-in in memory, of the 3670016 area | 3248272 | 3147872 (from the link) |
| Heap in a level, PC, without the plug-in | 24.7 MB (MAP01) | 23.6 to 24.0 MB (all 34 maps) |
| Zone free or purgeable, of 16 MB, PC | 14.8 MB (MAP01) | 14.1 to 15.1 MB (all 34 maps, hardest skill) |
| PSRAM free in a level, badge | 2.38 MB (MAP41, b10) | 3.51 MB in MAP02, 3.40 MB with a voice loaded, 3.46 MB in MAP01 (measured, debug build); about 3 MB was the estimate |

Builds of 2026-12-29: test and release, app + four plug-ins; check-page-tail.py on both. Against a
release build of v0.1.0's sources (9e61ba5): all 371 object files of Doom, Heretic and Hexen have the
same code and data. Their plug-ins differ in about 2 KB, the app's SHA-256 and addresses, because the
app changed (454256 to 454672 bytes: the picker): install all five files together.
Build strife-b1 (8267203; README and NOTES edited after it) with ELFs: bins/strife-b1/.

First badge run, unattended, debug build: bench/args-strife-unattended.txt and
bench/keys-strife-talk-save-travel.txt as /sd/doom/args.txt and keys.txt, with two saves made by the PC
test: slot 5 in front of a map exit, slot 6 in front of Rowan. Then args-strife-timedemo1.txt without
keys.txt (demo1 is 2241 gametics).

Badge, 2026-12-29, unattended (measured; logs with the coordinator, not in the repository):

- Debug build of 8267203 with that script, volume 15: strife.plg loaded, 136 effects cached in
  1023 ms, a save loaded, Rowan's dialogs, objective and status pages, jump, shot, a save (2.5 s from
  Enter to "saved"), a second save loaded, MAP02 to MAP01, power button, exit(0). No error line.
- Frames per second over 5 s: 37 to 43 while talking and standing, 50 in the quiet place, 13 to 27 in the
  windows with the start, loading, saving or a map change. Music 16 to 25% of core 1, 0 gaps, 0 slow blocks.
- PSRAM comes back after a voice: 3512832 bytes free before, 3400188 with it, 3512832 after.
- Release build: Doom's demo1 1234 gametics in 668 realtics, 64.7 fps. Heretic (E2M9) and Hexen (MAP01)
  loaded their demo1's map; their logs have no fps line. Strife's log of the release build is empty: it
  proves nothing.

0.2.0 (2026-12-30): version 0.2.0, revision 2; no program code changed since 8267203.
A clean release build of 609fb97 (PC) against the one of 8267203: the same sizes, and only the version
text, the build's date and time and the checksums differ (doom.plg holds a date too). Not run on the
badge. With ELFs: bins/v0.2.0-local/.

Open:

- Strife by hand on the badge: nobody has said how it sounds and looks. Gamepad, mouse, the list of
  games with Strife in it, and loading a save that the badge itself wrote.
- The PC card refuses a rename onto an existing name, as FATFS does; it does not model a FAT that
  is damaged by a power cut in the middle of a sector write.
- The endings, and the pad during them. No map was played through.
- Heretic and Hexen may still ask for a save name that a pad alone cannot type: not looked at here.

## Review of the merged port (2026-12-15, reviewer agent)

- Fixed in b6: leave() from the drain task (second power press) and from -quitafter raced the
  running game; OPL queue_write spun forever once rendering stopped; OPL calls after Shutdown
  dereferenced a NULL queue; the stall watch ran during the picker; a failed sfx conversion
  was retried on every play.
- No change: USB unplug releases keys, mouse buttons and the pad (tpk_badge_hid
  badge_hid_host.c:728-760; poll_pad posts a neutral event). LogStats on the audio task goes
  through tpk_sdlog's queue, not to the card.
- No change: the PPA blend input needs no esp_cache_msync from us (the driver does C2M on
  the fg/bg windows, esp_driver_ppa/src/ppa_blend.c:271-277); PPA_BLEND_COLOR_MODE_A8 with
  ppa_blend_set_l8_clut is how tanmatsu-descent reads L8 (sdl12_video.c:308).
- Open: OPL_Lock is held by crispy's I_OPL_RegisterSong around a temp-file write on the SD;
  music events wait and come late in a burst at a song change. Upstream code: leave it.

## Lessons for the skill

- CI can fail on Docker Hub alone (429). Use mirror.gcr.io/espressif/idf and `pipx run reuse`, and a
  `workflow_dispatch` input `tag` that builds and releases an existing tag, so the tag need not move.
  Source: .github/workflows/build.yml (4c1d5fe). Badge: no. Belongs: release.md.
- Three engines of one family do not fit one binary (each ~205 KB .data in internal RAM, 2.4 MB
  .bss in PSRAM); one engine plugin at a time does, with ScummVM's scheme (--just-symbols, the app
  keeps what plugins need, SHA-256 of the app in the head). It was faster than the fat binary:
  69.3 vs 63.2 fps in timedemo, and internal RAM free went from 30 KB to 169 KB. Source:
  components/crispy/plugin, db26e03. Badge: yes. Belongs: choosing.md, scaffold.md.
- `--wrap=exit` works for a plugin only if the app still has `__wrap_exit`: with --gc-sections the
  linker drops it when only the plugins call exit(), and the engine's quit ends in abort(). Keep it
  with `-Wl,-u,__wrap_exit` and let the plugin link fail without it. Source: main/CMakeLists.txt,
  components/crispy/plugin/link_plugin.py (ab6834d). Badge: yes. Belongs: symptoms.md,
  scaffold.md.
- Watch an unattended run past its last line, to the launcher's boot (until "Project name: +launcher"):
  stopping at "time is up" hid an abort() on every quit of b10. Badge: yes. Belongs: playtest.md.
- `bsp_input_inject_event()` plus a key script on the card (main/key_script.c, debug builds only)
  tests pickers, menus, volume keys and the power button with nobody there. Badge: yes. Belongs:
  playtest.md, "Unattended runs".
- picolibc's errno is a TLS symbol: `--just-symbols` gives "undefined reference to `errno'".
  Force-include a header that defines errno as (*app_errno()) after <errno.h>. Source:
  components/crispy/port/errno_tanmatsu.h, db26e03. Badge: yes. Belongs: symptoms.md.
- console_read stops seeing the app between two calls: one read long enough for the whole run,
  or the result line is lost. Badge: yes. Belongs: playtest.md.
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
- Crispy saves to a relative path on the badge unless told otherwise: our SDL_GetPrefPath shim
  returns /sd/doom/, the same as the folder of argv[0], and M_GetSaveGameDir() then returns ""
  ("not doing a configuration directory"). ESP-IDF's VFS has no current folder. Pass -savedir
  (and -config/-extraconfig for a per-game folder). Source: crispy-doom src/m_config.c
  M_GetSaveGameDir() (4556710), components/crispy/port/sdl_tanmatsu.c. Badge: no (from the code).
  Belongs: storage-memory.md.
- Crispy loads SIGIL, SIGIL II, NERVE.WAD and the Master Levels from the IWAD's folder by itself,
  as extra episodes, under fixed names (SIGIL_v1_21.wad, SIGIL_II_V1_0.WAD, ...). Giving one with
  -file instead is worse: a PWAD with texture lumps stops the Sigil auto-load (pwadtexture) and the
  lump renames are skipped. A game picker should list IWADs and name the add-ons, not offer
  "-file sigil.wad" entries. Source: crispy-doom src/doom/d_pwad.c:38-316. Badge: no. Belongs: scaffold.md.
- Crispy's menus accept with joyb_fire and go back with joyb_use (src/doom/m_menu.c:2410-2450). With
  fire on the right trigger and use on A, A goes back in every menu: remap A/B to fire/use while the
  menu is up (menuactive in Doom, MenuActive in Heretic and Hexen). Pad defaults go in
  I_BindJoystickVariables(), which runs before M_LoadDefaults(), so they apply to a new config only.
  Source: components/crispy/port/i_input_tanmatsu.c poll_pad(). Badge: no. Belongs: input.md.
- A picker before the engine that draws with tpk_display, then the engine calling tpk_display_init()
  again, registers a second PPA client (tpk_display has no deinit). Harmless so far, but the picker
  only starts the display when it has something to show. Source: main/game_picker.c, port-kit
  tpk_display.c:169-216. Badge: no. Belongs: display.md.
- Crispy (and Chocolate) `opl/opl.c` lists its emulated driver only `#ifndef
  DISABLE_SDL2MIXER`: without SDL_mixer, OPL music finds no driver. Fix without touching
  upstream: a `config.h` for opl.c alone (`-iquote` per source file) that `#undef`s it,
  and the port's driver under the name `opl_sdl_driver`. Source: components/crispy/port/opl/config.h
  (913ae29). Badge: no. Belongs: audio.md.
- Crispy's `i_oplmusic.c` writes each song to `M_TempFile()` (`$TMPDIR`, else `/tmp`) and
  reads it back with `MIDI_LoadFile()`: on the badge set `TMPDIR` to an SD folder or there
  is no music. It holds `OPL_Lock()` during that write and read, so the audio task must
  only try that lock and play on. Source: crispy src/i_oplmusic.c `I_OPL_RegisterSong`;
  port/opl_tanmatsu.c `advance_time()` (913ae29). Badge: no. Belongs: audio.md.
- `OPL_Detect()` waits in `OPL_Delay()` for the driver's emulated timer, and only the
  audio output moves that time: start the audio task before `I_InitSound()`, or the game
  hangs at start. Source: crispy opl/opl.c `OPL_Detect`; main/main.c `crispy_sound_start`
  (a70b1b3). Badge: no. Belongs: audio.md.
- Through crispy's own i_oplmusic.c, the DOSBox OPL3 emulator costs a fifth of Nuked
  OPL3-fast at 44100 Hz on the PC (142 against 702 ms per 60 s of D_E1M1; at 22050 Hz
  73 ms); Nuked always runs 49716 Hz inside, so a lower rate saves it nothing. Source:
  tools/opltime (913ae29), NOTES.md "Sound". Badge: no. Belongs: audio.md.
- An engine whose platform layer is a handful of files runs whole on a PC with fake esp/bsp/freertos
  headers (about 700 lines), a clock that only runs when the game waits, and a script with "expect"
  lines: 53 s of play take 4 s, with sanitizers. It showed that Strife ignores the first tics of the
  fire button after every menu, and it tested the save code. Source: tools/hosttest. Badge: no.
  Belongs: diagnostics.md, "Test on the host first".
- Fault injection for saves belongs in that same test: count the writes, stop the program at the
  n-th, start again, load. A card with n bytes free the same way. Source: tools/hosttest/test-strife.sh.
  Badge: no. Belongs: diagnostics.md, storage-memory.md.
- Crispy Strife's save deletes the old slot first, ignores write errors, and loops without end when
  the save file cannot be opened. Source: crispy-doom src/strife/m_saves.c, g_game.c (G_DoSaveGame);
  port/strife/strife_save.c. Badge: one save and two loads (2026-12-29), a full card and a power cut on the PC only.
  Belongs: storage-memory.md.
- One pad button for "use" and "yes" needs a block while it is held across a menu's opening and
  closing, or it answers the first question of a conversation. Source: port/strife/strife_input.c.
  Badge: no. Belongs: input.md.
- `#include`-ing a hook header before single upstream files (set_source_files_properties, a define per
  file) replaces calls without touching the submodule, also inside one file, where --wrap does not
  work. Source: components/crispy/engine.cmake. Badge: yes (2026-12-29). Belongs: scaffold/patching.md.
