// Pokopia common save (G00/CMNDAT.BIN) model. Ported from PokoHex.Core (GPLv3).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "bytes.h"
#include "resources.h"

namespace poko {

struct SaveLayout {
    static constexpr int MainInventoryCount = 120;
    static constexpr int LifeCoinsMax = 999999;
    static constexpr int HeaderSize = 0x130;
    static constexpr int PlayerNameSize = 25;
    static constexpr int PlayerNameCount = 9;
    static constexpr int InventoryCount = 130;

    uint32_t version;
    int dataSize;
    int playerNameOffset;
    int inventoryOffset;
    int villagerCount = 0;
    int villagerHomeOffset = 0;
    int playerAbilitiesOffset = 0;
    int functionFlagsOffset = 0;
    int lifeCoinsOffset = 0;
    int photoHistoryOffset = 0;
    const char* label;
    // Catalogue and Collection offsets (0 = not available on this version).
    int pokedexOffset = 0;
    int habitatOffset = 0;
    int recipeOffset = 0;
    int cookingOffset = 0;
    int obtainedItemsOffset = 0;
    // Size of the learned-reactions table that sits between the move wheel and the reaction wheel.
    int reactionCount = 128;
    // Size of the "obtained items" table, one byte per item ID.
    int obtainedItemsCount = 4600;
    int recordOffset = 0;    // Human Records, 1 byte each
    int artifactOffset = 0;  // Ancient Artifacts, 1 byte each
    // Quest states, 2 bytes each. Bubbly Basin (801-1000) and Dazzling Decorations (1001-1200) have their own blocks.
    int questOffset = 0, questDlc1Offset = 0, questDlc2Offset = 0;
    int questCount = 0;
    int accessoryOffset = 0;  // what residents wear (3.0.0)

    // 1.0.4 saves predate paint and the extended data; later versions have both.
    bool hasExtendedData() const { return pokedexOffset != 0; }
    bool is300() const { return version >= 0x02000258; }
    // False for something that only exists from game 3.0.0 on when this save is older.
    bool knows(const char* kind, int id) const { return is300() || !game::newIn300(kind, id); }

    static const SaveLayout* get(uint32_t version);  // nullptr if unsupported
    static const SaveLayout Version70;
    static const SaveLayout Version381;
    static const SaveLayout Version600;
};

struct ItemPaint {
    uint16_t color1 = 0, color2 = 0, color3 = 0, pattern = 0;
    bool operator==(const ItemPaint& o) const {
        return color1 == o.color1 && color2 == o.color2 && color3 == o.color3 && pattern == o.pattern;
    }
    bool operator!=(const ItemPaint& o) const { return !(*this == o); }
};

namespace paintinfo {
constexpr int ColorCount = 18;
constexpr int PatternCount = 100;
int colorCount(uint16_t item);
bool allowsPattern(uint16_t item);
const char* colorName(int color);
}  // namespace paintinfo

class Item {
   public:
    static constexpr int SIZE = 5;
    static constexpr uint32_t ItemIdMask = 0x1FFF;
    static constexpr int MaxCount = 255;

    Item() = default;
    Item(uint8_t* raw, bool paintEditable, uint8_t* obtained, int obtainedLen)
        : raw_(raw), obtained_(obtained), obtainedLen_(obtainedLen), paintEditable_(paintEditable) {}

    uint32_t rawValue() const { return rd32(raw_); }
    void setRawValue(uint32_t v);
    uint16_t itemId() const { return (uint16_t)(rawValue() & ItemIdMask); }
    void setItemId(uint16_t id);
    uint8_t count() const { return raw_[4]; }
    void setCount(uint8_t c) { raw_[4] = c; }
    bool isEmpty() const { return itemId() == 0; }
    bool paintEditable() const { return paintEditable_; }
    int paintCount() const { return paintEditable_ ? paintinfo::colorCount(itemId()) : 0; }
    bool allowsPattern() const { return paintEditable_ && paintinfo::allowsPattern(itemId()); }
    ItemPaint paint() const;
    void setPaint(const ItemPaint& p);  // throws SaveError
    void set(uint16_t itemId, int count);  // throws SaveError
    std::string paintDescription() const;

