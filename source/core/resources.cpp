#include "resources.h"

#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include "bytes.h"

namespace poko {

const char* const kLanguageCodes[9] = {"en", "jp", "de", "es", "fr", "it", "ko", "zhs", "zht"};
const char* const kLanguageNames[9] = {"English", "Japanese", "German", "Spanish", "French",
                                       "Italian", "Korean", "Chinese (Simplified)", "Chinese (Traditional)"};

namespace res {
static std::string g_root = "romfs:/";

void setRoot(const std::string& r) {
    g_root = r;
    if (!g_root.empty() && g_root.back() != '/') g_root += '/';
}
const std::string& root() { return g_root; }
std::string path(const std::string& relative) { return g_root + relative; }

static bool readFile(const std::string& p, std::vector<uint8_t>& out) {
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? (size_t)n : 0);
    size_t got = n > 0 ? fread(out.data(), 1, out.size(), f) : 0;
    fclose(f);
    return got == out.size();
}

std::vector<uint8_t> readBinary(const std::string& name) {
    std::vector<uint8_t> data;
    if (!readFile(path("byte/" + name), data)) throw SaveError("Missing resource: " + name);
    return data;
}

std::vector<uint16_t> readU16(const std::string& name) {
    auto data = readBinary(name);
    std::vector<uint16_t> out(data.size() / 2);
    for (size_t i = 0; i < out.size(); i++) out[i] = rd16(&data[i * 2]);
    return out;
}

static std::vector<std::string> splitLines(const std::vector<uint8_t>& data) {
    std::vector<std::string> lines;
    size_t start = 0;
    // Skip UTF-8 BOM
    if (data.size() >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) start = 3;
    std::string cur;
    for (size_t i = start; i < data.size(); i++) {
        if (data[i] == '\n') {
            if (!cur.empty() && cur.back() == '\r') cur.pop_back();
            lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back((char)data[i]);
        }
    }
    if (!cur.empty()) {
        if (cur.back() == '\r') cur.pop_back();
        lines.push_back(cur);
    }
    return lines;
}

std::vector<std::string> readLines(const std::string& name) { return splitLines(readBinary(name)); }

std::vector<std::string> readStrings(const std::string& name, const std::string& lang) {
    std::vector<uint8_t> data;
    if (!readFile(path("text/" + lang + "/text_" + name + "_" + lang + ".txt"), data)) return {};
    return splitLines(data);
}
}  // namespace res

static std::vector<std::string> loadList(const char* name, const std::string& lang) {
    auto en = res::readStrings(name, "en");
    if (lang == "en") return en;
    auto s = res::readStrings(name, lang);
    if (s.size() < en.size()) s.resize(en.size());
    for (size_t i = 0; i < en.size(); i++)
        if (s[i].empty()) s[i] = en[i];
    return s;
}

GameStrings::GameStrings(const std::string& lang) {
    items = loadList("item", lang);
    villagers = loadList("villager", lang);
    areas = loadList("area", lang);
    skills = loadList("skill", lang);
    reactions = loadList("reaction", lang);
    photoops = loadList("photoop", lang);
    photoframes = loadList("photoframe", lang);
    photofilters = loadList("photofilter", lang);
    dex = loadList("dex", lang);
    habitats = loadList("habitat", lang);
    itemNotes = loadList("itemnote", lang);
    wardrobe = res::readStrings("wardrobe", lang);
    quests = res::readStrings("quest", lang);
    for (size_t i = 0; i < items.size(); i++) {
        if (items[i].empty()) continue;
        bool noted = i < itemNotes.size() && !itemNotes[i].empty();
        itemSource.push_back({(int)i, noted ? items[i] + "  ·  " + itemNotes[i] : items[i]});
    }
}

namespace game {
bool newIn300(const std::string& kind, int id) {
    static std::map<std::string, std::set<int>> table;
    if (table.empty())
        for (auto& line : res::readLines("new_in_300.txt")) {
            std::istringstream in(line);
            std::string k;
            in >> k;
            for (int v; in >> v;) table[k].insert(v);
        }
    auto it = table.find(kind);
    return it != table.end() && it->second.count(id) != 0;
}

static std::unique_ptr<GameStrings> g_langs[kLanguageCount];
static int g_current = 0;

static const GameStrings& get(int i) {
    if (!g_langs[i]) g_langs[i].reset(new GameStrings(kLanguageCodes[i]));
    return *g_langs[i];
}
const GameStrings& strings() { return get(g_current); }
const GameStrings& english() { return get(0); }
int languageIndex() { return g_current; }
void setLanguage(int index) {
    if (index < 0 || index >= kLanguageCount) index = 0;
    g_current = index;
}
}  // namespace game

}  // namespace poko
