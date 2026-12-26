// Game text and catalogue tables, loaded from romfs (Switch) or ./romfs (host).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace poko {

struct Entry {
    int value;
    std::string text;
};

namespace res {

// Base directory of the resource tree ("romfs:/" on Switch).
void setRoot(const std::string& root);
const std::string& root();

std::vector<uint8_t> readBinary(const std::string& name);             // byte/<name>
std::vector<uint16_t> readU16(const std::string& name);               // byte/<name> as LE u16
std::vector<std::string> readLines(const std::string& name);            // byte/<name> as text lines
std::vector<std::string> readStrings(const std::string& name, const std::string& lang);  // text/<lang>/text_<name>_<lang>.txt
std::string path(const std::string& relative);

}  // namespace res

extern const char* const kLanguageCodes[9];
extern const char* const kLanguageNames[9];
constexpr int kLanguageCount = 9;

// Strings for one language. Entries a language lacks fall back to English.
struct GameStrings {
    std::vector<std::string> items, villagers, areas, skills, reactions, photoops, photoframes, photofilters, dex, habitats;
    std::vector<std::string> itemNotes;         // what tells items with the same name apart, by item id; mostly empty
    std::vector<std::string> wardrobe, quests;  // by id; empty where only the English name in byte/ is known
    std::vector<Entry> itemSource;              // non-empty item names with their note, ordered by id
    explicit GameStrings(const std::string& lang);
};

namespace game {
// True for things game 3.0.0 added (byte/new_in_300.txt), which older saves must not be given.
// Kinds: item, dex, habitat, recipe, record, artifact, frame, photoop, reaction, quest, wardrobe, cooking, cook_row.
bool newIn300(const std::string& kind, int id);
// Currently selected UI/game-text language.
const GameStrings& strings();
const GameStrings& english();
int languageIndex();
void setLanguage(int index);
}  // namespace game

}  // namespace poko
