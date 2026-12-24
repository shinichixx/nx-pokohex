// Host unit tests for the save core. Mirrors PokoHex.Tests where possible.
#include <cassert>
#include <cstdio>
#include <functional>
#include <string>

#include "../source/core/extras.h"
#include "../source/core/photos.h"
#include "../source/core/save.h"
#include "../source/core/storage.h"
#include "../source/core/zip.h"

using namespace poko;
static int failures = 0, checks = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        checks++;                                                        \
        if (!(c)) {                                                      \
            failures++;                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
        }                                                                \
    } while (0)
template <class F>
static bool throws(F f) {
    try { f(); } catch (const SaveError&) { return true; }
    return false;
}

static std::vector<uint8_t> makeCommon(const SaveLayout& layout, const std::function<void(std::vector<uint8_t>&)>& fill) {
    std::vector<uint8_t> raw(layout.dataSize, 0);
    if (fill) fill(raw);
    auto z = zlibCompress(raw.data(), raw.size(), 1);
    std::vector<uint8_t> f(SaveLayout::HeaderSize, 0);
    f.insert(f.end(), z.begin(), z.end());
    wr32(&f[0], SaveFile::Magic);
    wr32(&f[4], layout.version);
    wr32(&f[8], 0x40001);
    wr32(&f[0x10], (uint32_t)f.size());
    return f;
}

static void testLifeCoins() {
    auto f = makeCommon(SaveLayout::Version381, [](std::vector<uint8_t>& r) { wr32(&r[SaveLayout::Version381.lifeCoinsOffset], 82930); });
    auto s = SaveFile::read(f);
    CHECK(s.lifeCoinsEditable());
    CHECK(s.lifeCoins() == 82930);
    s.setLifeCoins(999999);
    auto r = SaveFile::read(s.write());
    CHECK(r.lifeCoins() == 999999);
    CHECK(throws([&] { s.setLifeCoins(-1); }));
    CHECK(throws([&] { s.setLifeCoins(1000000); }));
    auto old = SaveFile::read(makeCommon(SaveLayout::Version70, nullptr));
    CHECK(!old.lifeCoinsEditable());
    CHECK(old.lifeCoins() == 0);
    CHECK(throws([&] { old.setLifeCoins(1); }));
}

static void testItems() {
    uint8_t raw[5] = {0};
    Item item(raw, true, nullptr, 0);
    item.setRawValue(0x80000194);
    item.setCount(2);
    item.set(404, 255);
    CHECK(item.rawValue() == 0x80000194u);
    CHECK(item.count() == 255);
    item.set(1419, 1);
    CHECK(item.rawValue() == 1419u);
    CHECK(throws([&] { item.set(1419, 256); }));
    item.set(1419, 0);
    CHECK(item.rawValue() == 0);
    CHECK(item.count() == 0);

    // Paint
    item.setRawValue(0x80000000u | 1510);
    item.setCount(1);
    item.setPaint({1, 2, 18, 100});
    ItemPaint p = item.paint();
    CHECK(p == (ItemPaint{0, 2, 18, 100}));
    CHECK((item.rawValue() & 0x80000000u) == 0x80000000u);
    uint32_t before = item.rawValue();
    CHECK(throws([&] { item.setPaint({3, 4, 19, 0}); }));
    CHECK(item.rawValue() == before);
    item.setPaint({1, 2, 18, 0});
    CHECK(item.paint() == (ItemPaint{1, 2, 18, 0}));
    item.set(2340, 60);
    CHECK(item.rawValue() == 2340u);
    CHECK(throws([&] { item.setPaint({1, 0, 0, 0}); }));
    CHECK(item.rawValue() == 2340u);

    // Obtained flag
    uint8_t obtained[4600] = {0};
    Item o(raw, true, obtained, 4600);
    o.set(0, 0);
    o.set(404, 3);
    CHECK(obtained[404] == 0x43);
}

