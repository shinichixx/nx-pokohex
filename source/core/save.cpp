#include "save.h"

#include <zlib.h>

#include <algorithm>
#include <map>

namespace poko {

// ---------------------------------------------------------------- layouts
//                                           version     dataSize  name      inventory villagers home      abilities flags     coins     photos
const SaveLayout SaveLayout::Version70 = {0x02000046, 0x3EF3DC, 0x3ECF92, 0x3ED7C1, 0,   0,        0,        0,        0,        0,        "1.0.4"};
const SaveLayout SaveLayout::Version381 = {0x0200017D, 0x470CED, 0x46E0E5, 0x46ECEA, 1050, 0x79824, 0x405047, 0x220F04, 0x46D080, 0x467E5E, "2.0.1",
                                           // pokedex habitat   recipe    cooking   obtained  reactions, items
                                           0x426EFF, 0x4256FF, 0x3FCB4C, 0x3FEE74, 0x402ED9, 128, 4600,
                                           // records artifacts quests    (801+)    (1001+) count accessories
                                           0x4670BC, 0x4671E8, 0x221F5C, 0x22275C, 0, 1001, 0};
// 3.0.0 offsets were mapped by comparing the same save before and after the update,
// then checked against in-game values (name, bag contents, Life Coins). They match the ones Pokopia-Editor by cycalo
// (https://github.com/cycalo/Pokopia-Editor, GPLv3) took from the game's own field directory. The records, artifacts,
// quests and accessories offsets of both versions come from there.
const SaveLayout SaveLayout::Version600 = {0x02000258, 0x47BAA5, 0x478A9A, 0x479AA2, 1050, 0x79824, 0x40F911, 0x227DEA, 0x477A35, 0x4727A7, "3.0.0",
                                           0x431848, 0x430048, 0x406E9E, 0x4091C6, 0x40D22B, 255, 6000,
                                           0x471A05, 0x471B31, 0x228E42, 0x229642, 0x229842, 1201, 0x221346};

const SaveLayout* SaveLayout::get(uint32_t version) {
    if (version == Version70.version) return &Version70;
    if (version == Version381.version) return &Version381;
    if (version == Version600.version) return &Version600;
    return nullptr;
}

// ---------------------------------------------------------------- paint info
namespace paintinfo {
static const char* const kNames[] = {"Default", "White", "Red", "Blue",  "Yellow", "Green", "Aquamarine",
                                     "Orange",  "Purple", "Brown", "Cyan", "Rose",   "Lime",  "Beige",
                                     "Plum",    "Navy",  "Black", "Gray", "Pink"};
static const std::vector<uint8_t>& table() {
    static std::vector<uint8_t> items;
    static bool loaded = false;
    if (!loaded) {
        items = res::readBinary("item_paint.bin");
        if (items.size() != 6000) throw SaveError("The paint catalog is invalid.");
        for (auto z : items)
            if ((z & ~7) != 0 || z == 4) throw SaveError("The paint catalog is invalid.");
        loaded = true;
    }
    return items;
}
int colorCount(uint16_t item) { return item < table().size() ? (table()[item] & 3) : 0; }
bool allowsPattern(uint16_t item) { return item < table().size() && (table()[item] & 4) != 0; }
const char* colorName(int color) { return (color >= 0 && color <= ColorCount) ? kNames[color] : "Unknown"; }
}  // namespace paintinfo

// ---------------------------------------------------------------- item
void Item::setRawValue(uint32_t value) {
    wr32(raw_, value);
    // New items also need an entry in the Collection.
    int id = (int)(value & ItemIdMask);
    if (id != 0 && id < obtainedLen_ && obtained_[id] == 0) obtained_[id] = 0x43;
}

void Item::setItemId(uint16_t id) {
    if (id > ItemIdMask) throw SaveError("Item ID is out of range.");
    setRawValue((rawValue() & ~ItemIdMask) | id);
}

ItemPaint Item::paint() const {
    uint32_t v = rawValue();
    // Patterns share the first color byte; values 32..131 select patterns 1..100.
    uint16_t first = (uint16_t)((v >> 13) & 255);
    ItemPaint p;
    p.color1 = first < 32 ? first : 0;
    p.color2 = (uint16_t)((v >> 21) & 31);
    p.color3 = (uint16_t)((v >> 26) & 31);
    p.pattern = first < 32 ? 0 : (uint16_t)(first - 31);
    return p;
}

void Item::setPaint(const ItemPaint& value) {
    if (paint() == value) return;
    int count = paintCount();
    if (isEmpty() || count == 0) throw SaveError("This item cannot be painted.");
    if (value.pattern > paintinfo::PatternCount || (value.pattern != 0 && !allowsPattern()))
        throw SaveError("Select a supported pattern.");
    if ((value.pattern == 0 && value.color1 > paintinfo::ColorCount) ||
        (count > 1 && value.color2 > paintinfo::ColorCount) || (count > 2 && value.color3 > paintinfo::ColorCount))
        throw SaveError("Select a supported color.");
    uint32_t first = value.pattern == 0 ? value.color1 : (uint32_t)value.pattern + 31;
    uint32_t result = (rawValue() & ~0x001FE000u) | (first << 13);
    if (count > 1) result = (result & ~0x03E00000u) | ((uint32_t)value.color2 << 21);
    if (count > 2) result = (result & ~0x7C000000u) | ((uint32_t)value.color3 << 26);
    setRawValue(result);
}

void Item::set(uint16_t itemId, int count) {
    if (itemId > ItemIdMask) throw SaveError("Item ID is out of range.");
    if (count < 0 || count > MaxCount) throw SaveError("Count must be 0-255.");
    if (itemId == 0 || count == 0) {
        memset(raw_, 0, SIZE);
        return;
    }
    // Variant and placement bits belong to the old item.
    if (this->itemId() != itemId) setRawValue(0);
    setItemId(itemId);
    setCount((uint8_t)count);
}

std::string Item::paintDescription() const {
    ItemPaint p = paint();
    int count = paintCount();
    if (isEmpty() || count == 0 ||
        (p.pattern == 0 && p.color1 == 0 && (count < 2 || p.color2 == 0) && (count < 3 || p.color3 == 0)))
        return "";
    std::string parts[3] = {p.pattern == 0 ? paintinfo::colorName(p.color1) : "Pattern " + std::to_string(p.pattern),
                            paintinfo::colorName(p.color2), paintinfo::colorName(p.color3)};
    std::string out;
    for (int i = 0; i < count; i++) {
        if (i) out += " / ";
        out += parts[i];
    }
    return out;
}

// ---------------------------------------------------------------- villager
bool Villager::isEmpty() const {
    for (int i = 1; i <= 16; i++)
        if (d_[i] != 0) return false;
    return true;
}

std::string Villager::metDate() const {
    static const char* const months[] = {"January", "February", "March",     "April",   "May",      "June",
                                         "July",    "August",   "September", "October", "November", "December"};
    const uint8_t* p = d_ + 0x16A;  // year, month, day, hour, minute, second
    int year = rd16(p), month = rd16(p + 2), day = rd16(p + 4);
    if (year < 2020 || year >= 2100 || month < 1 || month > 12 || day < 1 || day > 31) return "";
    return std::to_string(day) + " " + months[month - 1] + " " + std::to_string(year);
}

int Villager::metAfterMinutes() const {
    uint32_t bits = rd32(d_ + 0x1B);
    float seconds;
    memcpy(&seconds, &bits, 4);
    return seconds > 0 && seconds < 3.6e7f ? (int)(seconds / 60) : -1;
}

// ---------------------------------------------------------------- flags
bool FunctionFlags::get(int index) const {
    if (index < 1 || index >= Count) throw SaveError("Flag index out of range.");
    return (raw_[index >> 3] & (1 << (index & 7))) != 0;
}
void FunctionFlags::set(int index, bool value) {
    if (index < 1 || index >= Count) throw SaveError("Flag index out of range.");
    uint8_t mask = (uint8_t)(1 << (index & 7));
    uint8_t& b = raw_[index >> 3];
    b = value ? (uint8_t)(b | mask) : (uint8_t)(b & ~mask);
}

static const std::map<int, const char*>& flagNames() {
    static const std::map<int, const char*> names = {
        {3, "Workbench unlocked"},
        {7, "Poké Center PC unlocked"},
        {18, "Wake at home on load"},
        {27, "PC challenges unlocked"},
        {28, "PC Link Play unlocked"},
        {30, "PC shop unlocked"},
        {63, "Inventory upgrade 1"},
        {64, "Inventory upgrade 2"},
        {65, "Inventory upgrade 3"},
        {66, "Inventory upgrade 4"},
        {76, "Pause menu unlocked"},
        {77, "Patterns unlocked (requires 79)"},
        {78, "Multiple paint areas unlocked (requires 79)"},
        {79, "Painting unlocked"},
        {82, "Jump unlocked"},
        {102, "PP upgrade 1"},
        {103, "PP upgrade 2"},
        {104, "PP upgrade 3"},
        {105, "PP upgrade 4"},
        {107, "Secondary bar unlocked"},
        {108, "PC stamps unlocked"},
        {114, "PC appraisal unlocked"},
        {133, "PC environment level unlocked"},
        {135, "Workbench Craft option"},
        {161, "Drone camera (3.0.0)"},
        {179, "Item search (3.0.0)"},
    };
    return names;
}

bool FunctionFlags::isKnown(int index) {
    switch (index) {
        case 54: case 56: case 57: case 71: case 72: case 73: case 74: case 125: case 148: case 153:
            return true;
        default:
            return flagNames().count(index) != 0;
    }
}

static std::string skillName(int i) {
    auto& s = game::strings().skills;
    return (i >= 0 && (size_t)i < s.size() && !s[i].empty()) ? s[i] : "Move " + std::to_string(i);
}

std::string FunctionFlags::name(int index) {
    switch (index) {
        case 54: return "Liquid absorption";
        case 56: return skillName(10) + " unlocked";
        case 57: return skillName(11) + " unlocked";
        case 71: return skillName(1) + " food boost";
        case 72: return skillName(5) + " food boost";
        case 73: return skillName(3) + " food boost";
        case 74: return skillName(4) + " food boost";
        case 125: return skillName(4) + " extra food effect";
        case 148: return "Dive unlocked";
        case 153: return skillName(10) + " food boost";
        default: {
            auto it = flagNames().find(index);
            return it != flagNames().end() ? it->second : "function_" + std::to_string(index);
        }
    }
}

// ---------------------------------------------------------------- abilities
bool Reaction::isPublic(int index) {
    auto& names = game::english().reactions;
    return index >= 1 && index <= 130 && (size_t)index < names.size() && !names[index].empty();
}

PlayerAbilities::PlayerAbilities(uint8_t* raw, uint8_t* functionFlags, int reactionCount)
    : raw_(raw), ff_(functionFlags), reactionCount_(reactionCount) {}

bool PlayerAbilities::rockSmashFoodUnlocked() const { return (ff_[9] & 4) != 0 && (ff_[15] & 32) != 0; }

void PlayerAbilities::unlockRockSmashFood() {
    if (!skill(4).learned()) throw SaveError("Learn Rock Smash first.");
    // Food availability (74) and the extra effect (125) are separate flags.
    ff_[9] |= 4;
    ff_[15] |= 32;
}

bool PlayerAbilities::canUnlockFoodBoost(int index) const {
    return hasFoodBoost(index) && isSkillLearned(index) && (index != 10 || diveUnlocked());
}

bool PlayerAbilities::isFoodBoostUnlocked(int index) const {
    switch (index) {
        case 1: return (ff_[8] & 128) != 0;
        case 3: return (ff_[9] & 2) != 0;
        case 4: return rockSmashFoodUnlocked();
        case 5: return (ff_[9] & 1) != 0;
        case 10: return isSkillLearned(10) && diveUnlocked() && (ff_[19] & 2) != 0;
        default: return false;
    }
}

void PlayerAbilities::unlockFoodBoost(int index) {
    if (!hasFoodBoost(index)) throw SaveError("Choose a move with a food boost.");
    if (!isSkillLearned(index)) throw SaveError("Learn the move first.");
    if (index == 10 && !diveUnlocked()) throw SaveError("Unlock Dive first.");
    switch (index) {
        case 1: ff_[8] |= 128; break;
        case 3: ff_[9] |= 2; break;
        case 4: unlockRockSmashFood(); break;
        case 5: ff_[9] |= 1; break;
        case 10: ff_[19] |= 2; break;
    }
}

void PlayerAbilities::unlockDive() {
    if (!isSkillLearned(10)) throw SaveError("Learn Surf first.");
    ff_[18] |= 16;
}

void PlayerAbilities::unlockLiquidAbsorption() {
    if (!skill(3).learned()) throw SaveError("Learn Water Gun first.");
    ff_[6] |= 64;
}

bool PlayerAbilities::isSkillLearned(int index) const {
    if (!Skill::isPublic(index) || !skill(index).learned()) return false;
    if (index == 10) return (ff_[7] & 1) != 0;
    if (index == 11) return (ff_[7] & 2) != 0;
    return true;
}

void PlayerAbilities::learnSkill(int index) {
    if (!Skill::isPublic(index)) throw SaveError("Choose a move from the list.");
    // Surf and Glide also need their separate permission flags.
    if (index == 10) ff_[7] |= 1;
    else if (index == 11) ff_[7] |= 2;
    if (skill(index).learned()) return;
    skill(index).learn();
    if (Skill::canUseWheel(index)) {
        uint8_t* wheel = skillWheel();
        bool present = false;
        for (int i = 0; i < SkillWheelCount; i++)
            if (wheel[i] == index) present = true;
        if (!present) {
            for (int i = 0; i < SkillWheelCount; i++)
                if (wheel[i] == 0) {
                    setSkillSlot(i, (uint8_t)index);
                    break;
                }
        }
    }
}

void PlayerAbilities::learnReaction(int index) {
    if (!Reaction::isPublic(index)) throw SaveError("Choose a reaction from the list.");
    if (reactionCount_ < 255 && game::newIn300("reaction", index))
        throw SaveError("This reaction needs a save from game 3.0.0.");
    if (reaction(index).learned()) return;
    reaction(index).learn();
    int empty = -1;
    for (int i = 0; i < ReactionWheelCount; i++) {
        int id = reactionSlot(i);
        if (id == index) return;
        if (id == 0 && empty < 0) empty = i;
    }
    if (empty >= 0) setReactionSlot(empty, (uint8_t)index);
}

void PlayerAbilities::lockFoodBoost(int index) {
    switch (index) {
        case 1: ff_[8] &= (uint8_t)~128; break;
        case 3: ff_[9] &= (uint8_t)~2; break;
        case 4:
            ff_[9] &= (uint8_t)~4;
            ff_[15] &= (uint8_t)~32;
            break;
        case 5: ff_[9] &= (uint8_t)~1; break;
        case 10: ff_[19] &= (uint8_t)~2; break;
        default: throw SaveError("Choose a move with a food boost.");
    }
}

void PlayerAbilities::lockDive() {
    ff_[18] &= (uint8_t)~16;
    lockFoodBoost(10);
}

void PlayerAbilities::forgetSkill(int index) {
    if (!Skill::isPublic(index)) throw SaveError("Choose a move from the list.");
    skill(index).forget();
    if (index == 10) {
        ff_[7] &= (uint8_t)~1;
        lockDive();
    } else if (index == 11) {
        ff_[7] &= (uint8_t)~2;
    }
    if (index == 3) lockLiquidAbsorption();
    if (hasFoodBoost(index)) lockFoodBoost(index);
    for (int i = 0; i < SkillWheelCount; i++)
        if (skillWheel()[i] == index) skillWheel()[i] = 0;
}

void PlayerAbilities::forgetReaction(int index) {
    if (!Reaction::isPublic(index) || index >= reactionCount_) throw SaveError("Choose a reaction from the list.");
    reaction(index).forget();
    for (int i = 0; i < ReactionWheelCount; i++)
        if (reactionSlot(i) == index) setReactionSlot(i, 0);
}

uint8_t PlayerAbilities::skillSlot(int slot) const {
    if (slot < 0 || slot >= SkillWheelCount) throw SaveError("Wheel slot out of range.");
    return skillWheel()[slot];
}

uint8_t PlayerAbilities::reactionSlot(int slot) const {
    if (slot < 0 || slot >= ReactionWheelCount) throw SaveError("Wheel slot out of range.");
    return reactionWheel()[slot * 2];
}

void PlayerAbilities::setSkillSlot(int slot, uint8_t index) {
    uint8_t previous = skillSlot(slot);
    if (previous == index) return;
    if (index != 0 && (!Skill::canUseWheel(index) || !skill(index).learned()))
        throw SaveError("Choose a learned wheel move or leave the slot empty.");
    uint8_t* wheel = skillWheel();
    if (index != 0) {
        for (int i = 0; i < SkillWheelCount; i++)
            if (wheel[i] == index) {
                wheel[i] = previous;
                break;
            }
    }
    wheel[slot] = index;
}

void PlayerAbilities::setReactionSlot(int slot, uint8_t index) {
    uint8_t previous = reactionSlot(slot);
    if (previous == index) return;
    if (index != 0 && (!Reaction::isPublic(index) || !reaction(index).learned()))
        throw SaveError("Choose a learned reaction or leave the slot empty.");
    uint8_t* data = reactionWheel();
    if (index != 0) {
        for (int i = 0; i < ReactionWheelCount; i++) {
            if (i == slot || reactionSlot(i) != index) continue;
            // Move both saved bytes with the reaction when swapping slots.
            std::swap(data[slot * 2], data[i * 2]);
            std::swap(data[slot * 2 + 1], data[i * 2 + 1]);
            return;
        }
    }
    data[slot * 2] = index;
    data[slot * 2 + 1] = 0;
}

// ---------------------------------------------------------------- save file
std::vector<uint8_t> zlibCompress(const uint8_t* data, size_t size, int level) {
    uLongf bound = compressBound((uLong)size);
    std::vector<uint8_t> out(bound);
    if (compress2(out.data(), &bound, data, (uLong)size, level) != Z_OK) throw SaveError("Compression failed.");
    out.resize(bound);
    return out;
}

SaveFile SaveFile::read(const std::vector<uint8_t>& data) {
    if (data.size() < 0x130 || rd32(data.data()) != Magic) throw SaveError("This is not a supported common save file.");
    uint32_t version = rd32(&data[4]);
    const SaveLayout* layout = SaveLayout::get(version);
    if (!layout) {
        char buf[96];
        snprintf(buf, sizeof buf, "This save version (0x%08X) is not supported yet.", (unsigned)version);
        throw SaveError(buf);
    }
    if (rd32(&data[8]) != 0x40001) throw SaveError("This save version is not supported.");
    int32_t length = (int32_t)rd32(&data[0x10]);
    if (length <= SaveLayout::HeaderSize || (size_t)length > data.size())
        throw SaveError("The compressed save length is invalid.");

    SaveFile s;
    s.layout_ = layout;
    s.data_.assign((size_t)layout->dataSize, 0);

    z_stream zs{};
    if (inflateInit(&zs) != Z_OK) throw SaveError("Decompression failed.");
    zs.next_in = const_cast<Bytef*>(&data[SaveLayout::HeaderSize]);
    zs.avail_in = (uInt)(length - SaveLayout::HeaderSize);
    zs.next_out = s.data_.data();
    zs.avail_out = (uInt)s.data_.size();
    int rc = inflate(&zs, Z_FINISH);
    size_t produced = zs.total_out;
    inflateEnd(&zs);
    // Must fill exactly DataSize bytes and end there.
    if (rc != Z_STREAM_END || produced != s.data_.size())
        throw SaveError("The common save layout is not supported.");

    s.original_ = data;
    s.originalData_ = s.data_;
    (void)s.playerName();  // validates termination
    return s;
}

std::vector<uint8_t> SaveFile::write() const {
    if (!isEdited()) return original_;
    auto compressed = zlibCompress(data_.data(), data_.size(), 9);
    size_t length = SaveLayout::HeaderSize + compressed.size();
    if (length > 0x7FFFFFFF) throw SaveError("Save is too large.");
    // Keep the original file capacity when compression shrinks. The header records the active length.
    std::vector<uint8_t> result(std::max(length, original_.size()), 0);
    std::copy(original_.begin(), original_.begin() + SaveLayout::HeaderSize, result.begin());
    std::copy(compressed.begin(), compressed.end(), result.begin() + SaveLayout::HeaderSize);
    wr32(&result[0x10], (uint32_t)length);
    return result;
}

SaveFile SaveFile::asOpened() const {
    SaveFile s = *this;
    s.data_ = s.originalData_;
    return s;
}

Item SaveFile::item(int slot) {
    if (slot < 0 || slot >= SaveLayout::InventoryCount) throw SaveError("Slot out of range.");
    uint8_t* obtained = nullptr;
    int len = 0;
    if (layout_->obtainedItemsOffset != 0) {
        obtained = data_.data() + layout_->obtainedItemsOffset;
        len = layout_->obtainedItemsCount;
    }
    return Item(data_.data() + layout_->inventoryOffset + slot * Item::SIZE, layout_->hasExtendedData(), obtained, len);
}

Villager SaveFile::villager(int i) {
    return Villager(i, data_.data() + i * Villager::SIZE, data_.data() + layout_->villagerHomeOffset + i * VillagerHome::SIZE);
}

PlayerAbilities SaveFile::abilities() {
    return PlayerAbilities(data_.data() + layout_->playerAbilitiesOffset, data_.data() + layout_->functionFlagsOffset,
                           layout_->reactionCount);
}

FunctionFlags SaveFile::flags() { return FunctionFlags(data_.data() + layout_->functionFlagsOffset); }

Catalogue SaveFile::catalogue() {
    return Catalogue(data_.data(), *layout_);
}

int SaveFile::lifeCoins() const { return lifeCoinsEditable() ? (int32_t)rd32(&data_[layout_->lifeCoinsOffset]) : 0; }

void SaveFile::setLifeCoins(int value) {
    if (!lifeCoinsEditable()) throw SaveError("Life Coin editing is not available for this save version.");
    if (value < 0) throw SaveError("Life Coins can't be negative.");
    if (value > SaveLayout::LifeCoinsMax) throw SaveError("Life Coins can't be above 999,999.");
    wr32(&data_[layout_->lifeCoinsOffset], (uint32_t)value);
}

int SaveFile::nameOffset() const {
    for (int i = 0; i < SaveLayout::PlayerNameCount; i++) {
        int off = layout_->playerNameOffset + i * SaveLayout::PlayerNameSize;
        if (data_[off] != 0) return off;
    }
    return layout_->playerNameOffset;
}

// Minimal strict UTF-8 validation (mirrors the throwing decoder in PokoHex).
static bool validUtf8(const uint8_t* s, size_t n) {
    size_t i = 0;
    while (i < n) {
        uint8_t c = s[i];
        int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!len || i + len > n) return false;
        for (int k = 1; k < len; k++)
            if ((s[i + k] & 0xC0) != 0x80) return false;
        i += len;
    }
    return true;
}