   private:
    uint8_t* raw_ = nullptr;
    uint8_t* obtained_ = nullptr;
    int obtainedLen_ = 0;
    bool paintEditable_ = true;
};

struct VillagerHome {
    const uint8_t* d;
    static constexpr int SIZE = 21;
    uint8_t type() const { return d[0]; }
    uint16_t uniqueId() const { return rd16(d + 1); }
    uint8_t stageId() const { return d[3]; }
    int16_t blockX() const { return rd16s(d + 6); }
    int16_t blockY() const { return rd16s(d + 8); }
    int16_t blockZ() const { return rd16s(d + 10); }
};

class Villager {
   public:
    static constexpr int SIZE = 374;
    static constexpr int FriendshipTierMaximum = 170;
    Villager(int index, uint8_t* raw, const uint8_t* home) : index_(index), d_(raw), home_{home} {}
    int index() const { return index_; }
    const VillagerHome& home() const { return home_; }
    bool isEmpty() const;
    uint16_t friendship() const { return rd16(d_ + 0x11); }
    void setFriendship(uint16_t v) { wr16(d_ + 0x11, v); }
    uint16_t thankPoints() const { return rd16(d_ + 0x13); }
    void setThankPoints(uint16_t v) { wr16(d_ + 0x13, v); }
    uint8_t receivedPresentLevel() const { return d_[0x15]; }
    void setReceivedPresentLevel(uint8_t v) { d_[0x15] = v; }
    bool waitingForPresent() const { return d_[0x16] != 0; }
    bool nameConversationFinished() const { return d_[0xC4] != 0; }
    void setNameConversationFinished(bool v) { d_[0xC4] = v ? 1 : 0; }
    std::string metDate() const;  // "14 November 2026", "" when the save has none (there from the start)
    int metAfterMinutes() const;  // play time when they joined, -1 when unknown

   private:
    int index_;
    uint8_t* d_;
    VillagerHome home_;
};

class FunctionFlags {
   public:
    static constexpr int Count = 250;
    static constexpr int SIZE = 32;
    explicit FunctionFlags(uint8_t* raw) : raw_(raw) {}
    bool get(int index) const;
    void set(int index, bool value);
    static bool isKnown(int index);
    static std::string name(int index);

   private:
    uint8_t* raw_;
};

struct Skill {
    static constexpr int SIZE = 8;
    uint8_t* raw;
    uint32_t uses() const { return rd32(raw); }
    bool learned() const { return (raw[4] & 1) != 0; }
    void learn() { raw[4] |= 1; }
    void forget() { raw[4] &= 0xFE; }
    static bool isPublic(int i) { return (i >= 1 && i <= 6) || (i >= 10 && i <= 13); }
    static bool canUseWheel(int i) { return (i >= 1 && i <= 6) || i == 12 || i == 13; }
};

struct Reaction {
    uint8_t* raw;
    bool learned() const { return (raw[0] & 1) != 0; }
    void learn() { raw[0] |= 1; }
    void forget() { raw[0] &= 0xFE; }
    static bool isPublic(int index);
};

class PlayerAbilities {
   public:
    static constexpr int SkillCount = 64;
    static constexpr int SkillWheelCount = 8;
    static constexpr int ReactionWheelCount = 24;

    // reactionCount: size of the learned-reactions table (128 on 2.0.1, 255 on 3.0.0).
    PlayerAbilities(uint8_t* raw, uint8_t* functionFlags, int reactionCount = 128);
    Skill skill(int i) const { return Skill{raw_ + i * Skill::SIZE}; }
    Reaction reaction(int i) const { return Reaction{raw_ + SkillCount * Skill::SIZE + SkillWheelCount + i}; }

