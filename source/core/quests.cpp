// Quest states and the accessories residents wear. The layout, tables and rules come from Pokopia-Editor by cycalo
// (https://github.com/cycalo/Pokopia-Editor, GPLv3); Withered Wasteland quest names were mapped by MrGrangerplays.
#include <algorithm>
#include <map>
#include <sstream>

#include "save.h"

namespace poko {

// ---------------------------------------------------------------- quest info
namespace questinfo {
static std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out(1);
    for (char c : s) {
        if (c == sep) out.emplace_back();
        else out.back().push_back(c);
    }
    return out;
}

static std::vector<QuestEffect> parseEffects(const std::string& s) {
    std::vector<QuestEffect> out;
    for (auto& e : split(s, ','))
        if (e.size() > 1) out.push_back({e[0], std::stoi(e.substr(1))});
    return out;
}

const std::vector<QuestInfo>& all() {
    static std::vector<QuestInfo> list;
    if (list.empty())
        for (auto& line : res::readLines("quests.txt")) {
            auto f = split(line, '|');  // id|title|game or player|start|other steps|done|other steps
            if (f.size() != 7) throw SaveError("The quest table is invalid.");
            list.push_back({std::stoi(f[0]), f[1], f[2] == "player", parseEffects(f[3]), parseEffects(f[5]),
                            std::stoi(f[4]), std::stoi(f[6])});
        }
    return list;
}

const QuestInfo* find(int id) {
    auto& list = all();
    auto it = std::lower_bound(list.begin(), list.end(), id, [](const QuestInfo& q, int v) { return q.id < v; });
    return it != list.end() && it->id == id ? &*it : nullptr;
}

int area(int id) {
    if (id <= 640) return (std::max(id, 1) - 1) / 160;
    return id <= 800 ? 4 : id <= 1000 ? 5 : 6;
}

std::string areaName(int area) {
    if (area == 4) return "Other quests";
    if (area == 6) return "Dazzling Decorations";
    auto& names = game::strings().areas;
    size_t i = area == 5 ? 5 : (size_t)area + 1;
    return i < names.size() && !names[i].empty() ? names[i] : "Area " + std::to_string(i);
}

std::string title(int id) {
    auto& names = game::strings().quests;
    if (id > 0 && (size_t)id < names.size() && !names[id].empty()) return names[id];
    auto* q = find(id);
    return q && !q->title.empty() ? q->title : "Quest " + std::to_string(id);
}

const char* stateName(int state) {
    switch ((QuestState)state) {
        case QuestState::NotStarted: return "Not started";
        case QuestState::Unlocked: return "Unlocked";
        case QuestState::InProgress: return "In progress";
        case QuestState::Done: return "Done";
    }
    return "Unknown";
}

std::string describe(const QuestEffect& e) {
    switch (e.kind) {
        case 'm': {
            auto& s = game::strings().skills;
            return "learn " + (e.value < (int)s.size() && !s[e.value].empty() ? s[e.value] : "move " + std::to_string(e.value));
        }
        case 'r': return catalogueinfo::name(CatalogueType::Crafting, e.value) + " recipe";
        default: return "flag " + std::to_string(e.value) + (e.kind == 'u' ? " off" : "");
    }
}
}  // namespace questinfo

// ---------------------------------------------------------------- quest states
std::vector<int> SaveFile::questIds() const {
    std::vector<int> out;
    for (auto& q : questinfo::all())
        if (q.id < layout_->questCount) out.push_back(q.id);
    return out;
}

int SaveFile::questOffset(int id) const {
    if (!hasQuests() || id < 1 || id >= layout_->questCount || !questinfo::find(id)) throw SaveError("Select a quest from the list.");
    if (id > 1000) return layout_->questDlc2Offset + 2 * (id - 1000);
    if (id > 800) return layout_->questDlc1Offset + 2 * (id - 800);
    return layout_->questOffset + 2 * id;
}

int SaveFile::questState(int id) const { return data_[questOffset(id)]; }

void SaveFile::setQuestState(int id, QuestState state) {
    // The second byte is the game's "ready to move on" mark; it belongs to the old state.
    wr16(&data_[questOffset(id)], (uint16_t)state);
}

int SaveFile::applyQuestEffects(const std::vector<QuestEffect>& effects) {
    int left = 0;
    for (auto& e : effects) {
        if (e.kind == 'f' || e.kind == 'u') {
            if (e.value >= 1 && e.value < FunctionFlags::Count) flags().set(e.value, e.kind == 'f');
        } else if (e.kind == 'm' && Skill::isPublic(e.value)) {
            abilities().learnSkill(e.value);
        } else if (e.kind == 'r' && catalogueinfo::isPublic(CatalogueType::Crafting, e.value, *layout_)) {
            catalogue().unlock(CatalogueType::Crafting, e.value);
        } else {
            left++;
        }
    }
    return left;
}

