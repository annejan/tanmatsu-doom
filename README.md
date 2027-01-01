# Doom for Tanmatsu

Doom, Doom II, Final Doom, Heretic, Hexen and Strife on the
[Tanmatsu](https://tanmatsu.cloud), the ESP32-P4 badge of badge.team, with
sound effects and OPL music. One app: it lists the games on the SD card, and
you choose one.

The engine is Fabian Greffrath's
[Crispy Doom](https://github.com/fabiangreffrath/crispy-doom), an unchanged
git submodule. This repository adds the badge's platform layer in
`components/crispy/port/`, on
[tanmatsu-port-kit](https://github.com/annejan/tanmatsu-port-kit).

The four engines (Crispy Doom, Crispy Heretic, Crispy Hexen, Crispy Strife)
do not fit in the badge's memory together. Each is an engine plugin,
`doom.plg`, `heretic.plg`, `hexen.plg` and `strife.plg`, next to the app on
the SD card; the app loads the one for the chosen game into external RAM and
runs it there. A plugin belongs to one build of the app: install them
together.

To install, take the app and its plugins from the
[latest release](https://github.com/annejan/tanmatsu-doom/releases/latest)
and the files in `metadata/` of this repository, and put them all directly in
`/apps/com.annejan.doom` on the SD card. The launcher then shows "Doom".

- 320x200 drawn 400 wide fills the 800x480 panel: 69 fps in
  `-timedemo demo1`, shown at up to 60 fps with Crispy's interpolation.
- Crispy's hires mode (800x400) runs at 24 fps.
- Sound effects, and music from the WAD's own GENMIDI bank on an emulated
  OPL3, on the second core.
- The badge keyboard, and USB keyboards, mice and gamepads.
- Strife is new in 0.2.0. On the badge a test build ran it by a script: 37 to
  50 fps while it stood, talked and fired, and lower while it loaded or
  saved. The gamepad and the mouse in Strife were tested on a PC only.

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
| `masterlevels.wad` | The Master Levels for Doom II, with `doom2.wad` |
| `sigil.wad` (any version), `SIGIL_II_V1_0.WAD` or `sigil2.wad` | SIGIL and SIGIL II, with `doom.wad` |

The Steam editions keep the original WADs in `base/`: for example
`Ultimate Doom/base/DOOM.WAD` and `Doom 2/base/DOOM2.WAD`.

Heretic goes in `/heretic`: `heretic.wad`, or the shareware `heretic1.wad`.
Hexen goes in `/hexen`: `hexen.wad`, and `hexdd.wad` for Deathkings of the
Dark Citadel.

Strife goes in `/strife`: `strife1.wad` from version 1.2 or later, and
`voices.wad` for the spoken conversations. Without `voices.wad` you read them.
[Strife: Veteran Edition](https://store.steampowered.com/app/317040/) on
Steam has both files in its main folder. Its own `SVE.wad` and the older demo
`strife0.wad` do not work.

With more than one game on the card, the app shows a list. Each game keeps
its settings and saves in its own folder, such as `/doom/doom2/`.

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
| Volume keys | Louder or softer in steps of 5%, kept for the next start (`/doom/volume.txt`); before that, the launcher's volume counts |

A USB gamepad: left stick moves, right stick turns, R2 fires, L2 runs, A is
use, L1 and R1 change weapon, Start is the menu. A USB mouse turns and fires.

### Strife

| Badge key | Gamepad | In the game |
|---|---|---|
| Middle space bar | A | Use, talk |
| Arrows and Enter, or 1 to 5 | D-pad and A | Choose an answer |
| Esc | B | End a conversation |
| A | Y | Jump |
| R, F, V | Right stick | Look up, look down, look ahead |
| [ and ] | D-pad left, right | Choose an item |
| Enter | X | Use the item |
| Backspace | L2 + X | Drop the item |
| Q | Right stick button | Name of the item |
| H | B | Use a field surgery kit |
| W | D-pad up | Your objective |
| Z | D-pad down | Weapons, ammo, accuracy and stamina |
| K | Left stick button | Your keys |

With a mouse: the left button fires, the right one uses and talks, the wheel
changes weapon.

A new game and a save ask for a name. On a gamepad the d-pad makes it: right
adds a letter, up and down change it, left deletes it, A is done. A with no
name makes one.

## Building

Needs ESP-IDF 6.0.2.

```
git clone --recursive https://github.com/annejan/tanmatsu-doom
cd tanmatsu-doom
echo /path/to/esp-idf-v6.0.2 > .IDF_PATH
make build                 # the app and the four engine plugins
make install && make run   # on the badge, over badgelink
```

`make install` also copies the plugins to `/doom/engines` on the card.

Arguments for testing go in `/doom/args.txt` on the card, on one line. That
file skips the list. Besides Crispy's own (`-iwad`, `-warp`, `-timedemo`),
the port reads `-hires`/`-lores`, `-wide`/`-nowide`, `-volume N` and
`-quitafter N`.

The PC test in `tools/hosttest/` runs an engine with the badge's platform
layer from a script, with no window:

```
tools/hosttest/build.sh strife /tmp/strife-host
tools/hosttest/test-strife.sh /tmp/strife-host FOLDER_WITH_WADS /tmp/strife-work
```

## Licence

Crispy Doom is GPL-2.0-or-later. The port's own files are GPL-2.0-or-later.
Some tanmatsu-port-kit components are GPL-3.0-or-later, so the app as a whole
is GPL-3.0-or-later. Each file carries its SPDX header.

The Strife engine is Chocolate Strife by James Haley and Samuel Villarreal,
made by reverse engineering the DOS game because its source code was lost,
and it is GPL-2.0-or-later like the rest of Crispy Doom.

Doom is a trademark of id Software. This is a port of a free engine; it
contains no id Software, Raven Software or Rogue Entertainment data.
