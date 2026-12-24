// Desktop harness: runs the real app against a synthetic save, renders screenshots,
// and exercises the full write/backup/restore flow. Not part of the Switch build.
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "../../app/app.h"
#include "../../core/resources.h"
#include "../../core/save.h"
#include "../../core/storage.h"
#include "../../core/zip.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../../third_party/stb_image_write.h"

using namespace app;
using namespace poko;

static std::string g_out = "host_out";

struct HostPlatform : Platform {
    App* app = nullptr;
    ui::Canvas* canvas = nullptr;
    std::deque<std::string> answers;
    int stamp = 0;
    std::vector<SaveSource> scan() override {
        std::vector<SaveSource> v;
        SaveSource a;
        a.kind = SaveSource::Console;
        a.title = "Trainer";
        a.detail = "Console save  ·  Pokopia  ·  0100F4300BF2C000";
        a.key = "0100F4300BF2C000_Trainer";
        a.path = g_out + "/console_save";
        v.push_back(a);
        SaveSource b;
        b.kind = SaveSource::Folder;
        b.title = "JKSV / Pokemon Pokopia / Trainer - 2026-12-18";
        b.detail = "sdmc:/JKSV/Pokemon Pokopia/Trainer - 2026-12-18";
        b.key = "jksv_Trainer - 2026-12-18";
        b.path = g_out + "/jksv_save";
        v.push_back(b);
        SaveSource z;
        z.kind = SaveSource::Zip;
        z.title = "JKSV / Pokemon Pokopia / Trainer - 2026-12-19.zip";
        z.detail = "sdmc:/JKSV/Pokemon Pokopia/Trainer - 2026-12-19.zip";
        z.key = "zip_JKSV_Pokemon_Pokopia_Trainer_-_2026-12-19";
        z.path = g_out + "/jksv.zip";
        v.push_back(z);
        return v;
    }
    std::string zipPath;
    bool finalize(std::string& err) override { return zipPath.empty() || zipRepackSave(zipPath, g_out + "/zip_work", err); }
    bool mount(const SaveSource& s, std::string& root, std::string& err) override {
        zipPath.clear();
        if (s.kind == SaveSource::Zip) {
            if (!zipExtractSave(s.path, g_out + "/zip_work", root, err)) return false;
            zipPath = s.path;
            return true;
        }
        root = s.path;
        if (!fsutil::isDir(root)) {
            err = "missing";
            return false;
        }
        return true;
    }
    bool commit() override { return true; }
    void unmount() override {
        if (!zipPath.empty()) fsutil::removeTree(g_out + "/zip_work", false);
        zipPath.clear();
    }
    bool keyboard(const std::string& header, const std::string&, bool, int, std::string& out) override {
        if (answers.empty()) return false;
        out = answers.front();
        answers.pop_front();
        printf("  [keyboard] %s -> %s\n", header.c_str(), out.c_str());
        return true;
    }
    std::string backupBase() override { return g_out + "/backups"; }
    std::string timestamp() override {
        char b[64];
        snprintf(b, sizeof b, "2026-12-20_02-%02d-%02d", 10 + stamp / 60, stamp % 60);
        stamp++;
        return b;
    }
    void present() override {}
    bool dark = false;
    bool darkTheme() override { return dark; }
    std::string about() override { return "host"; }
};