static void testStrings() {
    for (int i = 0; i < kLanguageCount; i++) {
        GameStrings s(kLanguageCodes[i]);
        CHECK(s.items.size() == 4783);
        CHECK(s.itemSource.size() == 3920);
        CHECK((s.reactions[97] == "Hug") == (i == 0));  // 3.0.0 names exist in every language
        // Nothing falls back to English unseen, and no text keeps the game's reading marks.
        for (auto* kind : {"item", "dex", "habitat", "reaction", "villager", "photoop", "photoframe"}) {
            auto en = res::readStrings(kind, "en"), own = res::readStrings(kind, kLanguageCodes[i]);
            int missing = 0, marks = 0;
            for (size_t k = 0; k < en.size(); k++) missing += !en[k].empty() && (k >= own.size() || own[k].empty());
            for (auto& v : own) marks += v.find('<') != std::string::npos;
            CHECK(missing == 0);
            CHECK(marks == 0);
        }
        CHECK(s.itemNotes[288].size() > 0);
        int noted = 0;
        for (auto& e : s.itemSource) {
            bool note = (size_t)e.value < s.itemNotes.size() && !s.itemNotes[e.value].empty();
            CHECK(note == (e.text != s.items[e.value]));
            noted += note;
        }
        CHECK(noted == 174);
    }
    // Quest and outfit names follow the language; the ones only known in English stay readable.
    for (int i = 0; i < kLanguageCount; i++) {
        game::setLanguage(i);
        for (auto& q : questinfo::all()) CHECK(!questinfo::title(q.id).empty());
        CHECK((questinfo::title(1) == "Begin Adventure") == (i == 0));
        CHECK(!catalogueinfo::name(CatalogueType::Outfits, 2402).empty());
        CHECK((catalogueinfo::name(CatalogueType::Outfits, 2402) == "Rock-solid") == (i == 0));
        CHECK(catalogueinfo::name(CatalogueType::Outfits, 2411) == "Red");
    }
    game::setLanguage(0);
}

static void testNameAndInventoryRoundTrip() {
    auto f = makeCommon(SaveLayout::Version381, [](std::vector<uint8_t>& r) {
        const char* n = "Ditto";
        for (int i = 0; i < 3; i++) memcpy(&r[SaveLayout::Version381.playerNameOffset + i * 25], n, 5);
    });
    auto s = SaveFile::read(f);
    CHECK(s.playerName() == "Ditto");
    CHECK(!s.isEdited());
    CHECK(s.write() == f);
    s.setPlayerName("Trainer");
    CHECK(s.playerName() == "Trainer");
    CHECK(throws([&] { s.setPlayerName("123456789012345678901234567"); }));
    CHECK(throws([&] { s.setPlayerName("   "); }));
    s.item(0).set(404, 10);
    s.item(125).set(1419, 2);
    auto r = SaveFile::read(s.write());
    CHECK(r.playerName() == "Trainer");
    for (int i = 0; i < 3; i++) {
        std::string copy((const char*)&r.data()[SaveLayout::Version381.playerNameOffset + i * 25]);
        CHECK(copy == "Trainer");
    }
    CHECK(r.item(0).itemId() == 404 && r.item(0).count() == 10);
    CHECK(r.item(125).itemId() == 1419 && r.item(125).count() == 2);
    CHECK(r.data()[SaveLayout::Version381.obtainedItemsOffset + 404] == 0x43);
    // Header preserved
    auto w = s.write();
    CHECK(memcmp(w.data() + 0x14, f.data() + 0x14, 0x130 - 0x14) == 0);
    CHECK(w.size() >= f.size());
}

static void testAbilitiesFlagsCatalogue() {
    auto s = SaveFile::read(makeCommon(SaveLayout::Version381, nullptr));
    auto a = s.abilities();
    CHECK(!a.isSkillLearned(10));
    a.learnSkill(1);
    CHECK(a.isSkillLearned(1));
    CHECK(a.skillSlot(0) == 1);
    a.learnSkill(10);
    CHECK(a.isSkillLearned(10));
    CHECK(throws([&] { a.unlockFoodBoost(10); }));
    a.unlockDive();
    a.unlockFoodBoost(10);
    CHECK(a.isFoodBoostUnlocked(10));
    CHECK(throws([&] { a.unlockRockSmashFood(); }));
    a.learnSkill(4);
    a.unlockFoodBoost(4);
    CHECK(a.rockSmashFoodUnlocked());
    CHECK(s.flags().get(74) && s.flags().get(125));
    a.learnReaction(6);
    CHECK(a.reaction(6).learned());
    CHECK(a.reactionSlot(0) == 6);

    auto c = s.catalogue();
    int n = c.unlockAll(CatalogueType::Crafting);
    CHECK(n > 0);
    auto e = catalogueinfo::entries(CatalogueType::Crafting, SaveLayout::Version381);
    CHECK(c.state(CatalogueType::Crafting, e.back().value) == 2);
    CHECK(c.unlockAll(CatalogueType::Pokedex) > 0);
    CHECK(c.unlockAll(CatalogueType::Habitats) > 0);
    CHECK(c.unlockAll(CatalogueType::Cooking) > 0);
    auto r = SaveFile::read(s.write());
    auto rc = r.catalogue();
    for (auto& x : catalogueinfo::entries(CatalogueType::Cooking, SaveLayout::Version381)) CHECK(rc.state(CatalogueType::Cooking, x.value) == 2);
    printf("  catalogue sizes: dex %zu, habitats %zu, crafting %zu, cooking %zu\n",
           catalogueinfo::entries(CatalogueType::Pokedex, SaveLayout::Version381).size(), catalogueinfo::entries(CatalogueType::Habitats, SaveLayout::Version381).size(),
           e.size(), catalogueinfo::entries(CatalogueType::Cooking, SaveLayout::Version381).size());

    auto fl = r.flags();
    fl.set(82, true);
    CHECK(fl.get(82));
    fl.set(82, false);
    CHECK(!fl.get(82));
    CHECK(throws([&] { fl.get(0); }));
    CHECK(throws([&] { fl.get(250); }));
    CHECK(FunctionFlags::name(56) == "Surf unlocked");
}

