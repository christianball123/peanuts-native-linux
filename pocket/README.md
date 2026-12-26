# Pocket Armada

3DS games you own as native ARM64 programs, for the **AYN Thor on ArmadaOS**: the 3DS's top screen on the Thor's top screen, its touch screen on
the bottom one. An unofficial version of [Pocket Native](https://github.com/whovian64/pocket-native) by whovian; what this one adds:

- a window through SDL 3, for Game Mode (gamescope) and the desktop
- the 3DS's bottom screen, with touch, in a window on the Thor's second screen (in Game Mode through `armada-run-bottom`)
- the gamepad and its motion sensors through SDL, so Steam Input works
- **Add to Steam** on each game's page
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
| Menu in a game | Select + Start, L3 + R2, or the guide button where Steam leaves it alone |
| Quit | from the menu, or L3 + Start |
| Keyboard | arrows, Z X A S (B A Y X), Q W (L R), 1 2 (ZL ZR), I J K L (circle pad), Enter, Backspace, Esc (menu) |

**From Azahar:** once your games are added, Settings > Storage > *Import from Azahar* finds Azahar's folder (Citra's, Lime3DS's and RetroArch's too; or
pick it) and copies, for the games here, its saves, extra data, updates, DLC, mods, texture packs and cheats, and its Miis, console keys (`aes_keys.txt`)
and your 3DS name. A game with a new update is built again. Games installed in Azahar are listed in **Add games** and bring all of that along when added.
Azahar's files are only read, never moved. A save it replaces is kept in the game's folder in `saves` as `savedata-…-before-import`; a mod or texture
pack you put in here yourself stays. Not brought over: save states, Azahar's settings and buttons, and updates or DLC it keeps compressed. Pressed again, it brings only what changed in Azahar since. The two don't stay in step by themselves, and nothing goes back to Azahar.

Saves are in `~/Pocket Armada/saves`. To update, replace the AppImage; games stay. `POCKET_ARMADA_BOTTOM=0` keeps both screens on the top one and
`POCKET_ARMADA_HOME=<folder>` moves everything elsewhere, both as environment variables (Steam launch options: `POCKET_ARMADA_BOTTOM=0 %command%`).

If something goes wrong: `~/Pocket Armada/saves/<title id>/log.txt`, `config/manage/log.txt` for the app itself, `config/bottom.txt` for the bottom screen.

## Building

`pocket/build.sh out` on Ubuntu 24.04 with [Rust](https://rustup.rs), on arm64 or cross-built on x86_64. `.github/workflows/pocket.yml` does it on GitHub.

| | |
|---|---|
| `upstream.txt` | the Pocket Native commit it is made from |
| `patches/` | the changes to it |
| `engine/` | the scripts that start games, set the power mode and add to Steam |
| `appimage/` | the AppImage's start |
| `logo/` | our logo, and the script that draws it |

To move to a newer Pocket Native: change `upstream.txt`, apply the patch there with `git apply --3way`, and make it again with `git diff`.

Licenses and credits: [NOTICE.md](NOTICE.md).
