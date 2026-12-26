// Catalogue and Collection: Pokedex, habitats, recipes, wardrobe, records, photo unlocks. Everything past Cooking and the
// habitat page reveal follow Pokopia-Editor by cycalo (https://github.com/cycalo/Pokopia-Editor, GPLv3).
#include <algorithm>
#include <map>
#include <memory>
#include <sstream>

#include "save.h"

namespace poko {

// ---------------------------------------------------------------- catalogue info
namespace catalogueinfo {
struct Tables {
    std::vector<uint16_t> dexRows, recipes, cooking, residents;
    std::vector<uint16_t> records;    // record number -> item
    std::vector<uint16_t> artifacts;  // row * 2 -> item; row * 2 + 1 -> section in the low byte
    std::map<int, std::string> outfits, hairstyles;  // item ID -> name
    std::map<int, std::vector<int>> habitatPokemon;  // habitat -> Pokedex slots
};
static const Tables& tables() {
    static std::unique_ptr<Tables> t;
    if (!t) {
        t.reset(new Tables);
        t->dexRows = res::readU16("catalogue_dex.bin");
        t->recipes = res::readU16("catalogue_recipes.bin");
        t->cooking = res::readU16("catalogue_cooking.bin");
        t->residents = res::readU16("catalogue_residents.bin");
        t->records = res::readU16("catalogue_records.bin");
        t->artifacts = res::readU16("catalogue_artifacts.bin");
        for (auto& line : res::readLines("wardrobe.txt")) {
            std::istringstream in(line);
            int id;
            std::string kind, name;
            if (!(in >> id >> kind) || !std::getline(in >> std::ws, name)) continue;
            (kind == "hair" ? t->hairstyles : t->outfits)[id] = name;
        }
        for (auto& line : res::readLines("habitat_pokemon.txt")) {
            std::istringstream in(line);
            int habitat;
            if (!(in >> habitat)) continue;
            for (int slot; in >> slot;) t->habitatPokemon[habitat].push_back(slot);
        }
    }
    return *t;
}

static bool nonEmpty(const std::vector<std::string>& list, size_t i) { return i < list.size() && !list[i].empty(); }

// Name of each type in new_in_300.txt.
static const char* newKind(CatalogueType type) {
    switch (type) {
        case CatalogueType::Pokedex: return "dex";
        case CatalogueType::Habitats: return "habitat";
        case CatalogueType::Crafting: return "recipe";
        case CatalogueType::Cooking: return "cooking";
        case CatalogueType::Outfits:
        case CatalogueType::Hairstyles: return "wardrobe";
        case CatalogueType::Records: return "record";
        case CatalogueType::Artifacts: return "artifact";
        case CatalogueType::HighlightReel: return "photoop";
        case CatalogueType::PhotoFrames: return "frame";
        case CatalogueType::PhotoFilters: return "filter";
    }
    return "";
}

bool isPublic(CatalogueType type, int index, const SaveLayout& layout) {
    if (index <= 0 || !layout.knows(newKind(type), index)) return false;
    auto& s = game::english();
    auto& t = tables();
    switch (type) {
        case CatalogueType::Pokedex:
            return (size_t)index < t.dexRows.size() && t.dexRows[index] != 0xFFFF && nonEmpty(s.dex, index);
        case CatalogueType::Habitats:
            return nonEmpty(s.habitats, index);
        case CatalogueType::Crafting:
            return (size_t)index < t.recipes.size() && t.recipes[index] != 0 && nonEmpty(s.items, t.recipes[index]);
        case CatalogueType::Cooking:
            return std::find(t.cooking.begin(), t.cooking.end(), (uint16_t)index) != t.cooking.end() &&
                   nonEmpty(s.items, index);
        case CatalogueType::Outfits: return t.outfits.count(index) != 0;
        case CatalogueType::Hairstyles: return t.hairstyles.count(index) != 0;
        case CatalogueType::Records:
        case CatalogueType::Artifacts:
            return index < Catalogue::RecordCount && item(type, index) != 0 && nonEmpty(s.items, item(type, index));
        case CatalogueType::HighlightReel: return index < Catalogue::PhotoOpCount && nonEmpty(s.photoops, index);
        case CatalogueType::PhotoFrames: return index < Catalogue::PhotoFrameCount && nonEmpty(s.photoframes, index);
        case CatalogueType::PhotoFilters: return index < 16 && nonEmpty(s.photofilters, index);
    }
    return false;
}

uint16_t item(CatalogueType type, int index) {
    if (type == CatalogueType::Cooking) return (uint16_t)index;
    auto& t = tables();
    if (type == CatalogueType::Crafting && index >= 0 && (size_t)index < t.recipes.size()) return t.recipes[index];
    if (type == CatalogueType::Records && index >= 0 && (size_t)index < t.records.size()) return t.records[index];
    if (type == CatalogueType::Artifacts && index >= 0 && (size_t)index * 2 < t.artifacts.size()) return t.artifacts[index * 2];
    return 0;
}

int resident(int index) {
    auto& t = tables();
    return (index >= 0 && (size_t)index < t.residents.size()) ? t.residents[index] : 0;
}

std::vector<int> cookingVariants(int item, const SaveLayout& layout) {
    auto& t = tables();
    std::vector<int> out;
    for (size_t i = 1; i < t.cooking.size(); i++)
        if (t.cooking[i] == item && layout.knows("cook_row", (int)i)) out.push_back((int)i);
    return out;
}

static std::string at(const std::vector<std::string>& list, size_t i) { return i < list.size() ? list[i] : ""; }

std::string name(CatalogueType type, int index) {
    auto& s = game::strings();
    switch (type) {
        case CatalogueType::Pokedex: {
            int r = resident(index);
            std::string n = r > 0 ? at(s.villagers, r) : "";
            return n.empty() ? at(s.dex, index) : n;
        }
        case CatalogueType::Habitats: return at(s.habitats, index);
        case CatalogueType::Crafting: return at(s.items, item(type, index));
        case CatalogueType::Cooking: return at(s.items, index);
        case CatalogueType::Outfits:
        case CatalogueType::Hairstyles: {
            std::string n = index > 0 ? at(s.wardrobe, index) : "";
            if (!n.empty()) return n;
            auto& names = type == CatalogueType::Outfits ? tables().outfits : tables().hairstyles;
            auto it = names.find(index);
            return it != names.end() ? it->second : "";
        }
        case CatalogueType::Records: return at(s.items, item(type, index));
        case CatalogueType::Artifacts: {
            std::string n = at(s.items, item(type, index));
            switch (tables().artifacts[index * 2 + 1] & 0xFF) {
                case 1: return n + " (Lost Relics L)";
                case 2: return n + " (Lost Relics S)";
                case 3: return n + " (Fossils)";
                case 8: return n + " (Treasure Maps)";
                default: return n;
            }
        }
        case CatalogueType::HighlightReel: return at(s.photoops, index);
        case CatalogueType::PhotoFrames: return at(s.photoframes, index);
        case CatalogueType::PhotoFilters: return at(s.photofilters, index);
    }
    return "";
}

struct EntryCache {
    std::vector<Entry> list;
    int lang = -1;
};
static EntryCache g_cache[2][kCatalogueTypeCount];  // [game 3.0.0 or later][type]

const std::vector<Entry>& entries(CatalogueType type, const SaveLayout& layout) {
    EntryCache& cache = g_cache[layout.is300()][(int)type];
    if (cache.lang == game::languageIndex()) return cache.list;
    int count = 0;
    switch (type) {
        case CatalogueType::Pokedex: count = Catalogue::PokedexCount; break;
        case CatalogueType::Habitats: count = (int)game::strings().habitats.size(); break;
        case CatalogueType::Crafting: count = Catalogue::RecipeCount; break;
        case CatalogueType::Cooking: count = (int)game::strings().items.size(); break;
        case CatalogueType::Outfits:
        case CatalogueType::Hairstyles: count = layout.obtainedItemsCount; break;
        case CatalogueType::Records:
        case CatalogueType::Artifacts: count = Catalogue::RecordCount; break;
        case CatalogueType::HighlightReel: count = Catalogue::PhotoOpCount; break;
        case CatalogueType::PhotoFrames: count = Catalogue::PhotoFrameCount; break;
        case CatalogueType::PhotoFilters: count = 16; break;
    }
    std::vector<Entry> out;
    for (int i = 1; i < count; i++)
        if (isPublic(type, i, layout)) out.push_back({i, name(type, i)});
    cache.list = std::move(out);
    cache.lang = game::languageIndex();
    return cache.list;
}

void invalidate() {
    for (auto& version : g_cache)
        for (auto& c : version) c.lang = -1;
}

const char* title(CatalogueType type) {
    switch (type) {
        case CatalogueType::Pokedex: return "Pokédex";
        case CatalogueType::Habitats: return "Habitats";
        case CatalogueType::Crafting: return "Crafting";
        case CatalogueType::Cooking: return "Cooking";
        case CatalogueType::Outfits: return "Outfits";
        case CatalogueType::Hairstyles: return "Hairstyles";
        case CatalogueType::Records: return "Records";
        case CatalogueType::Artifacts: return "Artifacts";
        case CatalogueType::HighlightReel: return "Highlight Reel";
        case CatalogueType::PhotoFrames: return "Frames";
        case CatalogueType::PhotoFilters: return "Filters";
    }
    return "Catalogue";
}

const char* status(CatalogueType type, int state) {
    switch (type) {
        case CatalogueType::Pokedex: return state == 2 ? "Registered" : state == 1 ? "Seen" : "Not seen";
        case CatalogueType::Habitats: return state == 2 ? "Built" : state == 1 ? "Discovered" : "Undiscovered";
        case CatalogueType::Crafting: return state == 2 ? "Learned" : "Not learned";
        case CatalogueType::Cooking: return state == 2 ? "Known" : state == 1 ? "Partly known" : "Unknown";
        case CatalogueType::Outfits:
        case CatalogueType::Hairstyles: return state == 2 ? "Owned" : "Not owned";
        case CatalogueType::Records:
        case CatalogueType::Artifacts: return state == 2 ? "Found" : "Not found";
        case CatalogueType::HighlightReel: return state == 2 ? "Completed" : "Not completed";
        case CatalogueType::PhotoFrames:
        case CatalogueType::PhotoFilters: return state == 2 ? "Unlocked" : "Locked";
    }
    return "";
}

const char* action(CatalogueType type, bool all) {
    switch (type) {
        case CatalogueType::Pokedex: return all ? "Register all" : "Register";
        case CatalogueType::Habitats: return all ? "Record all built" : "Record built";
        case CatalogueType::Crafting: return all ? "Learn all" : "Learn";
        case CatalogueType::Cooking: return all ? "Mark all known" : "Mark known";
        case CatalogueType::Records:
        case CatalogueType::Artifacts: return all ? "Mark all found" : "Mark found";
        case CatalogueType::HighlightReel: return all ? "Complete all" : "Complete";
        case CatalogueType::Outfits:
        case CatalogueType::Hairstyles:
        case CatalogueType::PhotoFrames:
        case CatalogueType::PhotoFilters: return all ? "Unlock all" : "Unlock";
    }
    return "";
}
}  // namespace catalogueinfo

// ---------------------------------------------------------------- catalogue
Catalogue::Catalogue(uint8_t* data, const SaveLayout& layout)
    : L_(layout),
      d_(data),
      dex_(data + layout.pokedexOffset),
      hab_(data + layout.habitatOffset),
      rec_(data + layout.recipeOffset),
      cook_(data + layout.cookingOffset) {}

uint8_t* Catalogue::flagByte(CatalogueType type, int index) const {
    int photos = L_.photoHistoryOffset;
    switch (type) {
        case CatalogueType::Outfits:
        case CatalogueType::Hairstyles: return d_ + L_.obtainedItemsOffset + index;
        case CatalogueType::Records: return d_ + L_.recordOffset + index;
        case CatalogueType::Artifacts: return d_ + L_.artifactOffset + index;
        case CatalogueType::HighlightReel: return d_ + photos + index;
        case CatalogueType::PhotoFrames: return d_ + photos + PhotoOpCount + index;
        case CatalogueType::PhotoFilters: return d_ + photos + PhotoOpCount + PhotoFrameCount + index;
        default: throw SaveError("Select a catalogue entry.");
    }
}

int Catalogue::count(CatalogueType type) const {
    int n = 0;
    for (auto& e : entries(type)) n += state(type, e.value) == 2;
    return n;
}

int Catalogue::state(CatalogueType type, int index) const {
    if (!catalogueinfo::isPublic(type, index, L_)) throw SaveError("Select a catalogue entry.");
    switch (type) {
        case CatalogueType::Pokedex:
            return (dex_[index] & 3) == 3 ? 2 : (dex_[index] & 8) != 0 ? 1 : 0;
        case CatalogueType::Habitats:
            return (hab_[index * HabitatSize] & 2) != 0 ? 2 : (hab_[index * HabitatSize] & 1) != 0 ? 1 : 0;
        case CatalogueType::Crafting:
            return (rec_[index * RecipeSize + 4] & 2) != 0 ? 2 : 0;
        case CatalogueType::Cooking: {
            // A dish can have several ways to cook it, each with its own row.
            int known = 0, all = 0;
            for (int i : catalogueinfo::cookingVariants(index, L_)) {
                all++;
                known += cook_[i] & 1;
            }
            return known == 0 ? 0 : known == all ? 2 : 1;
        }
        case CatalogueType::Outfits:
        case CatalogueType::Hairstyles: return *flagByte(type, index) != 0 ? 2 : 0;
        default: return (*flagByte(type, index) & 1) != 0 ? 2 : 0;
    }
    return 0;
}

bool Catalogue::canUnlock(CatalogueType type, int index, bool partial) const {
    return state(type, index) < (partial ? 1 : 2) &&
           (!partial || type == CatalogueType::Pokedex || type == CatalogueType::Habitats);
}

void Catalogue::unlock(CatalogueType type, int index, bool partial) {
    if (canUnlock(type, index, partial)) unlockIds(type, {index}, partial);
}

int Catalogue::unlockAll(CatalogueType type) {
    std::vector<int> ids;
    for (auto& e : entries(type))
        if (canUnlock(type, e.value)) ids.push_back(e.value);
    unlockIds(type, ids, false);
    return (int)ids.size();
}

void Catalogue::lock(CatalogueType type, int index) {
    if (!canLock(type)) throw SaveError("This can't be locked again.");
    if (state(type, index) == 0) return;
    switch (type) {
        case CatalogueType::Pokedex: dex_[index] &= 0xF0; break;
        case CatalogueType::Habitats: {
            uint8_t* h = hab_ + index * HabitatSize;
            h[0] &= 0xF8;
            std::fill(h + 4, h + 8, 0);
            for (int c = 1; c < CreatureCount; c++) {  // its Pokemon turn back into "?"
                uint8_t* r = hint(c, index);
                r[0] &= (uint8_t)~(1 << (index & 7));
                r[HintBitmapSize] &= (uint8_t)~(1 << (index & 7));
            }
            break;
        }
        default: *flagByte(type, index) = 0; break;
    }
}

void Catalogue::unlockIds(CatalogueType type, const std::vector<int>& ids, bool partial) {
    if (ids.empty()) return;
    int order = 0;
    if (type == CatalogueType::Crafting) {
        for (int i = 0; i < RecipeCount; i++) order = std::max(order, (int)rd16(rec_ + i * RecipeSize + 2));
        if (order + (int)ids.size() > 0xFFFF) throw SaveError("There's no room for more recipes in the learned order.");
    }
    for (int id : ids) {
        switch (type) {
            case CatalogueType::Crafting: {
                uint8_t* t = rec_ + id * RecipeSize;
                wr16(t + 2, (uint16_t)++order);
                t[4] |= 2;
                break;
            }
            case CatalogueType::Pokedex: dex_[id] |= partial ? 8 : 3; break;
            case CatalogueType::Habitats: hab_[id * HabitatSize] |= partial ? 1 : 3; break;
            case CatalogueType::Cooking: {
                for (int row : catalogueinfo::cookingVariants(id, L_)) cook_[row] |= 1;
                break;
            }
            case CatalogueType::Outfits:
            case CatalogueType::Hairstyles: *flagByte(type, id) = 1; break;
            case CatalogueType::Artifacts: {
                *flagByte(type, id) |= 1;
                uint8_t& obtained = d_[L_.obtainedItemsOffset + catalogueinfo::item(type, id)];
                if (obtained == 0) obtained = 0x43;
                break;
            }
            default: *flagByte(type, id) |= 1; break;
        }
    }
    if (type == CatalogueType::Habitats || (type == CatalogueType::Pokedex && !partial)) revealHabitatPokemon(type, ids);
}

void Catalogue::revealHabitatPokemon(CatalogueType changed, const std::vector<int>& ids) {
    auto& t = catalogueinfo::tables();
    auto has = [&](int id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    for (auto& h : t.habitatPokemon) {
        int habitat = h.first;
        if (habitat <= 0 || habitat >= HintBitmapSize * 8 || (hab_[habitat * HabitatSize] & 1) == 0) continue;
        if (changed == CatalogueType::Habitats && !has(habitat)) continue;
        for (int slot : h.second) {
            if (changed == CatalogueType::Pokedex && !has(slot)) continue;
            if (!catalogueinfo::isPublic(CatalogueType::Pokedex, slot, L_) || (dex_[slot] & 3) == 0) continue;
            int creature = t.dexRows[slot];
            if (creature <= 0 || creature >= CreatureCount) continue;
            uint8_t* r = hint(creature, habitat);
            r[0] |= (uint8_t)(1 << (habitat & 7));
            r[HintBitmapSize] |= (uint8_t)(1 << (habitat & 7));
        }
    }
}


}  // namespace poko