static std::vector<uint8_t> makeSave(const SaveLayout& L) {
    std::vector<uint8_t> raw(L.dataSize, 0);
    for (int i = 0; i < 9; i++) memcpy(&raw[L.playerNameOffset + i * 25], "Trainer", 7);
    wr32(&raw[L.lifeCoinsOffset], 48250);
    // A believable bag
    int items[][2] = {{404, 12}, {1419, 3}, {1510, 1}, {2340, 60}, {6, 99}, {7, 45}, {8, 20},  {14, 8},   {20, 5},
                      {610, 1},  {611, 2},  {900, 4},  {1200, 1}, {1300, 7}, {1700, 1}, {2000, 2}, {2100, 15}, {2500, 1},
                      {3000, 3}, {3100, 9}, {3333, 1}, {800, 30}, {801, 12}, {1000, 1}, {1001, 1}, {1100, 2}};
    int n = 0;
    for (auto& it : items) {
        int slot = n < 26 ? n * 3 % 120 : n;
        uint8_t* p = &raw[L.inventoryOffset + slot * 5];
        wr32(p, (uint32_t)it[0]);
        p[4] = (uint8_t)it[1];
        n++;
    }
    // Secondary bar
    for (int k = 0; k < 4; k++) {
        uint8_t* p = &raw[L.inventoryOffset + (120 + k) * 5];
        wr32(p, (uint32_t)(410 + k * 3));
        p[4] = (uint8_t)(k + 1);
    }
    // Residents with homes in a few areas
    GameStrings en("en");
    int placed = 0;
    for (int i = 1; i < 1050 && placed < 34; i++) {
        if ((size_t)i >= en.villagers.size() || en.villagers[i].empty()) continue;
        if (i % 7 != 0 && placed > 4) continue;
        uint8_t* v = &raw[i * 374];
        v[1] = 1;
        v[5] = (uint8_t)i;
        wr16(v + 0x11, (uint16_t)((placed * 37) % 171));
        wr16(v + 0x13, (uint16_t)(placed * 3));
        v[0x15] = (uint8_t)(placed % 4);
        v[0xC4] = placed % 3 == 0;
        uint8_t* h = &raw[L.villagerHomeOffset + i * 21];
        h[0] = 1;
        wr16(h + 1, (uint16_t)(100 + placed));
        h[3] = (uint8_t)(1 + placed % 3);
        wr16(h + 6, (uint16_t)(placed * 2));
        placed++;
    }
    // Some moves/reactions learned, a few catalogue entries
    uint8_t* ab = &raw[L.playerAbilitiesOffset];
    for (int s : {1, 2, 3, 5}) ab[s * 8 + 4] = 1, wr32(ab + s * 8, (uint32_t)(s * 413));
    ab[64 * 8 + 0] = 1;
    ab[64 * 8 + 1] = 2;
    ab[64 * 8 + 2] = 3;
    ab[64 * 8 + 3] = 5;
    for (int r = 6; r < 30; r += 2) ab[64 * 8 + 8 + r] = 1;
    uint8_t* ff = &raw[L.functionFlagsOffset];
    ff[0] = 0x88;  // flags 3, 7
    ff[9] |= 1;    // food boost Cut
    for (int d = 1; d < 120; d += 3) raw[L.pokedexOffset + d] = (d % 2) ? 3 : 8;
    for (int r = 1; r < 400; r += 2) raw[L.recipeOffset + r * 6 + 4] = 2;
    // Quests: some done, a few in progress, the rest not started
    for (auto& q : questinfo::all()) {
        if (q.id >= L.questCount) continue;
        int off = q.id > 1000 ? L.questDlc2Offset + 2 * (q.id - 1000) : q.id > 800 ? L.questDlc1Offset + 2 * (q.id - 800) : L.questOffset + 2 * q.id;
        raw[off] = q.id < 40 ? 4 : q.id < 46 ? 3 : 1;
    }
    auto z = zlibCompress(raw.data(), raw.size(), 6);
    std::vector<uint8_t> f(0x130, 0);
    f.insert(f.end(), z.begin(), z.end());
    wr32(&f[0], SaveFile::Magic);
    wr32(&f[4], L.version);
    wr32(&f[8], 0x40001);
    wr32(&f[0x10], (uint32_t)f.size());
    for (int i = 0x14; i < 0x130; i++) f[i] = (uint8_t)(i * 7);
    return f;
}

