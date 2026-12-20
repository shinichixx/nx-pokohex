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
std::vector<std::string> readStrings(const std::string& name, const std::string& lang);  // text/<lang>/text_<name>_<lang>.txt
std::string path(const std::string& relative);

}  // namespace res

extern const char* const kLanguageCodes[9];
extern const char* const kLanguageNames[9];
constexpr int kLanguageCount = 9;

// Strings for one language (falls back to English per list when missing).
struct GameStrings {
    std::vector<std::string> items, villagers, areas, skills, reactions, photoops, dex, habitats;
    std::vector<Entry> itemSource;  // non-empty item names, ordered by id
    explicit GameStrings(const std::string& lang);
};

namespace game {
// Currently selected UI/game-text language.
const GameStrings& strings();
const GameStrings& english();
int languageIndex();
void setLanguage(int index);
}  // namespace game

}  // namespace poko