std::string SaveFile::readName(int offset) const {
    const uint8_t* p = &data_[offset];
    int end = -1;
    for (int i = 0; i < SaveLayout::PlayerNameSize; i++)
        if (p[i] == 0) {
            end = i;
            break;
        }
    if (end < 0) throw SaveError("The player name is not terminated.");
    if (!validUtf8(p, end)) throw SaveError("The player name is not valid text.");
    return std::string((const char*)p, end);
}

std::string SaveFile::playerName() const { return readName(nameOffset()); }

void SaveFile::setPlayerName(const std::string& value) {
    bool blank = true;
    for (unsigned char c : value) {
        if (c < 0x20 || c == 0x7F) throw SaveError("Enter a name without control characters.");
        if (c != ' ') blank = false;
    }
    if (blank) throw SaveError("Enter a name.");
    if (!validUtf8((const uint8_t*)value.data(), value.size())) throw SaveError("The name is not valid text.");
    if ((int)value.size() >= SaveLayout::PlayerNameSize)
        throw SaveError("The name must fit in " + std::to_string(SaveLayout::PlayerNameSize - 1) + " UTF-8 bytes.");
    std::string old = playerName();
    for (int i = 0; i < SaveLayout::PlayerNameCount; i++) {
        int off = layout_->playerNameOffset + i * SaveLayout::PlayerNameSize;
        if (readName(off) != old) continue;
        memset(&data_[off], 0, SaveLayout::PlayerNameSize);
        memcpy(&data_[off], value.data(), value.size());
    }
}

}  // namespace poko