static void makeFolder(const std::string& root, const std::vector<uint8_t>& common) {
    fsutil::removeTree(root, false);
    fsutil::mkdirs(root + "/G00");
    fsutil::mkdirs(root + "/S00");
    fsutil::writeFile(root + "/G00/CMNDAT.BIN", common);
    fsutil::writeFile(root + "/G00/STGDAT01.BIN", std::vector<uint8_t>(200000, 3));
    fsutil::writeFile(root + "/G00/STGDAT02.BIN", std::vector<uint8_t>(150000, 4));
    fsutil::writeFile(root + "/G00/SCSHDAT.BIN", std::vector<uint8_t>(9000, 5));
    fsutil::writeFile(root + "/S00/SYSTEM.BIN", std::vector<uint8_t>(4096, 6));
}

// A photo file like the game's: JPEGs in slots of a fixed size inside a zlib stream.
static std::vector<uint8_t> makePhotos(std::vector<std::vector<uint8_t>>& photos) {
    const int W = 1920, H = 1080;
    const ui::Color skies[] = {ui::rgb(0x8FD3FF), ui::rgb(0xFFB27A), ui::rgb(0x23305F), ui::rgb(0x9BE7E0), ui::rgb(0xC7B8FF)};
    std::vector<uint32_t> px((size_t)W * H);
    ui::Canvas c;
    c.attach(px.data(), W, H, W);
    std::vector<uint8_t> raw;
    for (int i = 0; i < 5; i++) {
        c.vgradient(0, 0, W, H, skies[i], ui::rgb(0xFFFFFF));
        c.circle(300.0f + i * 300, 260, 90, ui::rgb(0xFFF3C4));
        c.circle(500, 1700, 1000, ui::rgb(0x7CCF6B));
        c.circle(1500, 1800, 1050, ui::rgb(0x4DA854));
        photos.emplace_back();
        stbi_write_jpg_to_func([](void* out, void* d, int n) { ((std::vector<uint8_t>*)out)->insert(((std::vector<uint8_t>*)out)->end(), (uint8_t*)d, (uint8_t*)d + n); },
                               &photos.back(), W, H, 4, px.data(), 80);
        raw.resize(64 + (size_t)i * 0x3E800);
        raw.insert(raw.end(), photos.back().begin(), photos.back().end());
    }
    raw.resize(64 + 6 * 0x3E800);
    auto z = zlibCompress(raw.data(), raw.size(), 1);
    std::vector<uint8_t> f(0x40, 0);
    f.insert(f.end(), z.begin(), z.end());
    wr32(&f[0], SaveFile::Magic);
    wr32(&f[0x10], (uint32_t)f.size());
    return f;
}

