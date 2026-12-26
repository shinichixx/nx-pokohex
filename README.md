# PoKoHeX for Nintendo Switch (nx-pokohex)

PoKoHeX is a Pokémon Pokopia save editor that runs as homebrew on a modded Nintendo Switch. It edits the save right on the console, with no PC step in between.

> [!IMPORTANT]
> **Only tested on a Nintendo Switch OLED** (Atmosphère, with Pokopia running through Ounce2NX). It may work on other models, but that hasn't been tested. Use it at your own risk, and keep backups.

## Built on PokoHex

This homebrew is based on **[PokoHex](https://github.com/berichan/PokoHex) by [berichan](https://github.com/berichan)**. PokoHex worked out how Pokopia's save is laid out: the file format, the offsets, and what each value means. It also provides the game text and icons. PoKoHeX takes that work, rewritten in C++ for libnx, and runs it on the Switch itself. Without PokoHex this project wouldn't exist. Please star and support the original project.

## Adapted from Pokopia-Editor

A big part of versions 1.2 and 1.4 comes from **[Pokopia-Editor](https://github.com/cycalo/Pokopia-Editor) by [cycalo](https://github.com/cycalo)**, a free desktop editor that also builds on PokoHex. We took cycalo's research, data and editing rules and rewrote them to run on the Switch. Thank you, cycalo.

**What we took**

- The names of everything added in 3.0.0 (items, residents, Pokédex entries, habitats, recipes, reactions) in all nine languages, and the new item icons
- Notes that tell apart items with the same name, such as what a sapling grows into
- The Collection section: outfits, hairstyles, Human Records, Ancient Artifacts, Highlight Reel, photo frames and filters
- The Quests section, with its quest names and the rules for completing a quest
- The accessories residents wear
- Upgrades by name, with what each one needs
- The rules for forgetting moves and reactions, and for locking Pokédex entries, habitats, outfits and hairstyles again
- Residents' thank points, gift level and the day you met them
- Sorting the bag, and saving and loading a whole bag
- Reading the photos in the save
- Fixes for reactions, cooking, and Pokémon shown as "?" on habitat pages

**What we left out, and why**

| In Pokopia-Editor | Why it isn't in PoKoHeX |
|---|---|
| Island map editor, 2D and 3D | It's built for a mouse, a keyboard and a large window, and its 3D models are made from a copy of the game's files. PoKoHeX draws a simple controller-driven screen without 3D. The islands are also in separate save files, and PoKoHeX only writes `CMNDAT.BIN`. |
| Game mods (Play as Pokemon, Resident Battle Stadium, Unlimited Storage Range) | They change the game, not the save. Their downloads are for emulators, Recompia and Switch 2, and cycalo says the Switch 2 ones don't work on a Switch 1. |

**Want the full editor?** Go to **[cycalo's Pokopia-Editor page](https://github.com/cycalo/Pokopia-Editor)**, [download the editor](https://github.com/cycalo/Pokopia-Editor/releases/latest), and support cycalo's work by giving the project a star. It runs on Windows, with experimental Linux and macOS versions.

## Also inspired by

The idea of editing saves on the console itself was inspired by [PKSE](https://github.com/kiasta/PKSE) by kiasta.

<p>
<img src="docs/screenshots/player.png" width="400"> <img src="docs/screenshots/bag.png" width="400">
<img src="docs/screenshots/residents.png" width="400"> <img src="docs/screenshots/catalogue.png" width="400">
<img src="docs/screenshots/collection.png" width="400"> <img src="docs/screenshots/quests.png" width="400">
<img src="docs/screenshots/upgrades.png" width="400"> <img src="docs/screenshots/wheel.png" width="400">
</p>

The app follows the Switch's own theme: light with Basic White, black with Basic Black (System Settings > Themes).

## What it edits

| Section | What you can change |
|---|---|
| Player | Player name (every copy in the save), Life Coins (up to 999,999) |
| Bag | All 120 bag slots and the 10-slot secondary bar: item, count (1-255), paint colours and patterns. Items you add are also marked as obtained in the Collection. Bag tools (R): move or swap items, sort by number or name, and save or load a whole bag as a file. |
| Residents | Friendship (0-170) and the "name conversation finished" flag, for one resident or all of them. Filter by area or search by name. Shows when you met them. Thank points and gift level (experimental). On 3.0.0, also the accessories they wear (experimental). |
| Moves | Learn or forget moves (including the Surf and Glide permissions). Unlock or remove food boosts, Dive, and Water Gun's liquid absorption. Set up the 8-slot move wheel. |
| Reactions | Learn or forget reactions. Each new reaction goes into a free wheel slot. Arrange the 24 wheel slots. |
| Upgrades | Bag size, PP, jump, painting, workbench, drone camera and item search (3.0.0), and the Poké Center PC's features |
| Catalogue | Pokédex, habitats, crafting recipes and cooking, one entry at a time or all at once. Unlocking a habitat also shows its registered Pokémon on the habitat page. Pokédex entries and habitats can be locked again. |
| Collection | Outfits and hairstyles (outfits didn't work when tested, see [known limits](#300-support-and-its-limits)), Human Records, Ancient Artifacts, Highlight Reel, photo frames and photo filters. Outfits and hairstyles can be locked again. |
| Photos | View the photos you took in the game and copy them to the SD card, exactly as they are in the save. PoKoHeX never changes them. |
| Quests | See the state of every quest, and complete, restart or reset one (experimental) |
| Flags | Toggle any of the 249 function flags. The known flags have names. |

PoKoHeX supports save versions **1.0.4**, **2.0.1** and **3.0.0**. On 1.0.4, only the name and the bag can be edited. If a save is from a newer version, PoKoHeX says so and leaves it alone.

### Proceed with caution

> [!WARNING]
> **Editing quests, accessories, thank points and gift level is experimental. Back up your save before proceeding.** None of these has been tested in-game with PoKoHeX, and a wrong quest state can upset your progress. What thank points and gift level do in the game isn't confirmed. PoKoHeX shows a warning and offers a backup before the first of these edits. Only edit quests that are stuck.

Completing a quest applies the flags, moves and recipes it gives. Scenes, buildings and move-ins can only be done by the game, so they are skipped. PoKoHeX tells you how many steps that is.

### 3.0.0 support and its limits

PokoHex stops at 2.0.1. PoKoHeX's 3.0.0 offsets were found by comparing one save before and after the update. They match the offsets that [Pokopia-Editor](https://github.com/cycalo/Pokopia-Editor) took from the game's own data. Known limits:

- **Only adding items and changing Life Coins have been confirmed on a real console with a 3.0.0 save.** Everything else has only been checked on desktop with copies of real saves. Keep a backup (PoKoHeX makes one before every write).
- **Unlocking an outfit didn't work when tested on the console.** PoKoHeX writes the same value to the save as Pokopia-Editor does, so the cause isn't known yet. Hairstyles are stored the same way and may have the same problem.
- **Some text stays in English**, whatever language you pick: the menus, some quest and outfit names, and some item notes. 136 of the 334 items added in 3.0.0 have no icon of their own.
- Patterns aren't offered for items added in 3.0.0, only colours.

The map editor from PokoHex is not included.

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

* Every edit can be undone with the left stick and redone with the right stick, until you close the save.
* Nothing is written until you press **+** (Write), which first lists every change you made.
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
| Left / right stick click | Undo / redo |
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
./host_build/pokonx_host --shots --dark    # the same in the dark theme
```

On every push to `main`, GitHub Actions builds `PoKoHeX.nro` and commits it to the `build` branch. Pushing a `v*` tag also attaches the `.nro` to a release.

## Legal

Only use PoKoHeX on saves from games you own, on a console you own.

PoKoHeX contains no game code, keys or Nintendo code. It only reads and edits save data that is already on your console or SD card, and everything stays on your Switch.

Questions about getting games, keys, dumps or running Pokopia on a Switch 1 will be closed.

PoKoHeX is not affiliated with Nintendo, The Pokémon Company, Game Freak or Creatures Inc. Nintendo Switch is a trademark of Nintendo. Pokémon, Pokopia and other game names belong to their owners.

## Credits & license

* **[PokoHex](https://github.com/berichan/PokoHex) by berichan.** This is the foundation of the project. The save format, the 1.0.4 and 2.0.1 offsets, and most game text and icons come from PokoHex (GPLv3).
* **[Pokopia-Editor](https://github.com/cycalo/Pokopia-Editor) by cycalo** (GPLv3). The 3.0.0 names, icons and tables, the wardrobe, records, artifacts, quest and accessory data and rules, the habitat page fix, the upgrade list, the rules for locking things again and the photo file layout come from it. `tools/import_pokopia_editor.py` shows what was imported.
* **MrGrangerplays** mapped the Withered Wasteland quest names used by Pokopia-Editor and PoKoHeX.
* **[PKSE](https://github.com/kiasta/PKSE) by kiasta.** It inspired editing saves directly on the console.
* [devkitPro](https://devkitpro.org) and [libnx](https://github.com/switchbrew/libnx): the toolchain and system library that build and run the `.nro`.
* [FreeType](https://freetype.org): draws all the text.
* [Inter](https://github.com/rsms/inter) by The Inter Project Authors (SIL Open Font License, see `romfs/font/OFL.txt`): the typeface. Japanese, Chinese and Korean text uses the Switch's own fonts.
* [zlib](https://zlib.net): unpacks and repacks the save file, and reads and writes JKSV zips.
* [stb](https://github.com/nothings/stb) by Sean Barrett: stb_image loads the icons and photos, and stb_image_write saves the screenshots in the test run.
* PoKoHeX for Switch is licensed under GPLv3, the same license as PokoHex. See `LICENSE`.

Only tested on a Nintendo Switch OLED. Use it at your own risk on your own saves, and keep backups. Please don't use it to cheat at the expense of others.