    bool rockSmashFoodUnlocked() const;
    void unlockRockSmashFood();
    static bool hasFoodBoost(int index) { return index == 1 || index == 3 || index == 4 || index == 5 || index == 10; }
    bool canUnlockFoodBoost(int index) const;
    bool isFoodBoostUnlocked(int index) const;
    void unlockFoodBoost(int index);
    bool diveUnlocked() const { return (ff_[18] & 16) != 0; }
    void unlockDive();
    bool liquidAbsorptionUnlocked() const { return (ff_[6] & 64) != 0; }
    void unlockLiquidAbsorption();
    void lockFoodBoost(int index);
    void lockDive();  // also Surf's food boost, which needs it
    void lockLiquidAbsorption() { ff_[6] &= (uint8_t)~64; }
    bool isSkillLearned(int index) const;
    void learnSkill(int index);
    void learnReaction(int index);
    void forgetSkill(int index);  // also off the wheel, with its food boost and other extras
    void forgetReaction(int index);
    uint8_t skillSlot(int slot) const;
    uint8_t reactionSlot(int slot) const;
    void setSkillSlot(int slot, uint8_t index);
    void setReactionSlot(int slot, uint8_t index);

   private:
    uint8_t* raw_;
    uint8_t* ff_;
    int reactionCount_;
    uint8_t* skillWheel() const { return raw_ + SkillCount * Skill::SIZE; }
    uint8_t* reactionWheel() const { return raw_ + SkillCount * Skill::SIZE + SkillWheelCount + reactionCount_; }
};

enum class CatalogueType {
    Pokedex, Habitats, Crafting, Cooking,
    Outfits, Hairstyles, Records, Artifacts, HighlightReel, PhotoFrames, PhotoFilters
};
constexpr int kCatalogueTypeCount = 11;

namespace catalogueinfo {
bool isPublic(CatalogueType type, int index, const SaveLayout& layout);
// Every entry a save of this layout can have. Cached.
const std::vector<Entry>& entries(CatalogueType type, const SaveLayout& layout);
std::string name(CatalogueType type, int index);
uint16_t item(CatalogueType type, int index);
int resident(int index);
std::vector<int> cookingVariants(int item, const SaveLayout& layout);
const char* title(CatalogueType type);
const char* status(CatalogueType type, int state);
const char* action(CatalogueType type, bool all);
void invalidate();  // call after language change
}  // namespace catalogueinfo

class Catalogue {
   public:
    static constexpr int PokedexCount = 1024;
    static constexpr int HabitatCount = 512;
    static constexpr int HabitatSize = 12;
    static constexpr int RecipeCount = 1500;
    static constexpr int RecipeSize = 6;
    static constexpr int CookingCount = 101;
    static constexpr int RecordCount = 300;
    static constexpr int PhotoOpCount = 128, PhotoFrameCount = 64;
    Catalogue(uint8_t* data, const SaveLayout& layout);
    const std::vector<Entry>& entries(CatalogueType type) const { return catalogueinfo::entries(type, L_); }
    int count(CatalogueType type) const;                // entries in state 2
    int state(CatalogueType type, int index) const;  // 0 none, 1 partial, 2 full
    bool canUnlock(CatalogueType type, int index, bool partial = false) const;
    void unlock(CatalogueType type, int index, bool partial = false);
    int unlockAll(CatalogueType type);  // returns number changed
    // Only the lists where taking an entry back is known to be a plain reset.
    static bool canLock(CatalogueType type) {
        return type == CatalogueType::Pokedex || type == CatalogueType::Habitats || type == CatalogueType::Outfits ||
               type == CatalogueType::Hairstyles;
    }
    void lock(CatalogueType type, int index);

