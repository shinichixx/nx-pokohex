"""Merge the game 3.0.0 data of cycalo's Pokopia-Editor (GPLv3) into romfs/.

Usage: python3 -I tools/import_pokopia_editor.py PATH_TO_POKOPIA_EDITOR

Source: https://github.com/cycalo/Pokopia-Editor (imported from commit ff6bc64).
Only adds entries: names and table rows that romfs/ already has are never changed.
item_paint.bin keeps our values (they also hold the "takes patterns" bit) and only gains the new items.
Needs Pillow (wardrobe icons are scaled down).
"""
import json
import re
import shutil
import struct
import sys
from pathlib import Path

from PIL import Image

if len(sys.argv) != 2:
    sys.exit(__doc__)
SRC = Path(sys.argv[1]) / "data"
ROM = Path(__file__).resolve().parent.parent / "romfs"
BYTE = ROM / "byte"


def lines(path):
    t = path.read_text(encoding="utf-8-sig").replace("\r", "")
    return t[:-1].split("\n") if t.endswith("\n") else t.split("\n")


def u16(path):
    b = path.read_bytes()
    return list(struct.unpack(f"<{len(b) // 2}H", b))


def load(name):
    return json.loads((SRC / name).read_text(encoding="utf-8"))


new = {k: set(v) for k, v in load("new_in_3.0.0.json").items()}

# ---- names (English only)
for kind in ("item", "dex", "habitat", "reaction", "villager", "photoop", "photoframe"):
    path = ROM / "text" / "en" / f"text_{kind}_en.txt"
    ours, theirs = lines(path), lines(SRC / f"{kind}.txt")
    out = [ours[i] if i < len(ours) and ours[i].strip() else (theirs[i] if i < len(theirs) else "")
           for i in range(max(len(ours), len(theirs)))]
    path.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")

# ---- u16 tables: fill only the rows that are empty here
for ours, theirs, empty in (("catalogue_cooking", "catalog_cooking", 0), ("catalogue_dex", "catalog_dex", 0xFFFF),
                            ("catalogue_recipes", "catalog_recipes", 0), ("catalogue_residents", "catalog_residents", 0),
                            ("item_menuicon", "item_menuicon", 0), ("villager_portrait", "villager_portrait", 0)):
    a, b = u16(BYTE / f"{ours}.bin"), u16(SRC / f"{theirs}.bin")
    a += [empty] * (len(b) - len(a))
    a = [b[i] if v == empty and i < len(b) else v for i, v in enumerate(a)]
    (BYTE / f"{ours}.bin").write_bytes(struct.pack(f"<{len(a)}H", *a))
shutil.copyfile(SRC / "catalog_records.bin", BYTE / "catalogue_records.bin")
shutil.copyfile(SRC / "catalog_artifacts.bin", BYTE / "catalogue_artifacts.bin")

paint, theirs = bytearray((BYTE / "item_paint.bin").read_bytes()), (SRC / "item_paint.bin").read_bytes()
paint += bytes(len(theirs) - len(paint))
for i in new["item"]:
    paint[i] = theirs[i]
(BYTE / "item_paint.bin").write_bytes(paint)

# ---- text tables
(BYTE / "new_in_300.txt").write_text(
    "".join(f"{k} {' '.join(map(str, sorted(v)))}\n" for k, v in sorted(new.items())), encoding="utf-8")
(BYTE / "habitat_pokemon.txt").write_text(
    "".join(f"{k} {' '.join(map(str, v))}\n" for k, v in load("habitat_pokemon.json").items()), encoding="utf-8")

acc = load("accessories.json")
rows = [f"part {k} {g} {name}".rstrip() for k, (g, name) in acc["parts"].items()]
rows += [f"item {k} {item} {' '.join(map(str, groups))}" for k, (item, groups) in acc["items"].items()]
rows += [f"resident {k} {' '.join(map(str, v))}" for k, v in acc["residents"].items()]
(BYTE / "accessories.txt").write_text("\n".join(rows) + "\n", encoding="utf-8")


def effects(cmds):
    """f/u = flag on/off, m = move, r = recipe row; everything else only the game can do (counted)."""
    out, other = [], 0
    for t, *p in cmds:
        p += [0] * 8
        if t == 1:
            out += [f"f{v}" for v in p[:4] if v]
        elif t == 0x19:
            out.append(("f" if p[1] else "u") + str(p[0]))
        elif t == 2:
            out.append(f"m{p[0]}")
        elif t == 3:
            out.append(f"r{p[0]}")
        else:
            other += 1
    return f"{','.join(out)}|{other}"


mapped = load("quest_names.json")["names"]
rows = []
for q, v in load("quests.json").items():
    title = v.get("title") or mapped.get(q, "")
    src = "game" if v.get("title") else "player" if title else ""
    assert "|" not in title
    rows.append(f"{q}|{title}|{src}|{effects(v.get('start', []))}|{effects(v.get('done', []))}")
(BYTE / "quests.txt").write_text("\n".join(rows) + "\n", encoding="utf-8")

# ---- outfits and hairstyles, read from the lists in pokopia_save.py (id in the item list, name)
src = (SRC.parent / "pokopia_save.py").read_text(encoding="utf-8")
ns = {}
exec(re.search(r"^OUTFITS = .*?^# available without", src, re.S | re.M).group(0), {"__builtins__": {
    "enumerate": enumerate, "zip": zip, "range": range, "list": list}}, ns)
(ROM / "icon" / "wardrobe").mkdir(exist_ok=True)
rows = []
for kind, prefix, entries in (("outfit", "outfit_", ns["OUTFITS"]), ("hair", "hair_", ns["HAIRSTYLES"])):
    for i, name in entries:
        if not i:
            continue
        rows.append(f"{i} {kind} {name}")
        icon = SRC / "icons" / "wardrobe" / (prefix + re.sub(r"[^a-z0-9]+", "_", name.lower().replace("é", "e")) + ".png")
        if icon.is_file():
            Image.open(icon).convert("RGBA").resize((96, 96), Image.LANCZOS).save(
                ROM / "icon" / "wardrobe" / f"wardrobe_{i:04}.png", optimize=True)
        else:
            print("no icon:", name, icon.name)
(BYTE / "wardrobe.txt").write_text("\n".join(rows) + "\n", encoding="utf-8")

# ---- icons that are missing here
for theirs, ours in (("items", "item"), ("villagers", "villager"), ("reactions", "reaction")):
    n = 0
    for p in sorted((SRC / "icons" / theirs).glob(f"{ours}_*.png")):
        dst = ROM / "icon" / ours / p.name
        if not dst.exists():
            shutil.copyfile(p, dst)
            n += 1
    print(f"{ours} icons added: {n}")
