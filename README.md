# PoKoHeX for Nintendo Switch (nx-pokohex)

PoKoHeX is a Pokémon Pokopia save editor that runs as homebrew on a modded Nintendo Switch. It edits the save right on the console, with no PC step in between.

> [!IMPORTANT]
> **Only tested on a Nintendo Switch OLED** (Atmosphère, with Pokopia running through Ounce2NX). It may work on other models, but that hasn't been tested. Use it at your own risk, and keep backups.

## Built on PokoHex

This homebrew is based on **[PokoHex](https://github.com/berichan/PokoHex) by [berichan](https://github.com/berichan)**. PokoHex worked out how Pokopia's save is laid out: the file format, the offsets, and what each value means. It also provides the game text and icons. PoKoHeX takes that work, rewritten in C++ for libnx, and runs it on the Switch itself. Without PokoHex this project wouldn't exist. All credit for the save research goes to berichan. Please star and support the original project.

The idea of editing saves on the console itself was inspired by [PKSE](https://github.com/kiasta/PKSE) by kiasta.

<p>
<img src="docs/screenshots/player.png" width="400"> <img src="docs/screenshots/bag.png" width="400">
<img src="docs/screenshots/residents.png" width="400"> <img src="docs/screenshots/catalogue.png" width="400">
</p>

## What it edits

| Section | What you can change |
|---|---|
| Player | Player name (every copy in the save), Life Coins |
| Bag | All 120 bag slots and the 10-slot secondary bar: item, count (1-255), paint colours and patterns. Items you add are also marked as obtained in the Collection. |
| Residents | Friendship (0-170) and the "name conversation finished" flag, for one resident or all of them. Filter by area or search by name. |
| Moves | Learn moves (including the Surf and Glide permissions). Unlock food boosts, Dive, and Water Gun's liquid absorption. |
| Reactions | Learn reactions. Each new reaction goes into a free reaction-wheel slot. |
| Catalogue | Pokédex, habitats, crafting recipes and cooking, one entry at a time or all at once |
| Flags | Toggle any of the 249 function flags. The known flags have names. |

PoKoHeX supports save versions **1.0.4**, **2.0.1** and **3.0.0**. On 1.0.4, only the name and the bag can be edited. If a save is from a newer version, PoKoHeX says so and leaves it alone.

### 3.0.0 support and its limits

3.0.0 support is PoKoHeX's own addition (PokoHex stops at 2.0.1). Its offsets were found by comparing one save before and after the 3.0.0 update and checking them against in-game values (player name, bag contents, Life Coins). Known limits:

- **Only Life Coins editing has been tested on a real console with a 3.0.0 save.** The other editors read the right data on desktop tests, but have not been tried in-game yet. Keep a backup (PoKoHeX makes one before every write).
- **Names come from 2.0.1 game text.** Items, Pokédex entries, recipes and reactions added in 3.0.0 may show as numbers or not appear in the lists.
- **Cooking** was placed from the surrounding data only, because the test save had no cooking entries unlocked.
- 3.0.0 grew the reaction table (128 to 255) and the item collection (4,600 to 6,000). PoKoHeX handles the new reaction-wheel position, but only edits the first 4,600 collection entries.

The map editor and the Photo Ops editor from PokoHex are not included.

## Where the save comes from

The start screen lists every Pokopia save it finds:

1. **Saves on the console.** PoKoHeX checks every game save on the console and lists each one that contains a Pokopia save (`G00/CMNDAT.BIN` and `S00/`). This also finds Pokopia when it's installed with Ounce2NX under another title ID.
2. **JKSV backups on the SD card.** These can be `.zip` files or folders in `sdmc:/JKSV/<title>/`.
   - A zip is unpacked to `sdmc:/switch/PoKoHeX/tmp/` while you edit it.
   - When you write, PoKoHeX rebuilds the zip with the edited file, checks it, and then replaces the original zip.
   - File names, order and dates in the zip are kept.
3. **Any other save folder** that you copy to `sdmc:/switch/PoKoHeX/saves/<name>/`.

When you edit the console save directly, you don't need JKSV, a zip, or a PC.

Close the game before you edit. A save can't be opened while its game is running or suspended.

## Safety

* Nothing is written until you press **+** (Write).
* Each write starts by copying the whole save to `sdmc:/switch/PoKoHeX/backups/<save>/<date_time>/`.
* After that, only `G00/CMNDAT.BIN` is replaced. The new file is checked before it's written, then read back and compared.
* **Save & Backups** lists every backup, and you can restore or delete any of them. A restore first makes a `_before-restore` copy of the current save.
* JKSV still works for backups and restores as usual.

## Install

1. Download `PoKoHeX.nro` from Releases or from the `build` branch.
2. Copy it to `sdmc:/switch/PoKoHeX/PoKoHeX.nro`.
3. Start it from the Homebrew Menu.

It runs in applet mode (from the Album) and in title-takeover mode.

## Controls

| Button | Action |
|---|---|
| D-pad / stick | Move |
| A | Open / edit / select |
| B | Back |
| ZL / ZR | Previous / next section |
| L / R | Page, switch tab or area, or -10/+10 when adjusting a value |
| Left / Right | Adjust a value |
| X | Bulk action for the section (learn all, max friendship, ...) |
| Y | Search (clears the slot in the Bag) |
| + | Write changes (backs up first) |
| − | Quit |

## Building

Switch (devkitPro with `switch-dev` and `switch-freetype`):

```
make
```

Desktop tests. These are unit tests plus an end-to-end UI run on a synthetic save, covering console, folder and zip sources:

```
make -f Makefile.host test     # needs g++, libfreetype-dev, zlib1g-dev, fonts-noto-cjk
make -f Makefile.host shots    # also writes screenshots to host_out/shots/
```

On every push to `main`, GitHub Actions builds `PoKoHeX.nro` and commits it to the `build` branch. Pushing a `v*` tag also attaches the `.nro` to a release.

## Legal

Only use PoKoHeX on saves from games you own, on a console you own.

PoKoHeX contains no game code, keys or Nintendo code. It only reads and edits save data that is already on your console or SD card, and everything stays on your Switch.

Questions about getting games, keys, dumps or running Pokopia on a Switch 1 will be closed.

PoKoHeX is not affiliated with Nintendo, The Pokémon Company, Game Freak or Creatures Inc. Nintendo Switch is a trademark of Nintendo. Pokémon, Pokopia and other game names belong to their owners.

## Credits & license

* **[PokoHex](https://github.com/berichan/PokoHex) by berichan.** This is the foundation of the project. The save format, offsets, game text and icons all come from PokoHex (GPLv3).
* **[PKSE](https://github.com/kiasta/PKSE) by kiasta.** It inspired editing saves directly on the console.
* [devkitPro](https://devkitpro.org) and [libnx](https://github.com/switchbrew/libnx): the toolchain and system library that build and run the `.nro`.
* [FreeType](https://freetype.org): draws all the text.
* [zlib](https://zlib.net): unpacks and repacks the save file, and reads and writes JKSV zips.
* [stb](https://github.com/nothings/stb) by Sean Barrett: stb_image loads the icons, and stb_image_write saves the screenshots in the test run.
* PoKoHeX for Switch is licensed under GPLv3, the same license as PokoHex. See `LICENSE`.

Only tested on a Nintendo Switch OLED. Use it at your own risk on your own saves, and keep backups. Please don't use it to cheat at the expense of others.
