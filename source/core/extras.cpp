// Upgrades by name, taking unlocks back, bag tools and undo. Upgrade flags and the rules for forgetting moves and locking
// entries follow Pokopia-Editor by cycalo (https://github.com/cycalo/Pokopia-Editor, GPLv3).
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>

#include "extras.h"

namespace poko {

// ---------------------------------------------------------------- upgrades
namespace upgradeinfo {
const std::vector<Upgrade>& all() {
    static const std::vector<Upgrade> list = {
        {"Bag upgrade 1", Group::Bag, {63}, -1, false},
        {"Bag upgrade 2", Group::Bag, {64}, 0, false},
        {"Bag upgrade 3", Group::Bag, {65}, 1, false},
        {"Bag upgrade 4", Group::Bag, {66}, 2, false},
        {"PP upgrade 1", Group::PP, {102}, -1, false},
        {"PP upgrade 2", Group::PP, {103}, 4, false},
        {"PP upgrade 3", Group::PP, {104}, 5, false},
        {"PP upgrade 4", Group::PP, {105}, 6, false},
        {"Jump", Group::Ability, {82}, -1, false},
        {"Painting", Group::Ability, {79}, -1, false},
        {"Paint patterns", Group::Ability, {77}, 9, false},
        {"Multiple paint areas", Group::Ability, {78}, 9, false},
        {"Workbench", Group::Ability, {3, 135}, -1, false},
        {"Drone camera", Group::Ability, {161}, -1, true},
        {"Item search", Group::Ability, {179}, -1, true},
        {"PC", Group::PC, {7}, -1, false},
        {"Shop", Group::PC, {30}, 15, false},
        {"Challenges", Group::PC, {27}, 15, false},
        {"Stamps", Group::PC, {108}, 15, false},
        {"Appraisal", Group::PC, {114}, 15, false},
        {"Environment level", Group::PC, {133}, 15, false},
        {"Link Play", Group::PC, {28}, 15, false},
    };
    return list;
}

std::vector<int> inGroup(Group group, const SaveLayout& layout) {
    std::vector<int> out;
    auto& list = all();
    for (size_t i = 0; i < list.size(); i++)
        if (list[i].group == group && (layout.is300() || !list[i].only300)) out.push_back((int)i);
    return out;
}
}  // namespace upgradeinfo

static const upgradeinfo::Upgrade& upgradeAt(const SaveFile& s, int index) {
    auto& list = upgradeinfo::all();
    if (!s.hasFlags() || index < 0 || (size_t)index >= list.size()) throw SaveError("Choose an upgrade from the list.");
    if (list[index].only300 && !s.layout().is300()) throw SaveError("This upgrade needs a save from game 3.0.0.");
    return list[index];
}

bool hasUpgrade(SaveFile& s, int index) {
    auto flags = s.flags();
    for (int f : upgradeAt(s, index).flags)
        if (!flags.get(f)) return false;
    return true;
}

void setUpgrade(SaveFile& s, int index, bool on) {
    auto& u = upgradeAt(s, index);
    auto& list = upgradeinfo::all();
    if (on && u.needs >= 0) setUpgrade(s, u.needs, true);
    if (!on)
        for (size_t i = 0; i < list.size(); i++)
            if (list[i].needs == index && hasUpgrade(s, (int)i)) setUpgrade(s, (int)i, false);
    auto flags = s.flags();
    for (int f : u.flags) flags.set(f, on);
}

int upgradeLevel(SaveFile& s, upgradeinfo::Group group) {
    int level = 0;
    for (int i : upgradeinfo::inGroup(group, s.layout())) {
        if (!hasUpgrade(s, i)) break;
        level++;
    }
    return level;
}

void setUpgradeLevel(SaveFile& s, upgradeinfo::Group group, int level) {
    auto steps = upgradeinfo::inGroup(group, s.layout());
    if (level < 0 || level > (int)steps.size()) throw SaveError("Choose a level from the list.");
    // Every step is written, so a save with a gap in it ends up in order.
    auto flags = s.flags();
    for (size_t i = 0; i < steps.size(); i++)
        for (int f : upgradeinfo::all()[steps[i]].flags) flags.set(f, (int)i < level);
}

// ---------------------------------------------------------------- bag tools
void swapSlots(SaveFile& s, int a, int b) {
    (void)s.item(a), (void)s.item(b);  // range check
    uint8_t* bag = s.data().data() + s.layout().inventoryOffset;
    if (a != b) std::swap_ranges(bag + a * Item::SIZE, bag + (a + 1) * Item::SIZE, bag + b * Item::SIZE);
}

static std::string sortKey(int item) {
    auto& names = game::strings().items;
    std::string n = (size_t)item < names.size() ? names[item] : "";
    for (auto& c : n)
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return n;
}

void sortBag(SaveFile& s, bool byName) {
    struct Slot {
        uint8_t raw[Item::SIZE];
        int id;
        std::string name;
    };
    std::vector<Slot> items;
    uint8_t* bag = s.data().data() + s.layout().inventoryOffset;
    for (int i = 0; i < SaveLayout::MainInventoryCount; i++) {
        int id = s.item(i).itemId();
        if (id == 0) continue;
        Slot x{{0}, id, byName ? sortKey(id) : ""};
        memcpy(x.raw, bag + i * Item::SIZE, Item::SIZE);
        items.push_back(x);
    }
    std::stable_sort(items.begin(), items.end(),
                     [](const Slot& x, const Slot& y) { return x.name != y.name ? x.name < y.name : x.id < y.id; });
    memset(bag, 0, SaveLayout::MainInventoryCount * Item::SIZE);
    for (size_t i = 0; i < items.size(); i++) memcpy(bag + i * Item::SIZE, items[i].raw, Item::SIZE);
}

static const char* const kBagHeader = "PoKoHeX bag 1";

std::string exportBag(SaveFile& s) {
    // slot, the item's 32 stored bits (ID, variant and paint) and count; the name is only there for people
    std::string out = std::string(kBagHeader) + "\n";
    auto& names = game::english().items;
    for (int i = 0; i < s.inventoryCount(); i++) {
        Item it = s.item(i);
        if (it.isEmpty()) continue;
        char b[48];
        snprintf(b, sizeof b, "%d %08X %d ", i, (unsigned)it.rawValue(), it.count());
        out += b + ((size_t)it.itemId() < names.size() ? names[it.itemId()] : "") + "\n";
    }
    return out;
}

static std::vector<BagEntry> parseBag(const std::string& text) {
    std::istringstream in(text);
    std::string line;
    auto next = [&] {
        if (!std::getline(in, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };
    if (!next() || line != kBagHeader) throw SaveError("This is not a saved bag.");
    std::vector<BagEntry> out;
    bool used[SaveLayout::InventoryCount] = {false};
    while (next()) {
        if (line.empty()) continue;
        int slot, count;
        unsigned raw;
        if (sscanf(line.c_str(), "%d %8x %d", &slot, &raw, &count) != 3 || slot < 0 || slot >= SaveLayout::InventoryCount ||
            used[slot] || (raw & Item::ItemIdMask) == 0 || count < 1 || count > Item::MaxCount)
            throw SaveError("This saved bag is damaged: " + line);
        used[slot] = true;
        out.push_back({slot, raw, count});
    }
    return out;
}

int countBag(const std::string& text) { return (int)parseBag(text).size(); }

int importBag(SaveFile& s, const std::string& text) {
    auto entries = parseBag(text);
    std::vector<BagEntry> fit;
    for (auto& e : entries) {
        int id = (int)(e.raw & Item::ItemIdMask);
        // Items from a newer game version would not exist for this save. One without a known name is kept: it was in a bag.
        if (id < s.layout().obtainedItemsCount && s.layout().knows("item", id)) fit.push_back(e);
    }
    for (int i = 0; i < s.inventoryCount(); i++) s.item(i).set(0, 0);
    for (auto& e : fit) {
        Item it = s.item(e.slot);
        it.setRawValue(it.paintEditable() ? e.raw : e.raw & Item::ItemIdMask);
        it.setCount((uint8_t)e.count);
    }
    return (int)(entries.size() - fit.size());
}

// ---------------------------------------------------------------- undo
void EditHistory::reset(const SaveFile& s) {
    last_ = s.data();
    undo_.clear();
    redo_.clear();
}

bool EditHistory::record(const SaveFile& s, const std::string& label, const std::string& mergeKey) {
    auto& now = s.data();
    if (now.size() != last_.size()) {
        reset(s);
        return false;
    }
    Step step{label, mergeKey, {}};
    constexpr size_t Block = 4096;
    for (size_t at = 0; at < now.size(); at += Block) {
        size_t n = std::min(Block, now.size() - at);
        if (memcmp(&now[at], &last_[at], n) == 0) continue;
        for (size_t i = at; i < at + n; i++) {
            if (now[i] == last_[i]) continue;
            size_t end = i + 1;
            while (end < at + n && now[end] != last_[end]) end++;
            step.patches.push_back({i, {last_.begin() + i, last_.begin() + end}, {now.begin() + i, now.begin() + end}});
            i = end;
        }
    }
    if (step.patches.empty()) return false;
    for (auto& p : step.patches) std::copy(p.after.begin(), p.after.end(), last_.begin() + p.at);
    // Holding a direction on one value is one step, not a hundred.
    if (!mergeKey.empty() && redo_.empty() && !undo_.empty() && undo_.back().mergeKey == mergeKey) {
        auto& all = undo_.back().patches;
        all.insert(all.end(), step.patches.begin(), step.patches.end());
        undo_.back().label = label;
    } else {
        undo_.push_back(std::move(step));
        if (undo_.size() > MaxSteps) undo_.erase(undo_.begin());
    }
    redo_.clear();
    return true;
}

std::string EditHistory::undo(SaveFile& s) {
    if (undo_.empty()) return "";
    Step step = std::move(undo_.back());
    undo_.pop_back();
    for (auto p = step.patches.rbegin(); p != step.patches.rend(); ++p) {
        std::copy(p->before.begin(), p->before.end(), s.data().begin() + p->at);
        std::copy(p->before.begin(), p->before.end(), last_.begin() + p->at);
    }
    step.mergeKey.clear();
    std::string label = step.label;
    redo_.push_back(std::move(step));
    return label;
}

std::string EditHistory::redo(SaveFile& s) {
    if (redo_.empty()) return "";
    Step step = std::move(redo_.back());
    redo_.pop_back();
    for (auto& p : step.patches) {
        std::copy(p.after.begin(), p.after.end(), s.data().begin() + p.at);
        std::copy(p.after.begin(), p.after.end(), last_.begin() + p.at);
    }
    std::string label = step.label;
    undo_.push_back(std::move(step));
    return label;
}

}  // namespace poko