static void testRejects() {
    auto f = makeCommon(SaveLayout::Version381, nullptr);
    auto bad = f;
    wr32(&bad[4], 0x02000999);
    CHECK(throws([&] { SaveFile::read(bad); }));
    bad = f;
    wr32(&bad[0x10], (uint32_t)bad.size() + 1);
    CHECK(throws([&] { SaveFile::read(bad); }));
    bad = f;
    bad[0] ^= 1;
    CHECK(throws([&] { SaveFile::read(bad); }));
    // Wrong data size for layout
    std::vector<uint8_t> raw(100, 0);
    auto z = zlibCompress(raw.data(), raw.size(), 1);
    std::vector<uint8_t> small(0x130, 0);
    small.insert(small.end(), z.begin(), z.end());
    wr32(&small[0], SaveFile::Magic);
    wr32(&small[4], SaveLayout::Version381.version);
    wr32(&small[8], 0x40001);
    wr32(&small[0x10], (uint32_t)small.size());
    CHECK(throws([&] { SaveFile::read(small); }));
}

static void testSessionBackupRestore() {
    std::string base = "/tmp/pokonx_test";
    fsutil::removeTree(base, false);
    std::string root = base + "/save";
    fsutil::mkdirs(root + "/G00");
    fsutil::mkdirs(root + "/S00");
    auto f = makeCommon(SaveLayout::Version381, [](std::vector<uint8_t>& r) { memcpy(&r[SaveLayout::Version381.playerNameOffset], "Ditto", 5); });
    fsutil::writeFile(root + "/G00/CMNDAT.BIN", f);
    fsutil::writeFile(root + "/G00/STGDAT01.BIN", std::vector<uint8_t>(5000, 7));
    fsutil::writeFile(root + "/S00/opaque.dat", {1, 2, 3});
    auto s = SaveSession::open(root);
    CHECK(s.files().size() == 3);
    std::string err;
    CHECK(s.backupTo(base + "/backup1", err));
    s.common().setLifeCoins(12345);
    int commits = 0;
    s.writeBack([&] { commits++; return true; });
    CHECK(commits == 1);
    auto again = SaveSession::open(root);
    CHECK(again.common().lifeCoins() == 12345);
    std::vector<uint8_t> opaque;
    fsutil::readFile(root + "/S00/opaque.dat", opaque);
    CHECK((opaque == std::vector<uint8_t>{1, 2, 3}));
    fsutil::writeFile(root + "/G00/extra.tmp", {9});
    CHECK(restoreBackup(base + "/backup1", root, [&] { commits++; return true; }, err));
    auto restored = SaveSession::open(root);
    CHECK(restored.common().lifeCoins() == 0);
    CHECK(!fsutil::exists(root + "/G00/extra.tmp"));
    std::vector<uint8_t> back;
    fsutil::readFile(root + "/G00/CMNDAT.BIN", back);
    CHECK(back == f);
}

