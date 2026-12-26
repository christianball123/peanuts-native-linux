# Pocket Armada

3DS games you own as native ARM64 programs, for the **AYN Thor on ArmadaOS**: the 3DS's top screen on the Thor's top screen, its touch screen on
the bottom one. An unofficial version of [Pocket Native](https://github.com/whovian64/pocket-native) by whovian; what this one adds:

- a window through SDL 3, for Game Mode (gamescope) and the desktop
- the 3DS's bottom screen, with touch, in a window on the Thor's second screen (in Game Mode through `armada-run-bottom`)
- the gamepad and its motion sensors through SDL, so Steam Input works
- **Add to Steam** on each game's page
- a new interface for the Thor: sharp at 1920x1080, what the buttons do on the bottom screen, and everything done with the controller
- **Import from Azahar**: saves, updates, DLC, mods, texture packs, cheats, Miis and keys of all your games at once, and the games installed there
- one AppImage

## Using it

1. Put `PocketArmada-aarch64.AppImage` on the Thor, somewhere it can stay, make it executable and start it. It makes the folder `~/Pocket Armada`.
2. Put your 3DS games (`.3ds`, `.cia` or `.cci`; encrypted ones need your console's keys, Settings > Storage) in a `3ds` or `n3ds` folder in `~/ROMs`, `~/roms` or `~/Emulation/roms` (on the SD card too), or in `~/Pocket Armada/roms`.
   Settings > Storage picks another folder.
3. **Add games**, choose one, wait for it to be built, and play. A game is copied into `~/Pocket Armada`; the original stays where it is.
4. For Game Mode, add the AppImage to Steam, or open a game's page and choose **Add to Steam**.

| | |
|---|---|
| In the app | d-pad or left stick to move, A to choose, B back, L1/R1 the tabs, L2/R2 a page at a time, X plays the game picked |
| Typing | A types, B deletes, X other keys, Y space, Start done, Select cancel |
| Menu in a game | Select + Start, L3 + R2, or the guide button where Steam leaves it alone |
| Quit | from the menu, or L3 + Start |
| Keyboard | arrows, Z X A S (B A Y X), Q W (L R), 1 2 (ZL ZR), I J K L (circle pad), Enter, Backspace, Esc (menu) |

**From Azahar:** once your games are added, Settings > Storage > *Import from Azahar* finds Azahar's folder (Citra's, Lime3DS's and RetroArch's too; or
pick it) and copies, for the games here, its saves, extra data, updates, DLC, mods, texture packs and cheats, and its Miis, console keys (`aes_keys.txt`)
and your 3DS name. A game with a new update is built again. Games installed in Azahar are listed in **Add games** and bring all of that along when added.
Azahar's files are only read, never moved. A save it replaces is kept in the game's folder in `saves` as `savedata-…-before-import`; a mod or texture
pack you put in here yourself stays. Updates, DLC and games Azahar keeps
compressed are unpacked on the way in. Not brought over: save states, and Azahar's settings and buttons. Pressed again, it brings only what changed in Azahar since. The two don't stay in step by themselves, and nothing goes back to Azahar.

Saves are in `~/Pocket Armada/saves`. The app looks for a newer version as it
starts and offers it: press Y, or **Settings → Updates**. The one before stays beside it as `.old`. `POCKET_ARMADA_BOTTOM=0` keeps both screens on the top one and
`POCKET_ARMADA_HOME=<folder>` moves everything elsewhere, both as environment variables (Steam launch options: `POCKET_ARMADA_BOTTOM=0 %command%`).

If something goes wrong: `~/Pocket Armada/saves/<title id>/log.txt`, `config/manage/log.txt` for the app itself, `config/bottom.txt` for the bottom screen.

## Versions and updates

Pocket Armada has the version of the Pocket Native it is made from: 0.7.5 is Pocket Native 0.7.5 with our changes, 0.7.5-2 the same with newer changes
of ours. Every day `.github/workflows/build.yml` looks for a new Pocket Native release; it puts our changes onto it, runs the tests, and publishes the
new AppImage under Releases. If the two changed the same lines, it opens an issue instead and nothing is published. Actions > build > Run workflow
does it at once.

By hand:

```
./update.sh          # to the newest release, or ./update.sh v0.7.6
./build.sh out       # tests it and makes out/PocketArmada-aarch64.AppImage
git commit -am "Pocket Native 0.7.6" && git push
```

## Building

`./build.sh out` on Ubuntu 24.04 with [Rust](https://rustup.rs), on arm64 or cross-built on x86_64.

| | |
|---|---|
| `upstream.txt` | the Pocket Native release it is made from |
| `patches/` | the changes to it |
| `engine/` | the scripts that start games, set the power mode and add to Steam |
| `bottom/` | the bottom screen's window |
| `appimage/` | the AppImage's start |
| `logo/`, `fonts/` | our logo with the script that draws it, and the menu's font, [Inter](https://github.com/rsms/inter), baked by Pocket Native's `tools/bake_font.py` |

To change the app: `./build.sh` leaves its source in `work/src`. Edit it there, then
`git -C work/src add -AN && git -C work/src diff -- . ':!assets/logo' ':!assets/fonts/menu.font' > patches/0001-armada.patch`.

Licenses and credits: [NOTICE.md](NOTICE.md).
