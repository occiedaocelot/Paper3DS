# Paper 3DS

![Paper 3DS](banner.png)

A land-grabbing game for the Nintendo 3DS. Leave your land, draw a loop, get back home and everything inside is yours. Cut other trails, protect your own. Play a quick match against 11 bots, or open the **World map** and conquer 175 countries one by one. Everything is offline.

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
| D-Pad left / right (menu) | Switch tabs: Skins, Home, World, Settings |
| Y, L / R, Up / Down, X (menu) | Name, color, pattern, bot level |
| SELECT (menu) | World map |
| D-Pad, L / R or tap (World map) | Pick a country |

## Rules
- Crossing somebody's trail knocks them out. Crossing your own knocks you out.
- If two cubes crash, whoever is on their own land survives.
- Losing your very last piece of land knocks you out.

## World map
Every arena is shaped like the real country. Fill enough of it or knock out all the defenders to conquer it. One shield is easy, three is hard. Knocked-out defenders don't come back. Your conquests are saved.

## Notes
- Saves to `sdmc:/3ds/Paper3DS/save.dat`.
- For sound you need the DSP firmware dumped (`dspfirm.cdc`), like with other homebrew.
- Delete `data/music.bin` or `data/title.bin` to build with the game's own tune or a plain title.
- `assets/plain` has a second icon and banner. To use them, copy them over the ones in `assets`.

## Credits
- Inspired by Paper.io and Paper.io 2 by Voodoo. Not affiliated with or endorsed by Voodoo or Nintendo.
- Crash rules and the idea for the bots come from [paper.io](https://github.com/stevenjoezhang/paper.io) by stevenjoezhang, based on [BlocklyIO](https://github.com/theKidOfArcrania/BlocklyIO) by theKidOfArcrania (MIT).
- Music: Paper.io background song, belongs to its owner (not covered by this repo's license).
- Country shapes: [Natural Earth](https://www.naturalearthdata.com) (public domain) through [world-atlas](https://github.com/topojson/world-atlas). Borders and names follow that data. Skinny countries are widened a little so they are playable.
- Font: Quicksand (SIL Open Font License, see `licenses`).
- Game code built with Claude.
