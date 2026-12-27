# Paper 3DS

![Paper 3DS](banner.png)

A land-grabbing game for the Nintendo 3DS. Leave your land, draw a loop, get back home and everything inside is yours. Cut other trails, protect your own. You play against 11 bots, all offline.

Made by **CrazyCameraCatGamez**.

## Install
Scan the QR code with FBI, or download `Paper3DS.cia` from the [latest release](../../releases/latest) and install it with FBI.

![QR code](Paper3DS_QR.png)

## Screenshots
![Screenshots](Paper3DS_screens.png)

## Controls
| Button | Action |
|---|---|
| Circle Pad / D-Pad | Steer |
| Touch screen | Drag to steer |
| START | Pause |
| A / B | Confirm / back |
| Y, L / R, X, SELECT (title screen) | Name, color, bot level, music |

## Rules
- Crossing somebody's trail knocks them out. Crossing your own knocks you out.
- If two cubes crash, whoever is on their own land survives.
- Losing your very last piece of land knocks you out.

## Notes
- Saves to `sdmc:/3ds/Paper3DS/save.dat`.
- For sound you need the DSP firmware dumped (`dspfirm.cdc`), like with other homebrew.
- Delete `data/music.bin` or `data/title.bin` to build with the game's own tune or a plain title.
- `assets/plain` has a second icon and banner. To use them, copy them over the ones in `assets`.

## Credits
- Inspired by Paper.io and Paper.io 2 by Voodoo. Not affiliated with or endorsed by Voodoo or Nintendo.
- Crash rules and the idea for the bots come from [paper.io](https://github.com/stevenjoezhang/paper.io) by stevenjoezhang, based on [BlocklyIO](https://github.com/theKidOfArcrania/BlocklyIO) by theKidOfArcrania (MIT).
- Music: Paper.io background song, belongs to its owner (not covered by this repo's license).
- Font: Quicksand (SIL Open Font License, see `licenses`).
- Game code built with Claude.