static void testZip() {
    std::string base = "/tmp/pokonx_ziptest";
    fsutil::removeTree(base, false);
    fsutil::mkdirs(base);
    auto f = makeCommon(SaveLayout::Version381, nullptr);
    std::vector<ZipEntry> in;
    ZipEntry d; d.name = "Top/"; in.push_back(d);
    ZipEntry a; a.name = "Top/G00/CMNDAT.BIN"; a.data = f; a.modDate = 0x5D93; in.push_back(a);
    ZipEntry b; b.name = "Top/S00/opaque.dat"; b.data = {1, 2, 3}; in.push_back(b);
    ZipEntry e; e.name = "Top/empty.bin"; in.push_back(e);
    std::string err;
    CHECK(zipWrite(base + "/s.zip", in, err));
    std::vector<std::string> names;
    CHECK(zipList(base + "/s.zip", names, err) && names.size() == 4);
    std::string prefix;
    CHECK(zipFindSaveRoot(names, prefix) && prefix == "Top/");
    std::string root;
    CHECK(zipExtractSave(base + "/s.zip", base + "/work", root, err));
    CHECK(root == base + "/work/Top");
    auto s = SaveSession::open(root);
    s.common().setLifeCoins(4242);
    s.writeBack(nullptr);
    CHECK(zipRepackSave(base + "/s.zip", base + "/work", err));
    std::vector<ZipEntry> out;
    CHECK(zipRead(base + "/s.zip", out, err));
    CHECK(out.size() == 4 && out[0].name == "Top/" && out[1].modDate == 0x5D93);
    CHECK(SaveFile::read(out[1].data).lifeCoins() == 4242);
    CHECK((out[2].data == std::vector<uint8_t>{1, 2, 3}));
    CHECK(!fsutil::exists(base + "/s.zip.tmp"));
    // Unsafe names are refused
    std::vector<ZipEntry> bad = in;
    bad[2].name = "../evil";
    CHECK(zipWrite(base + "/bad.zip", bad, err));
    CHECK(!zipExtractSave(base + "/bad.zip", base + "/work2", root, err));
    // Not a Pokopia zip
    std::vector<ZipEntry> other(1);
    other[0].name = "readme.txt";
    other[0].data = {'h', 'i'};
    CHECK(zipWrite(base + "/other.zip", other, err));
    names.clear();
    CHECK(zipList(base + "/other.zip", names, err) && !zipFindSaveRoot(names, prefix));
}

// 3.0.0 grew the learned-reactions table from 128 to 255 bytes, which moves the reaction wheel.
static void testVersion300() {
    const SaveLayout& L = SaveLayout::Version600;
    CHECK(SaveLayout::get(0x02000258) == &L);
    auto f = makeCommon(L, [&](std::vector<uint8_t>& r) {
        memcpy(&r[L.playerNameOffset], "Trainer", 7);
        wr32(&r[L.lifeCoinsOffset], 97850);
        wr32(&r[L.inventoryOffset], 56);  // Bean seeds x13
        r[L.inventoryOffset + 4] = 13;
        // Existing reaction wheel: slot 0 holds reaction 6.
        r[L.playerAbilitiesOffset + 64 * 8 + 8 + 255] = 6;
    });
    auto s = SaveFile::read(f);
    CHECK(std::string(s.layout().label) == "3.0.0");
    CHECK(s.playerName() == "Trainer");
    CHECK(s.lifeCoins() == 97850);
    CHECK(s.item(0).itemId() == 56 && s.item(0).count() == 13);
    CHECK(s.item(0).paintEditable());
    CHECK(s.hasAbilities() && s.hasFlags() && s.hasCatalogue() && s.villagerCount() == 1050);
    auto a = s.abilities();
    CHECK(a.reactionSlot(0) == 6);
    a.learnReaction(7);
    CHECK(a.reaction(7).learned());
    CHECK(a.reactionSlot(1) == 7);
    CHECK(s.data()[L.playerAbilitiesOffset + 64 * 8 + 8 + 255 + 2] == 7);
    s.setLifeCoins(123456);
    auto again = SaveFile::read(s.write());
    CHECK(again.lifeCoins() == 123456 && again.playerName() == "Trainer");
}

static SaveFile emptySave(const SaveLayout& L) {
    return SaveFile::read(makeCommon(L, [&](std::vector<uint8_t>& r) {
        memcpy(&r[L.playerNameOffset], "Trainer", 7);
        r[14 * Villager::SIZE + 1] = 1;  // one resident
    }));
}

static int differingBytes(const SaveFile& a, const SaveFile& b) {
    int n = 0;
    for (size_t i = 0; i < a.data().size(); i++) n += a.data()[i] != b.data()[i];
    return n;
}

