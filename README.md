# Doom for Tanmatsu

Doom, Doom II and Final Doom on the [Tanmatsu](https://tanmatsu.cloud), the
ESP32-P4 badge of badge.team, with sound effects and OPL music. Heretic and
Hexen build from the same source.

The engine is Fabian Greffrath's
[Crispy Doom](https://github.com/fabiangreffrath/crispy-doom), an unchanged
git submodule. This repository adds the badge's platform layer in
`components/crispy/port/`, on
[tanmatsu-port-kit](https://github.com/annejan/tanmatsu-port-kit).

Status: in development, not released.

- 320x200 drawn 400 wide fills the 800x480 panel: 63 fps in
  `-timedemo demo1`, shown at up to 60 fps with Crispy's interpolation.
- Crispy's hires mode (800x400) runs at 24 fps.
- Sound effects, and music from the WAD's own GENMIDI bank on an emulated
  OPL3, on the second core.
- The badge keyboard, and USB keyboards, mice and gamepads.

How this engine was chosen: [`docs/shootout.html`](docs/shootout.html), a
timed comparison with TaDoom and doomgeneric on the same badge.

## Game data

This repository and the app do not include game data. Bring your own WADs
and copy them to the SD card, in the folder `/doom`. Upper or lower case
does not matter.

| File | Game |
|---|---|
| `doom.wad` | The Ultimate Doom |
| `doom2.wad` | Doom II: Hell on Earth |
| `tnt.wad`, `plutonia.wad` | Final Doom |
| `doom1.wad` | Doom shareware (free) |
| `freedoom1.wad`, `freedoom2.wad` | [Freedoom](https://freedoom.github.io) (free) |
| `nerve.wad` | No Rest for the Living, with `doom2.wad` |
| `SIGIL_v1_21.wad`, `SIGIL_II_V1_0.WAD` | SIGIL and SIGIL II, with `doom.wad` |

The Steam editions keep the original WADs in `base/`: for example
`Ultimate Doom/base/DOOM.WAD` and `Doom 2/base/DOOM2.WAD`.

With more than one game on the card, the app shows a list. Each game keeps
its settings and saves in its own folder, such as `/doom/doom2/`.

Heretic goes in `/heretic` (`heretic.wad`), Hexen in `/hexen` (`hexen.wad`,
and `hexdd.wad` for Deathkings of the Dark Citadel).

## Controls

| Badge key | In the game |
|---|---|
| Arrows | Move and turn |
| Ctrl or left space bar | Fire |
| Middle space bar | Use, open |
| Alt or right space bar | Strafe |
| Shift | Run |
| 1 to 7 | Weapons |
| Esc | Menu |
| Tab | Map |
| Fn + F1 to F6 | F7 to F12 |
| Power button | Quit to the launcher (the settings are saved) |
| Volume keys | Louder or softer in steps of 5%, kept for the next start (`/doom/volume.txt`) |

A USB gamepad: left stick moves, right stick turns, R2 fires, L2 runs, A is
use, L1 and R1 change weapon, Start is the menu. A USB mouse turns and fires.

## Building

Needs ESP-IDF 6.0.2.

```
git clone --recursive https://github.com/annejan/tanmatsu-doom
cd tanmatsu-doom
echo /path/to/esp-idf-v6.0.2 > .IDF_PATH
make build                 # Doom
make build GAME=heretic    # Heretic
make build GAME=hexen      # Hexen
make install && make run   # on the badge, over badgelink
```

Arguments for testing go in `/doom/args.txt` on the card, on one line. That
file skips the list. Besides Crispy's own (`-iwad`, `-warp`, `-timedemo`),
the port reads `-hires`/`-lores`, `-wide`/`-nowide`, `-volume N` and
`-quitafter N`.

## Licence

Crispy Doom is GPL-2.0-or-later. The port's own files are GPL-2.0-or-later.
Some tanmatsu-port-kit components are GPL-3.0-or-later, so the app as a whole
is GPL-3.0-or-later. Each file carries its SPDX header.

Doom is a trademark of id Software. This is a port of a free engine; it
contains no id Software data.
