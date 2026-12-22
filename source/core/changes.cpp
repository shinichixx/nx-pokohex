// Readable list of the edits in a save, shown before writing.
#include <cctype>

#include "save.h"

namespace poko {

static std::string nameAt(const std::vector<std::string>& list, int i, const char* what) {
    return i >= 0 && (size_t)i < list.size() && !list[i].empty() ? list[i] : std::string(what) + " " + std::to_string(i);
}

static std::string describeItem(const Item& item) {
    if (item.isEmpty()) return "empty";
    std::string paint = item.paintDescription();
    return nameAt(game::strings().items, item.itemId(), "Item") + (paint.empty() ? "" : " (" + paint + ")") + " x" +
           std::to_string(item.count());
}

std::vector<std::string> describeChanges(SaveFile& a, SaveFile& b) {
    static const char* const arrow = " > ";
    std::vector<std::string> out;
    auto& text = game::strings();
    auto number = [&](const std::string& what, int from, int to) {
        if (from != to) out.push_back(what + ": " + std::to_string(from) + arrow + std::to_string(to));
    };

    if (a.playerName() != b.playerName()) out.push_back("Player name: " + a.playerName() + arrow + b.playerName());
    number("Life Coins", a.lifeCoins(), b.lifeCoins());

    for (int i = 0; i < a.inventoryCount(); i++) {
        Item x = a.item(i), y = b.item(i);
        if (x.rawValue() == y.rawValue() && x.count() == y.count()) continue;
        bool bar = i >= SaveLayout::MainInventoryCount;
        out.push_back((bar ? "Bar slot " + std::to_string(i - SaveLayout::MainInventoryCount + 1) : "Bag slot " + std::to_string(i + 1)) +
                      ": " + describeItem(x) + arrow + describeItem(y));
    }

    for (int i = 0; i < a.villagerCount(); i++) {
        Villager x = a.villager(i), y = b.villager(i);
        if (y.isEmpty()) continue;
        std::string who = nameAt(text.villagers, i, "Resident");
        number(who + " friendship", x.friendship(), y.friendship());
        if (x.nameConversationFinished() != y.nameConversationFinished())
            out.push_back(who + ": name conversation " + (y.nameConversationFinished() ? "finished" : "not finished"));
        if (!a.hasAccessories()) continue;
        for (auto& s : accessoryinfo::slots(i)) {
            int from = a.accessory(i, s.slot), to = b.accessory(i, s.slot);
            auto name = [&](int n) { return n == 0 ? std::string("nothing") : nameAt(text.items, accessoryinfo::item(n), "Accessory"); };
            if (from != to) out.push_back(who + ", " + accessoryinfo::partName(s.part) + ": " + name(from) + arrow + name(to));
        }
    }

    if (a.hasAbilities()) {
        auto x = a.abilities(), y = b.abilities();
        for (int i = 0; i < PlayerAbilities::SkillCount; i++)
            if (Skill::isPublic(i) && !x.isSkillLearned(i) && y.isSkillLearned(i))
                out.push_back("Move learned: " + nameAt(text.skills, i, "Move"));
        for (int i = 1; i < a.layout().reactionCount; i++)
            if (x.reaction(i).learned() != y.reaction(i).learned())
                out.push_back("Reaction learned: " + nameAt(text.reactions, i, "Reaction"));
    }

    if (a.hasCatalogue()) {
        auto x = a.catalogue(), y = b.catalogue();
        for (int t = 0; t < kCatalogueTypeCount; t++) {
            auto type = (CatalogueType)t;
            std::string names;
            int changed = 0;
            for (auto& e : y.entries(type)) {
                if (x.state(type, e.value) == y.state(type, e.value)) continue;
                if (++changed <= 3) names += (changed > 1 ? ", " : "") + e.text;
            }
            if (changed == 0) continue;
            if (changed > 3) names += " and " + std::to_string(changed - 3) + " more";
            std::string status = catalogueinfo::status(type, 2);
            status[0] = (char)std::tolower((unsigned char)status[0]);
            out.push_back(std::string(catalogueinfo::title(type)) + ", now " + status + ": " + names);
        }
    }

    if (a.hasQuests())
        for (int id : a.questIds())
            if (a.questState(id) != b.questState(id))
                out.push_back(questinfo::title(id) + ": " + questinfo::stateName(a.questState(id)) + arrow +
                              questinfo::stateName(b.questState(id)));

    if (a.hasFlags()) {
        auto x = a.flags(), y = b.flags();
        for (int i = 1; i < FunctionFlags::Count; i++)
            if (x.get(i) != y.get(i))
                out.push_back("Flag " + std::to_string(i) + (FunctionFlags::isKnown(i) ? " (" + FunctionFlags::name(i) + ")" : "") + ": " +
                              (y.get(i) ? "on" : "off"));
    }
    return out;
}

}  // namespace poko