static void testCollection() {
    for (auto* L : {&SaveLayout::Version381, &SaveLayout::Version600}) {
        bool v3 = L->is300();
        auto s = emptySave(*L);
        auto c = s.catalogue();
        size_t sizes[kCatalogueTypeCount];
        for (int t = 0; t < kCatalogueTypeCount; t++) {
            auto type = (CatalogueType)t;
            sizes[t] = c.entries(type).size();
            CHECK(sizes[t] > 0 && c.count(type) == 0);
            CHECK(c.unlockAll(type) == (int)sizes[t]);
            CHECK(c.count(type) == (int)sizes[t]);
            CHECK(c.unlockAll(type) == 0);
        }
        printf("  %s: %zu outfits, %zu hairstyles, %zu records, %zu artifacts, %zu reel, %zu frames, %zu filters\n", L->label,
               sizes[4], sizes[5], sizes[6], sizes[7], sizes[8], sizes[9], sizes[10]);
        CHECK(sizes[4] + sizes[5] == (v3 ? 47u : 38u));
        CHECK(s.data()[L->obtainedItemsOffset + 2400] == 1);
    }
    // A 2.0.1 save is never given 3.0.0 entries.
    auto old = emptySave(SaveLayout::Version381);
    CHECK(throws([&] { old.catalogue().unlock(CatalogueType::Outfits, 2429); }));
    CHECK(throws([&] { old.abilities().learnReaction(117); }));
    auto s = emptySave(SaveLayout::Version600);
    s.abilities().learnReaction(130);
    CHECK(s.abilities().reaction(130).learned() && s.abilities().reactionSlot(0) == 130);
    // New items use the longer obtained table.
    s.item(0).set(4675, 1);
    CHECK(s.data()[SaveLayout::Version600.obtainedItemsOffset + 4675] == 0x43);
    // Unlocking a habitat shows its registered Pokemon, in either order, and only those.
    const int habitat = 1, slot = 52;
    int dexFirst, habitatFirst;
    {
        auto x = emptySave(SaveLayout::Version600), base = emptySave(SaveLayout::Version600);
        x.catalogue().unlock(CatalogueType::Habitats, habitat);
        CHECK(differingBytes(x, base) == 1);
        x.catalogue().unlock(CatalogueType::Pokedex, slot);
        habitatFirst = differingBytes(x, base);
        auto y = emptySave(SaveLayout::Version600);
        y.catalogue().unlock(CatalogueType::Pokedex, slot);
        CHECK(differingBytes(y, base) == 1);
        y.catalogue().unlock(CatalogueType::Habitats, habitat);
        dexFirst = differingBytes(y, base);
        CHECK(x.data() == y.data());
    }
    CHECK(dexFirst == 4 && habitatFirst == 4);  // Pokedex byte, habitat byte, two bitmap bytes
}

static void testQuests() {
    for (auto* L : {&SaveLayout::Version381, &SaveLayout::Version600}) {
        auto s = emptySave(*L);
        auto ids = s.questIds();
        CHECK(ids.size() == (L->is300() ? 702u : 654u));
        for (int id : ids) s.setQuestState(id, QuestState::NotStarted);
        CHECK(differingBytes(s, s.asOpened()) == (int)ids.size());  // no two quests share a byte
        // Quest 5 teaches Water Gun, quest 12 sets the Workbench Craft flag.
        s.setQuestState(12, QuestState::Done);
        CHECK(!s.flags().get(135));
        s.setQuestState(12, QuestState::InProgress);
        CHECK(s.completeQuest(5) > 0);
        CHECK(s.questState(5) == 4 && s.abilities().isSkillLearned(3));
        s.completeQuest(12);
        CHECK(s.flags().get(135));
        CHECK(s.completeQuest(12) == 0);
        for (int id : ids) s.completeQuest(id);
        auto r = SaveFile::read(s.write());
        for (int id : ids) CHECK(r.questState(id) == 4);
        CHECK(throws([&] { s.questState(0); }));
        CHECK(throws([&] { s.questState(1200); }));
    }
    CHECK(throws([&] { emptySave(SaveLayout::Version381).questState(1001); }));
    CHECK(!emptySave(SaveLayout::Version70).hasQuests());
}

static void testAccessories() {
    auto s = emptySave(SaveLayout::Version600);
    auto slots = accessoryinfo::slots(14);
    CHECK(slots.size() == 5 && accessoryinfo::partName(slots[0].part) == "Head");
    auto fits = accessoryinfo::choices(slots[0].part);
    CHECK(!fits.empty());
    s.setAccessory(14, 0, fits[0]);
    CHECK(s.accessory(14, 0) == fits[0]);
    CHECK(differingBytes(s, s.asOpened()) == 1);
    CHECK(throws([&] { s.setAccessory(14, 0, 200); }));
    CHECK(throws([&] { s.setAccessory(14, 7, fits[0]); }));
    CHECK(throws([&] { s.setAccessory(15, 0, fits[0]); }));  // not in this save
    s.setAccessory(14, 0, 0);
    CHECK(!s.isEdited());
    auto old = emptySave(SaveLayout::Version381);
    CHECK(!old.hasAccessories());
    CHECK(throws([&] { old.setAccessory(14, 0, fits[0]); }));
}