int main(int argc, char** argv) {
    bool shots = false, dark = false;  // --shots writes a picture of each step, --dark uses the dark theme
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--shots") shots = true;
        if (std::string(argv[i]) == "--dark") dark = true;
    }
    res::setRoot("romfs");
    fsutil::removeTree(g_out, false);
    fsutil::mkdirs(g_out + "/shots");
    auto save = makeSave(SaveLayout::Version381);
    auto save300 = makeSave(SaveLayout::Version600);
    makeFolder(g_out + "/console_save", save);
    makeFolder(g_out + "/jksv_save", save300);
    std::vector<std::vector<uint8_t>> photos;
    fsutil::writeFile(g_out + "/jksv_save/G00/SCSHDAT.BIN", makePhotos(photos));
    {
        std::vector<ZipEntry> ents;
        for (auto& rel : fsutil::listFiles(g_out + "/jksv_save")) {
            ZipEntry e;
            e.name = rel;
            e.modTime = 0x5A20;
            e.modDate = 0x5D93;
            fsutil::readFile(g_out + "/jksv_save/" + rel, e.data);
            ents.push_back(e);
        }
        std::string zerr;
        if (!zipWrite(g_out + "/jksv.zip", ents, zerr)) fprintf(stderr, "zip fixture: %s\n", zerr.c_str());
    }

    ui::Fonts fonts;
    if (!fonts.addFaceFile("romfs/font/Inter-Regular.otf") || !fonts.setBoldFile("romfs/font/Inter-SemiBold.otf")) {
        fprintf(stderr, "Inter missing\n");
        return 1;
    }
    if (!fonts.addFaceFile("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 0)) {
        fprintf(stderr, "font missing\n");
        return 1;
    }
    std::vector<uint32_t> fb(1280 * 720);
    ui::Canvas canvas;
    canvas.attach(fb.data(), 1280, 720, 1280);
    HostPlatform plat;
    plat.dark = dark;
    App a(plat, fonts);
    plat.app = &a;
    plat.canvas = &canvas;

    int shot = 0;
    auto frame = [&](uint32_t btn) {
        Input in;
        in.pressed = btn;
        a.update(in);
        if (a.dirty) a.draw(canvas);  // as on the Switch
    };
    auto snap = [&](const char* name) {
        a.draw(canvas);
        if (!shots) return;
        char path[256];
        snprintf(path, sizeof path, "%s/shots/%02d_%s.png", g_out.c_str(), shot++, name);
        stbi_write_png(path, 1280, 720, 4, fb.data(), 1280 * 4);
    };
    auto press = [&](uint32_t btn, int times = 1) {
        for (int i = 0; i < times; i++) frame(btn);
    };

    frame(0);  // scan
    snap("sources");
    press(BtnA);  // open console save
    // let toast expire
    for (int i = 0; i < 260; i++) frame(0);
    snap("player_sidebar");
    press(BtnA);
    snap("player");
    // Rename + coins
    plat.answers = {"Poko Fan", "123456"};
    press(BtnA);
    press(BtnDown);
    press(BtnA);
    for (int i = 0; i < 260; i++) frame(0);
    press(BtnB);
    press(BtnDown);  // Bag
    press(BtnA);
    press(BtnRight, 3);
    snap("bag");
    press(BtnA);  // slot editor on slot 4 (item 1419?)
    snap("slot_editor");
    press(BtnB);
    // Put an item into an empty slot via picker
    press(BtnRight);
    press(BtnA);
    press(BtnA);  // open picker
    snap("item_picker");
    plat.answers = {"berry"};
    press(BtnY);
    snap("item_picker_search");
    press(BtnA);
    press(BtnDown);
    press(BtnRight, 4);
    for (int i = 0; i < 260; i++) frame(0);
    snap("slot_editor_new_item");
    press(BtnB);
    press(BtnX);
    snap("secondary_bar");
    press(BtnX);
    press(BtnB);
    press(BtnDown);  // Residents
    press(BtnA);
    snap("residents");
    press(BtnDown, 2);
    press(BtnA);
    snap("resident_editor");
    press(BtnRight, 5);
    press(BtnDown);
    press(BtnA);
    press(BtnB);
    press(BtnB);
    press(BtnDown);  // Moves
    press(BtnA);
    press(BtnDown, 2);
    snap("moves");
    press(BtnA);
    snap("move_actions");
    press(BtnB);
    press(BtnX);
    press(BtnA);  // learn all
    for (int i = 0; i < 260; i++) frame(0);
    snap("moves_all_learned");
    press(BtnB);
    press(BtnDown);  // Reactions
    press(BtnA);
    press(BtnDown, 3);
    snap("reactions");
    press(BtnB);
    press(BtnDown);  // Upgrades
    press(BtnA);
    snap("upgrades_201");
    press(BtnB);
    press(BtnDown);  // Catalogue
    press(BtnA);
    snap("catalogue_pokedex");
    press(BtnR, 2);
    snap("catalogue_crafting");
    press(BtnX);
    snap("confirm_learn_all");
    press(BtnA);
    for (int i = 0; i < 260; i++) frame(0);
    press(BtnL, 2);
    press(BtnB);
    press(BtnDown, 4);  // Flags, past Collection, Photos and Quests
    press(BtnA);
    snap("flags");
    press(BtnDown, 3);
    press(BtnA);
    press(BtnB);
    press(BtnDown);  // Save
    press(BtnA);
    snap("save_section");
    press(BtnA);  // write
    snap("confirm_write");
    press(BtnA);
    for (int i = 0; i < 30; i++) frame(0);
    snap("after_write");
    for (int i = 0; i < 260; i++) frame(0);

    // ---- verify what was written
    int fails = 0;
    auto check = [&](bool c, const char* what) {
        printf("  %s %s\n", c ? "ok  " : "FAIL", what);
        if (!c) fails++;
    };
    auto written = SaveSession::open(g_out + "/console_save");
    SaveFile& s = written.common();
    check(s.playerName() == "Poko Fan", "player name written");
    check(s.lifeCoins() == 123456, "life coins written");
    auto ab = s.abilities();
    bool allMoves = true;
    for (int i = 0; i < 14; i++)
        if (Skill::isPublic(i) && !ab.isSkillLearned(i)) allMoves = false;
    check(allMoves, "all moves learned");
    auto cat = s.catalogue();
    bool allRecipes = true;
    for (auto& e : cat.entries(CatalogueType::Crafting))
        if (cat.state(CatalogueType::Crafting, e.value) != 2) allRecipes = false;
    check(allRecipes, "all recipes learned");
    // Untouched files identical
    std::vector<uint8_t> st;
    fsutil::readFile(g_out + "/console_save/G00/STGDAT01.BIN", st);
    check(st == std::vector<uint8_t>(200000, 3), "stage file untouched");
    auto backups = fsutil::listDirs(g_out + "/backups/0100F4300BF2C000_Trainer");
    check(backups.size() == 1, "one backup created");
    std::vector<uint8_t> bk;
    if (!backups.empty()) fsutil::readFile(g_out + "/backups/0100F4300BF2C000_Trainer/" + backups[0] + "/G00/CMNDAT.BIN", bk);
    check(bk == save, "backup holds the original CMNDAT");
    std::vector<uint8_t> cur;
    fsutil::readFile(g_out + "/console_save/G00/CMNDAT.BIN", cur);
    check(memcmp(cur.data() + 0x14, save.data() + 0x14, 0x130 - 0x14) == 0, "header bytes preserved");

    // ---- restore flow through the UI
    press(BtnDown, 3);  // to first backup row
    snap("backups_list");
    press(BtnA);
    snap("confirm_restore");
    press(BtnA);
    for (int i = 0; i < 30; i++) frame(0);
    snap("after_restore");
    std::vector<uint8_t> restored;
    fsutil::readFile(g_out + "/console_save/G00/CMNDAT.BIN", restored);
    check(restored == save, "restore brought back the original save");
    auto after = fsutil::listDirs(g_out + "/backups/0100F4300BF2C000_Trainer");
    check(after.size() == 2, "safety backup made before restore");
    // ---- JKSV zip flow: open zip, edit coins, write, check the zip
    press(BtnB);           // leave content
    press(BtnB);           // close save -> sources (no edits pending)
    press(BtnDown, 2);     // third source = zip
    snap("sources_with_zip");
    press(BtnA);
    for (int i = 0; i < 260; i++) frame(0);
    press(BtnA);           // player content
    press(BtnDown);        // Life Coins
    plat.answers = {"777777"};
    press(BtnA);
    press(BtnB);
    press(BtnUp);          // to Save & Backups (wraps from Player)
    press(BtnA);
    press(BtnA);           // write
    snap("confirm_write_zip");
    press(BtnA);
    for (int i = 0; i < 30; i++) frame(0);
    snap("after_write_zip");
    {
        std::vector<ZipEntry> ze;
        std::string zerr;
        bool okz = zipRead(g_out + "/jksv.zip", ze, zerr);
        check(okz, "zip still readable after write");
        bool coins = false, stage = false;
        for (auto& e : ze) {
            if (e.name == "G00/CMNDAT.BIN") coins = SaveFile::read(e.data).lifeCoins() == 777777;
            if (e.name == "G00/STGDAT01.BIN") stage = e.data == std::vector<uint8_t>(200000, 3);
        }
        check(coins, "zip holds the edited CMNDAT");
        check(stage, "other files in the zip unchanged");
        check(ze.size() == 5 && ze[0].modDate == 0x5D93, "zip keeps entry list and dates");
        auto zb = fsutil::listDirs(g_out + "/backups/zip_JKSV_Pokemon_Pokopia_Trainer_-_2026-12-19");
        check(zb.size() == 1, "backup made before writing the zip");
    }
    // ---- 3.0.0 save: collection, quests and accessories, with the backup warning
    for (int i = 0; i < 260; i++) frame(0);
    press(BtnB);
    press(BtnB);           // close save -> sources
    press(BtnUp);          // second source = folder with the 3.0.0 save
    press(BtnA);
    for (int i = 0; i < 260; i++) frame(0);
    press(BtnDown, 2);     // Residents
    press(BtnA);
    press(BtnA);           // first resident
    press(BtnDown, 2);
    snap("resident_editor_300");
    press(BtnA);           // accessories
    snap("accessories");
    press(BtnA);           // first slot
    press(BtnDown);
    snap("accessory_picker");
    press(BtnA);
    snap("accessory_caution");
    std::string bdir = g_out + "/backups/jksv_Trainer - 2026-12-18";
    check(fsutil::listDirs(bdir).empty(), "nothing backed up before the choice");
    check(!a.session()->isEdited(), "nothing edited before the warning is accepted");
    press(BtnA);           // back up and continue
    check(fsutil::listDirs(bdir).size() == 1, "the warning makes a backup");
    check(a.session()->isEdited(), "accessory set after the warning");
    for (int i = 0; i < 260; i++) frame(0);
    snap("accessories_after");
    press(BtnB, 3);
    press(BtnDown, 4);     // Catalogue
    press(BtnDown);        // Collection
    press(BtnA);
    press(BtnA);           // first outfit
    for (int i = 0; i < 260; i++) frame(0);
    snap("collection_outfits");
    press(BtnR, 2);
    snap("collection_records");
    press(BtnR, 5);
    snap("collection_wraps_to_outfits");
    press(BtnR);
    press(BtnX);
    press(BtnA);           // all hairstyles
    press(BtnB);
    press(BtnDown, 2);     // Quests, past Photos
    press(BtnA);
    for (int i = 0; i < 260; i++) frame(0);
    snap("quests");
    press(BtnX);           // in progress only
    snap("quests_in_progress");
    press(BtnA);
    snap("quest_menu");
    press(BtnA);
    snap("quest_caution");
    check(a.session()->common().questState(40) == 3, "quest untouched before the warning is accepted");
    press(BtnB);
    check(a.session()->common().questState(40) == 3, "cancelling the warning changes nothing");
    press(BtnA);
    press(BtnA);
    press(BtnDown);
    press(BtnA);           // continue without another backup
    check(a.session()->common().questState(40) == 4, "quest completed after the warning");
    press(BtnA);           // next quest: no second warning
    press(BtnA);
    check(a.session()->common().questState(41) == 4, "warning is only shown once per save");
    press(BtnPlus);
    snap("review_changes");
    press(BtnA);
    for (int i = 0; i < 260; i++) frame(0);
    {
        auto w = SaveSession::open(g_out + "/jksv_save");
        auto c3 = w.common().catalogue();
        check(c3.count(CatalogueType::Outfits) == 1, "outfit written");
        check(c3.count(CatalogueType::Hairstyles) == (int)c3.entries(CatalogueType::Hairstyles).size(), "all hairstyles written");
        check(w.common().questState(40) == 4 && w.common().questState(42) == 3, "quest states written");
        check(fsutil::listDirs(bdir).size() == 2, "backup made before writing");
    }
    // ---- bag tools, wheels, upgrades, taking things back, photos and undo on the 3.0.0 save (Quests is open)
    auto rest = [&] { for (int i = 0; i < 260; i++) frame(0); };
    auto save3 = [&]() -> SaveFile& { return a.session()->common(); };
    press(BtnZR, 4);       // Bag
    press(BtnR);
    snap("bag_tools");
    int first = save3().item(0).itemId(), fifth = save3().item(4).itemId();
    press(BtnA);           // move this item
    press(BtnRight, 4);
    snap("bag_moving");
    press(BtnB);
    check(save3().item(0).itemId() == first, "cancelling a move puts the item back");
    press(BtnLeft, 4);
    press(BtnR);
    press(BtnA);
    press(BtnRight, 4);
    press(BtnA);
    check(save3().item(4).itemId() == first && save3().item(0).itemId() == fifth, "item moved to another slot");
    press(BtnR);
    press(BtnDown, 2);
    press(BtnA);           // sort by name
    rest();
    snap("bag_sorted");
    auto bagBytes = [&] {
        auto p = save3().data().begin() + save3().layout().inventoryOffset;
        return std::vector<uint8_t>(p, p + SaveLayout::InventoryCount * Item::SIZE);
    };
    auto sorted = bagBytes();
    plat.answers = {"Trip: north"};
    press(BtnR);
    press(BtnDown, 3);
    press(BtnA);
    check(fsutil::exists(g_out + "/bags/Trip_ north.txt"), "bag saved to a file");
    fsutil::writeFile(g_out + "/bags/Broken.txt", {'x'});
    rest();
    press(BtnY);
    press(BtnA);           // clear the slot
    press(BtnR);
    press(BtnDown, 5);
    snap("bag_tools_saved");
    press(BtnA);
    snap("bag_saved_menu");
    press(BtnA);
    check(bagBytes() == sorted, "saved bag loaded again");
    press(BtnR);
    press(BtnDown, 4);
    press(BtnA);           // the damaged file: only deleting is offered
    press(BtnA);
    press(BtnA);
    check(!fsutil::exists(g_out + "/bags/Broken.txt") && bagBytes() == sorted, "damaged bag file only deleted");
    rest();

    press(BtnZR);          // Residents
    auto beforeGifts = save3().data();
    press(BtnA);
    press(BtnDown, 3);     // thank points
    press(BtnR);
    snap("gift_caution");
    check(save3().data() == beforeGifts, "gifts untouched before the warning is accepted");
    press(BtnDown);
    press(BtnA);
    press(BtnR);
    press(BtnDown);
    press(BtnRight);
    rest();
    snap("resident_gifts");
    press(BtnB);
    press(BtnLS);
    snap("undo_toast");
    press(BtnLS);
    rest();

    press(BtnZR);          // Moves
    press(BtnA);
    snap("move_menu_forget");
    press(BtnDown, 1);
    press(BtnA);
    check(!save3().abilities().isSkillLearned(1) && save3().abilities().skillSlot(0) == 0, "move forgotten and off the wheel");
    press(BtnR);
    press(BtnRight, 1);
    rest();
    snap("move_wheel");
    press(BtnX);
    press(BtnRight);
    press(BtnDown, 2);
    snap("move_wheel_moving");
    press(BtnA);
    check(save3().abilities().skillSlot(1) == 0 && save3().abilities().skillSlot(4) == 2, "move put in another wheel slot");
    press(BtnUp);
    press(BtnA);
    snap("move_wheel_picker");
    press(BtnDown);
    press(BtnA);
    check(save3().abilities().skillSlot(3) != 0, "move chosen for a wheel slot");

    press(BtnZR);          // Reactions
    press(BtnA);           // the first one was learned
    check(!save3().abilities().reaction(6).learned(), "reaction forgotten");
    press(BtnA);
    check(save3().abilities().reactionSlot(0) == 6, "reaction learned again and on the wheel");
    press(BtnX);
    press(BtnA);           // learn all
    rest();
    press(BtnR);
    press(BtnRight, 2);
    snap("reaction_wheel");
    int moved = save3().abilities().reactionSlot(2);
    press(BtnX);
    press(BtnDown);
    press(BtnRight);
    snap("reaction_wheel_moving");
    press(BtnA);
    check(save3().abilities().reactionSlot(9) == moved, "reactions swapped on the wheel");

    press(BtnZR);          // Upgrades
    press(BtnRight, 2);
    check(upgradeLevel(save3(), upgradeinfo::Group::Bag) == 2, "bag size set");
    press(BtnDown, 4);     // Paint patterns
    press(BtnA);
    check(save3().flags().get(77) && save3().flags().get(79), "an upgrade brings what it needs");
    snap("upgrades");
    press(BtnRight);
    snap("upgrades_pc");
    press(BtnZR, 2);       // Collection, on hairstyles
    press(BtnL);
    press(BtnA);           // the outfit bought before is locked again
    check(save3().catalogue().count(CatalogueType::Outfits) == 0, "outfit locked again");
    press(BtnLS);
    check(save3().catalogue().count(CatalogueType::Outfits) == 1, "undo brings it back");
    snap("collection_undo");
    press(BtnRS);
    check(save3().catalogue().count(CatalogueType::Outfits) == 0, "redo takes it away again");
    rest();

    auto beforePhotos = save3().data();
    press(BtnB);
    press(BtnDown);        // Photos
    snap("photos_closed");
    press(BtnA);
    for (int i = 0; i < 8; i++) frame(0);
    press(BtnRight);
    press(BtnA);
    snap("photo_viewer");
    press(BtnX);
    snap("photo_viewer_saved");
    press(BtnB);
    rest();
    snap("photos");
    auto exported = [&] { return fsutil::listFiles(g_out + "/photos"); };
    std::vector<uint8_t> jpg;
    check(exported().size() == 1 && fsutil::readFile(g_out + "/photos/" + exported()[0], jpg) && jpg == photos[1], "photo exported as it is in the save");
    press(BtnX);
    rest();
    check(exported().size() == photos.size(), "all photos exported, none twice");
    check(save3().data() == beforePhotos, "photos leave the save alone");
    press(BtnZR);          // Quests
    int steps = 0;
    while (a.session()->isEdited() && steps < 100) press(BtnLS), steps++;
    printf("  %d steps undone\n", steps);
    check(!a.session()->isEdited(), "undo goes all the way back");
    press(BtnRS, steps);
    check(save3().data() == beforePhotos, "redo brings everything again");
    press(BtnLS, steps);
    rest();
    // ---- language: Left/Right must not switch it, only a choice from the list; it never touches the save
    press(BtnB);
    press(BtnZR, 3);       // Quests -> Flags, Save, Player
    press(BtnA);
    press(BtnDown, 2);
    press(BtnLeft);
    press(BtnRight, 2);
    check(game::languageIndex() == 0, "Left/Right leave the language alone");
    press(BtnA);
    snap("language_picker");
    press(BtnDown, 2);
    press(BtnA);
    check(game::languageIndex() == 2, "language picked from the list");
    check(!a.session()->isEdited(), "language is not part of the save");
    game::setLanguage(1);  // text the Latin font lacks comes from the fallback font
    a.refreshLists();
    press(BtnB);
    press(BtnDown, 9);
    snap("quests_japanese");
    press(BtnUp, 9);
    press(BtnA);
    game::setLanguage(2);
    a.refreshLists();
    press(BtnA);
    press(BtnUp, 2);
    press(BtnA);
    check(game::languageIndex() == 0, "back to English");
    snap("player_language");
    {
        std::vector<uint32_t> buf(64 * 64);
        ui::Canvas t;
        t.attach(buf.data(), 64, 64, 64);
        bool even = true;
        for (int h : {8, 10, 27, 28, 40}) {
            t.clear(ui::rgb(0));
            t.roundRect(2, 2, 60, h, h / 2.0f, ui::Color(255, 255, 255, 60));
            for (int y = 2; y < 2 + h; y++)
                for (int x = 2; x < 62; x++) even = even && (buf[y * 64 + x] & 0xFF) <= 60;
        }
        check(even, "see-through pills are drawn once per pixel");
    }
    {
        // Changing the system theme while the app is open repaints it in the other palette
        uint32_t before = fb[0];
        a.setDark(dark);
        check(!a.dirty, "same theme, nothing to repaint");
        a.setDark(!dark);
        check(a.dirty, "theme change asks for a repaint");
        a.draw(canvas);
        check(fb[0] != before, "theme change repaints the background");
    }
    printf("%s\n", fails ? "HOST FLOW FAILED" : "host flow passed");
    return fails ? 1 : 0;
}
