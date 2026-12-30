# Changelog

## 0.2.0

- Strife: `strife1.wad` and `voices.wad` in `/strife`. With sound, music,
  spoken conversations, saves, and controls for the badge's keys, a gamepad
  and a mouse.
- Strife on the badge so far: one run of a test build by a script, on
  2026-12-29. It loaded two saves, talked to someone, jumped, fired, saved,
  went to another map and left, with no error in its log. Not tested on the
  badge: a gamepad or a mouse in Strife, and loading a save that the badge
  wrote. On a PC all of these were tested.
- A Strife save is written next to the old one and then takes its place. On a
  full card, or when the power goes, the old save stays.
- The app and its plugins belong together: replace `doom.bin` and all four
  `.plg` files. The code of Doom, Heretic and
  Hexen did not change.
- A PC test for the engines, in `tools/hosttest/`.

## 0.1.0

- Doom, Doom II, Final Doom, Heretic and Hexen.