static void testDescribeChanges() {
    auto s = emptySave(SaveLayout::Version600);
    auto lines = [&] {
        auto before = s.asOpened();
        return describeChanges(before, s);
    };
    CHECK(lines().empty());
    s.setLifeCoins(5);
    CHECK((lines() == std::vector<std::string>{"Life Coins: 0 > 5"}));
    s.setPlayerName("Ash");
    s.item(3).set(404, 2);
    s.villager(14).setFriendship(170);
    s.setAccessory(14, 0, accessoryinfo::choices(1)[0]);
    s.abilities().learnSkill(1);
    s.abilities().learnReaction(6);
    s.catalogue().unlock(CatalogueType::Outfits, 2403);
    s.setQuestState(12, QuestState::Done);
    s.flags().set(82, true);
    auto l = lines();
    for (auto& x : l) printf("  change: %s\n", x.c_str());
    CHECK(l.size() == 12);  // both wheels changed too
}

static int upgradeNamed(const std::string& name) {
    auto& all = upgradeinfo::all();
    for (size_t i = 0; i < all.size(); i++)
        if (name == all[i].name) return (int)i;
    return -1;
}

static void testUpgrades() {
    using upgradeinfo::Group;
    auto s = emptySave(SaveLayout::Version600);
    for (size_t i = 0; i < upgradeinfo::all().size(); i++) {
        auto& u = upgradeinfo::all()[i];
        CHECK(u.needs < (int)i && (u.needs < 0 || upgradeinfo::all()[u.needs].group == u.group));
        for (int f : u.flags) CHECK(FunctionFlags::isKnown(f));
    }
    int paint = upgradeNamed("Painting"), patterns = upgradeNamed("Paint patterns");
    setUpgrade(s, patterns, true);
    CHECK(hasUpgrade(s, paint) && s.flags().get(77) && s.flags().get(79) && !s.flags().get(78));
    setUpgrade(s, paint, false);
    CHECK(!s.isEdited());
    setUpgrade(s, upgradeNamed("Workbench"), true);
    CHECK(s.flags().get(3) && s.flags().get(135));
    setUpgrade(s, upgradeNamed("Workbench"), false);
    CHECK(upgradeLevel(s, Group::Bag) == 0);
    setUpgradeLevel(s, Group::Bag, 3);
    CHECK(upgradeLevel(s, Group::Bag) == 3 && s.flags().get(65) && !s.flags().get(66));
    setUpgradeLevel(s, Group::Bag, 1);
    CHECK(upgradeLevel(s, Group::Bag) == 1 && !s.flags().get(64));
    CHECK(throws([&] { setUpgradeLevel(s, Group::PP, 5); }));
    CHECK(throws([&] { setUpgrade(s, 99, true); }));
    auto old = emptySave(SaveLayout::Version381);
    CHECK(throws([&] { setUpgrade(old, upgradeNamed("Drone camera"), true); }));
    CHECK(upgradeinfo::inGroup(Group::Ability, old.layout()).size() + 2 == upgradeinfo::inGroup(Group::Ability, s.layout()).size());
}