   private:
    void unlockIds(CatalogueType type, const std::vector<int>& ids, bool partial);
    // Habitat pages show "?" for a Pokemon until its bit is set. The game sets it for registered Pokemon when the
    // habitat is discovered; do the same after unlocking either side.
    void revealHabitatPokemon(CatalogueType changed, const std::vector<int>& ids);
    uint8_t* flagByte(CatalogueType type, int index) const;  // the plain one-byte-per-entry tables
    // One record per creature right before the habitat table: two equal bitmaps of habitat numbers and a flag.
    static constexpr int CreatureCount = 1024, HintSize = 0x81, HintBitmapSize = 64;
    uint8_t* hint(int creature, int habitat) const { return hab_ - (CreatureCount - creature) * HintSize + (habitat >> 3); }
    const SaveLayout& L_;
    uint8_t *d_, *dex_, *hab_, *rec_, *cook_;
};

enum class QuestState : uint8_t { NotStarted = 1, Unlocked = 2, InProgress = 3, Done = 4 };

struct QuestEffect {
    char kind;  // 'f' flag on, 'u' flag off, 'm' learn move, 'r' learn recipe
    int value;
};

struct QuestInfo {
    int id;
    std::string title;        // empty when nobody knows it
    bool titleFromPlayer;     // mapped by a player, not from the game files
    std::vector<QuestEffect> start, done;
    int startOther, doneOther;  // steps only the game itself can carry out
};

namespace questinfo {
const std::vector<QuestInfo>& all();
const QuestInfo* find(int id);
constexpr int AreaCount = 7;
int area(int id);  // 0-6
std::string areaName(int area);
std::string title(int id);  // "Quest 12" when it has none
const char* stateName(int state);
std::string describe(const QuestEffect& e);
}  // namespace questinfo

// Things residents can wear (3.0.0).
namespace accessoryinfo {
struct Slot {
    int slot;
    int part;
};
std::vector<Slot> slots(int resident);
std::vector<int> choices(int part);  // accessory numbers that fit
int item(int accessory);             // item ID, 0 if unknown
std::string partName(int part);
}  // namespace accessoryinfo

// The common save file: zlib-compressed body after a 0x130-byte header.
class SaveFile {
   public:
    static constexpr uint32_t Magic = 0x31227687;
    static SaveFile read(const std::vector<uint8_t>& file);  // throws SaveError
    std::vector<uint8_t> write() const;                      // throws SaveError

    const SaveLayout& layout() const { return *layout_; }
    std::vector<uint8_t>& data() { return data_; }
    const std::vector<uint8_t>& data() const { return data_; }
    bool isEdited() const { return data_ != originalData_; }
    void revert() { data_ = originalData_; }
    SaveFile asOpened() const;  // the same save without the edits

    Item item(int slot);
    int inventoryCount() const { return SaveLayout::InventoryCount; }
    int villagerCount() const { return layout_->villagerCount; }
    Villager villager(int i);
    bool hasAbilities() const { return layout_->playerAbilitiesOffset != 0; }
    PlayerAbilities abilities();
    bool hasFlags() const { return layout_->functionFlagsOffset != 0; }
    FunctionFlags flags();
    bool hasCatalogue() const { return layout_->pokedexOffset != 0; }
    Catalogue catalogue();

    bool lifeCoinsEditable() const { return layout_->lifeCoinsOffset != 0; }
    int lifeCoins() const;
    void setLifeCoins(int value);

    bool hasQuests() const { return layout_->questOffset != 0; }
    std::vector<int> questIds() const;
    int questState(int id) const;
    void setQuestState(int id, QuestState state);  // only the state
    // Also carries out the flags, moves and recipes of the quest. Return how many steps are left to the game.
    int startQuest(int id);
    int completeQuest(int id);

    bool hasAccessories() const { return layout_->accessoryOffset != 0; }
    static constexpr int AccessorySlots = 8, AccessorySize = 24;
    int accessory(int resident, int slot) const;  // 0 = nothing
    void setAccessory(int resident, int slot, int accessory);

    std::string playerName() const;
    void setPlayerName(const std::string& name);

   private:
    SaveFile() = default;
    int nameOffset() const;
    std::string readName(int offset) const;
    int questOffset(int id) const;
    int applyQuestEffects(const std::vector<QuestEffect>& effects);
    std::vector<uint8_t> original_;
    std::vector<uint8_t> originalData_;
    std::vector<uint8_t> data_;
    const SaveLayout* layout_ = nullptr;
};

// Readable list of what differs between two states of the same save.
std::vector<std::string> describeChanges(SaveFile& before, SaveFile& after);

// zlib helpers (exposed for tests)
std::vector<uint8_t> zlibCompress(const uint8_t* data, size_t size, int level);

}  // namespace poko