int SaveFile::startQuest(int id) {
    setQuestState(id, QuestState::InProgress);
    auto* q = questinfo::find(id);
    return applyQuestEffects(q->start) + q->startOther;
}

int SaveFile::completeQuest(int id) {
    int before = questState(id);
    if (before == (int)QuestState::Done) return 0;
    setQuestState(id, QuestState::Done);
    auto* q = questinfo::find(id);
    int left = 0;
    if (before < (int)QuestState::InProgress) left = applyQuestEffects(q->start) + q->startOther;
    return left + applyQuestEffects(q->done) + q->doneOther;
}

// ---------------------------------------------------------------- accessories
namespace accessoryinfo {
struct Part {
    int group;
    std::string name;
};
struct Tables {
    std::map<int, Part> parts;
    std::map<int, std::pair<int, std::vector<int>>> items;  // accessory -> item ID, part groups it fits
    std::map<int, std::vector<int>> residents;              // resident -> body part of each slot (0 = none)
};
static const Tables& tables() {
    static Tables t;
    if (t.parts.empty())
        for (auto& line : res::readLines("accessories.txt")) {
            std::istringstream in(line);
            std::string kind;
            int id;
            if (!(in >> kind >> id)) continue;
            if (kind == "part") {
                Part p;
                in >> p.group;
                std::getline(in >> std::ws, p.name);
                t.parts[id] = p;
            } else if (kind == "item") {
                auto& item = t.items[id];
                in >> item.first;
                for (int g; in >> g;) item.second.push_back(g);
            } else {
                for (int p; in >> p;) t.residents[id].push_back(p);
            }
        }
    return t;
}

std::vector<Slot> slots(int resident) {
    std::vector<Slot> out;
    auto it = tables().residents.find(resident);
    if (it == tables().residents.end()) return out;
    for (size_t i = 0; i < it->second.size() && i < (size_t)SaveFile::AccessorySlots; i++)
        if (it->second[i] != 0) out.push_back({(int)i, it->second[i]});
    return out;
}

std::vector<int> choices(int part) {
    std::vector<int> out;
    auto p = tables().parts.find(part);
    if (p == tables().parts.end()) return out;
    for (auto& i : tables().items) {
        auto& groups = i.second.second;
        if (std::find(groups.begin(), groups.end(), p->second.group) != groups.end()) out.push_back(i.first);
    }
    return out;
}

int item(int accessory) {
    auto it = tables().items.find(accessory);
    return it != tables().items.end() ? it->second.first : 0;
}

std::string partName(int part) {
    auto it = tables().parts.find(part);
    if (it == tables().parts.end() || it->second.name.empty() || it->second.name == "Somewhere distinct") return "Other spot";
    return it->second.name;
}
}  // namespace accessoryinfo

int SaveFile::accessory(int resident, int slot) const {
    if (!hasAccessories() || resident < 0 || resident >= layout_->villagerCount || slot < 0 || slot >= AccessorySlots) return 0;
    return data_[layout_->accessoryOffset + resident * AccessorySize + slot * 2];
}

void SaveFile::setAccessory(int resident, int slot, int accessory) {
    if (!hasAccessories()) throw SaveError("Accessories need a save from game 3.0.0.");
    if (resident < 0 || resident >= layout_->villagerCount || villager(resident).isEmpty())
        throw SaveError("That resident is not in this save.");
    int part = 0;
    for (auto& s : accessoryinfo::slots(resident))
        if (s.slot == slot) part = s.part;
    if (part == 0) throw SaveError("This Pokémon can't wear anything there.");
    if (accessory != 0) {
        auto fits = accessoryinfo::choices(part);
        if (std::find(fits.begin(), fits.end(), accessory) == fits.end()) throw SaveError("This accessory doesn't fit there.");
    }
    // Eight pairs (accessory, colour), then one flag byte per slot. The game clears bit 0 on every change.
    uint8_t* p = &data_[layout_->accessoryOffset + resident * AccessorySize];
    if (p[slot * 2] == accessory) return;
    p[slot * 2] = (uint8_t)accessory;
    p[slot * 2 + 1] = 0;
    p[AccessorySlots * 2 + slot] &= 0xFE;
}

}  // namespace poko