static void testForgetAndLock() {
    auto s = emptySave(SaveLayout::Version600);
    auto a = s.abilities();
    for (int i : {1, 3, 4, 5, 10, 11}) {
        a.learnSkill(i);
        if (i == 10) a.unlockDive();
        if (i == 3) a.unlockLiquidAbsorption();
        if (PlayerAbilities::hasFoodBoost(i)) a.unlockFoodBoost(i);
        CHECK(a.isSkillLearned(i));
        a.forgetSkill(i);
        CHECK(!a.isSkillLearned(i));
        CHECK(!s.isEdited());  // nothing is left behind, on the wheel or in the flags
    }
    a.learnReaction(6);
    a.learnReaction(7);
    a.forgetReaction(6);
    CHECK(!a.reaction(6).learned() && a.reactionSlot(0) == 0 && a.reactionSlot(1) == 7);
    a.forgetReaction(7);
    CHECK(!s.isEdited());
    CHECK(throws([&] { a.forgetSkill(7); }));
    CHECK(throws([&] { a.forgetReaction(0); }));

    auto c = s.catalogue();
    for (int t = 0; t < kCatalogueTypeCount; t++) {
        auto type = (CatalogueType)t;
        if (!Catalogue::canLock(type)) {
            CHECK(throws([&] { c.lock(type, c.entries(type)[0].value); }));
            continue;
        }
        c.unlockAll(type);
        CHECK(c.count(type) == (int)c.entries(type).size());
        for (auto& e : c.entries(type)) c.lock(type, e.value);
        CHECK(c.count(type) == 0 && !s.isEdited());
    }
    // Locking one habitat takes only its own Pokemon off the page.
    c.unlockAll(CatalogueType::Pokedex);
    int first = c.entries(CatalogueType::Habitats)[0].value, second = c.entries(CatalogueType::Habitats)[1].value;
    c.unlock(CatalogueType::Habitats, first);
    auto only = s.data();
    c.unlock(CatalogueType::Habitats, second);
    CHECK(s.data() != only);
    c.lock(CatalogueType::Habitats, second);
    CHECK(s.data() == only);
    auto before = s;
    c.lock(CatalogueType::Habitats, first);
    auto l = describeChanges(before, s);
    CHECK(l.size() == 1 && l[0].find("Habitats") == 0);
}

static void testResidentGifts() {
    auto s = emptySave(SaveLayout::Version600);
    auto v = s.villager(14);
    CHECK(v.metDate().empty() && v.metAfterMinutes() == -1);
    v.setThankPoints(300);
    v.setReceivedPresentLevel(2);
    CHECK(v.thankPoints() == 300 && v.receivedPresentLevel() == 2 && v.friendship() == 0 && !v.waitingForPresent());
    CHECK(differingBytes(s, s.asOpened()) == 3);
    auto before = s.asOpened();
    CHECK(describeChanges(before, s).size() == 2);
    uint8_t* p = s.data().data() + 14 * Villager::SIZE;
    wr16(p + 0x16A, 2026);
    wr16(p + 0x16C, 11);
    wr16(p + 0x16E, 14);
    float seconds = 7265;
    memcpy(p + 0x1B, &seconds, 4);
    CHECK(v.metDate() == "14 November 2026" && v.metAfterMinutes() == 121);
}

static void testBagTools() {
    auto s = emptySave(SaveLayout::Version600);
    s.item(5).set(404, 9);
    s.item(9).set(3, 1);
    s.item(20).set(404, 2);
    s.item(125).set(7, 4);
    auto start = s;
    sortBag(s, false);
    CHECK(s.item(0).itemId() == 3 && s.item(1).count() == 9 && s.item(2).count() == 2 && s.item(3).isEmpty());
    CHECK(s.item(125).itemId() == 7 && s.item(5).isEmpty());
    auto l = describeChanges(start, s);
    CHECK(l.size() == 1 && l[0].find("Bag rearranged") == 0);
    sortBag(s, true);
    for (int i = 0; i < 2; i++) CHECK(game::strings().items[s.item(i).itemId()] <= game::strings().items[s.item(i + 1).itemId()]);
    int moved = s.item(0).itemId();
    swapSlots(s, 0, 129);
    CHECK(s.item(0).isEmpty() && s.item(129).itemId() == moved);
    CHECK(throws([&] { swapSlots(s, 0, 130); }));

    std::string text = exportBag(start);
    CHECK(countBag(text) == 4);
    CHECK(importBag(s, text) == 0);
    auto bag = [](SaveFile& f) {
        auto p = f.data().begin() + f.layout().inventoryOffset;
        return std::vector<uint8_t>(p, p + SaveLayout::InventoryCount * Item::SIZE);
    };
    CHECK(bag(s) == bag(start));
    // A damaged file must not touch the bag.
    for (auto& bad : {std::string("hello"), text + "3 00000001\n", text + "130 00000001 1\n", text + "5 00000001 1\n",
                      text + "6 00000000 1\n", text + "6 00000001 256\n"}) {
        CHECK(throws([&] { importBag(s, bad); }));
        CHECK(bag(s) == bag(start));
    }
    // Items the game version of this save doesn't have are left out.
    int newItem = 0;
    for (int i = 1; i < 6000 && !newItem; i++)
        if (game::newIn300("item", i) && !game::english().items[i].empty()) newItem = i;
    CHECK(newItem != 0);
    s.item(40).set((uint16_t)newItem, 1);
    auto old = emptySave(SaveLayout::Version381);
    CHECK(importBag(old, exportBag(s)) == 1);
    CHECK(old.item(5).itemId() == 404 && old.item(40).isEmpty());
}

