// Upgrades by name, bag tools and undo, on top of the save model.
#pragma once
#include <string>
#include <vector>

#include "save.h"

namespace poko {

namespace upgradeinfo {
enum class Group { Bag, PP, Ability, PC };
struct Upgrade {
    const char* name;
    Group group;
    std::vector<int> flags;
    int needs;  // index of the upgrade it builds on, -1 for none
    bool only300;
};
const std::vector<Upgrade>& all();
std::vector<int> inGroup(Group group, const SaveLayout& layout);  // indexes into all(), in order
}  // namespace upgradeinfo

bool hasUpgrade(SaveFile& s, int index);
// Turning one on also turns on what it needs; turning one off also turns off what builds on it.
void setUpgrade(SaveFile& s, int index, bool on);
int upgradeLevel(SaveFile& s, upgradeinfo::Group group);  // for Bag and PP: steps owned in a row
void setUpgradeLevel(SaveFile& s, upgradeinfo::Group group, int level);

// The secondary bar can take part in a swap; sorting leaves it alone and closes the gaps in the bag.
void swapSlots(SaveFile& s, int a, int b);
void sortBag(SaveFile& s, bool byName);

// A bag as a small text file.
struct BagEntry {
    int slot;
    uint32_t raw;
    int count;
};
std::string exportBag(SaveFile& s, const std::string& note = "");  // the note is kept on a line of its own after "# "
int countBag(const std::string& text);  // number of items; throws SaveError if it is not a saved bag
// Replaces the bag and the secondary bar. Nothing changes if the text is damaged. Returns how many items were left out
// because this save's game version does not have them.
int importBag(SaveFile& s, const std::string& text);

// Undo and redo for everything that changes the save's data. Call record() after each action.
class EditHistory {
   public:
    static constexpr size_t MaxSteps = 200;
    void reset(const SaveFile& s);
    // False when nothing changed. Steps in a row with the same non-empty mergeKey become one.
    bool record(const SaveFile& s, const std::string& mergeKey = "");
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo(SaveFile& s);  // false if there was nothing to undo
    bool redo(SaveFile& s);

   private:
    struct Patch {
        size_t at;
        std::vector<uint8_t> before, after;
    };
    struct Step {
        std::string mergeKey;
        std::vector<Patch> patches;
    };
    std::vector<uint8_t> last_;
    std::vector<Step> undo_, redo_;
};

}  // namespace poko
