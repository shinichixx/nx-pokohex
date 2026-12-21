// Host unit tests for the save core. Mirrors PokoHex.Tests where possible.
#include <cassert>
#include <cstdio>
#include <functional>
#include <string>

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
        CHECK(s.items.size() == 4600);
        CHECK(s.itemSource.size() == 3586);
    }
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
    auto e = catalogueinfo::entries(CatalogueType::Crafting);
    CHECK(c.state(CatalogueType::Crafting, e.back().value) == 2);
    CHECK(c.unlockAll(CatalogueType::Pokedex) > 0);
    CHECK(c.unlockAll(CatalogueType::Habitats) > 0);
    CHECK(c.unlockAll(CatalogueType::Cooking) > 0);
    auto r = SaveFile::read(s.write());
    auto rc = r.catalogue();
    for (auto& x : catalogueinfo::entries(CatalogueType::Cooking)) CHECK(rc.state(CatalogueType::Cooking, x.value) == 2);
    printf("  catalogue sizes: dex %zu, habitats %zu, crafting %zu, cooking %zu\n",
           catalogueinfo::entries(CatalogueType::Pokedex).size(), catalogueinfo::entries(CatalogueType::Habitats).size(),
           e.size(), catalogueinfo::entries(CatalogueType::Cooking).size());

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

int main() {
    res::setRoot("romfs");
    testItems();
    testStrings();
    testLifeCoins();
    testNameAndInventoryRoundTrip();
    testAbilitiesFlagsCatalogue();
    testVersion300();
    testRejects();
    testSessionBackupRestore();
    testZip();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