static void testEditHistory() {
    auto s = emptySave(SaveLayout::Version600);
    EditHistory h;
    h.reset(s);
    CHECK(!h.record(s, "nothing") && !h.canUndo() && h.undo(s).empty() && h.redo(s).empty());
    auto a = s.data();
    s.setLifeCoins(5);
    CHECK(h.record(s, "Life Coins"));
    auto b = s.data();
    s.catalogue().unlockAll(CatalogueType::Pokedex);
    s.catalogue().unlockAll(CatalogueType::Habitats);
    CHECK(h.record(s, "Unlock"));
    auto c = s.data();
    CHECK(h.undo(s) == "Unlock" && s.data() == b);
    CHECK(h.undo(s) == "Life Coins" && s.data() == a && !h.canUndo() && !s.isEdited());
    CHECK(h.redo(s) == "Life Coins" && s.data() == b);
    CHECK(h.redo(s) == "Unlock" && s.data() == c && !h.canRedo());
    h.undo(s);
    for (int i = 6; i < 300; i++) {
        s.setLifeCoins(i);
        CHECK(h.record(s, "Life Coins", "coins"));
        CHECK(!h.canRedo());
    }
    CHECK(h.undo(s) == "Life Coins" && s.data() == b);
    h.redo(s);
    CHECK(s.lifeCoins() == 299);
    s.setLifeCoins(300);  // a value changed after a redo is a step of its own
    h.record(s, "Life Coins", "coins");
    h.undo(s);
    CHECK(s.lifeCoins() == 299);
    for (int i = 0; i < 300; i++) {
        s.setLifeCoins(1000 + i);
        h.record(s, "step");
    }
    int steps = 0;
    while (h.canUndo()) h.undo(s), steps++;
    CHECK(steps == (int)EditHistory::MaxSteps);
}

static void testPhotos() {
    // Two photos, the second with an EXIF preview inside, an empty slot between them, and a cut-off one.
    Jpeg one = {0xFF, 0xD8, 0xFF, 0xDA, 0, 2, 1, 0xFF, 0, 2, 0xFF, 0xD0, 3, 0xFF, 0xD9};
    Jpeg two = {0xFF, 0xD8, 0xFF, 0xE1, 0, 8, 0xFF, 0xD8, 0xFF, 0xFF, 0xD9, 0, 0xFF, 0xDA, 0, 2, 7, 0xFF, 0xD9};
    constexpr size_t slot = 0x3E800, start = 0x3FFFE;  // the first mark straddles two pieces of the stream
    std::vector<uint8_t> raw(start + 4 * slot + 50, 0);
    std::copy(one.begin(), one.end(), raw.begin() + start);
    std::copy(two.begin(), two.end(), raw.begin() + start + 2 * slot);
    std::copy(one.begin(), one.end() - 2, raw.begin() + start + 3 * slot);
    auto z = zlibCompress(raw.data(), raw.size(), 1);
    std::vector<uint8_t> f(0x40, 0);
    f.insert(f.end(), z.begin(), z.end());
    wr32(&f[0], SaveFile::Magic);
    wr32(&f[0x10], (uint32_t)f.size());
    f.insert(f.end(), 100, 0xEE);  // unused space after the stream
    std::string path = "host_build/photos.bin";
    CHECK(fsutil::writeFile(path, f));
    CHECK((readPhotos(path) == std::vector<Jpeg>{one, two}));
    f.resize(0x40 + z.size() / 2);
    fsutil::writeFile(path, f);
    CHECK(throws([&] { readPhotos(path); }));
    f[0] = 0;
    fsutil::writeFile(path, f);
    CHECK(throws([&] { readPhotos(path); }));
    CHECK(throws([&] { readPhotos("host_build/none.bin"); }));
}

int main() {
    res::setRoot("romfs");
    testItems();
    testStrings();
    testLifeCoins();
    testNameAndInventoryRoundTrip();
    testAbilitiesFlagsCatalogue();
    testVersion300();
    testCollection();
    testQuests();
    testAccessories();
    testDescribeChanges();
    testUpgrades();
    testForgetAndLock();
    testResidentGifts();
    testBagTools();
    testEditHistory();
    testPhotos();
    testRejects();
    testSessionBackupRestore();
    testZip();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
