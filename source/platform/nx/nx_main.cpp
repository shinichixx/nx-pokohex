// Nintendo Switch entry point (libnx). Software-rendered UI on the system framebuffer.
#include <switch.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "../../app/app.h"
#include "../../core/resources.h"
#include "../../core/storage.h"
#include "../../core/zip.h"

using namespace app;

static const char* kMount = "pokosave";
static const char* kScanMount = "pokoscan";
static const char* kBase = "sdmc:/switch/PoKoHeX";

static std::string sanitize(const std::string& s) {
    std::string o;
    for (unsigned char ch : s) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.')
            o.push_back((char)ch);
        else if (ch == ' ')
            o.push_back('_');
        else if (ch < 0x80)
            o.push_back('_');
        // drop non-ASCII bytes
    }
    // Collapse runs of '_' so keys stay readable.
    std::string c;
    for (char ch : o)
        if (!(ch == '_' && !c.empty() && c.back() == '_')) c.push_back(ch);
    while (!c.empty() && c.back() == '_') c.pop_back();
    if (c.empty()) c = "user";
    return c;
}

static std::string hex16(u64 v) {
    char b[32];
    snprintf(b, sizeof b, "%016lX", (unsigned long)v);
    return b;
}

class NxPlatform : public Platform {
   public:
    Framebuffer fb{};
    App* app = nullptr;
    ui::Canvas canvas;
    bool mounted = false;
    bool mountedIsConsole = false;
    std::string zipPath;  // set while a JKSV zip is open
    std::string workDir() const { return std::string(kBase) + "/tmp/zip_work"; }

    std::string userName(AccountUid uid) {
        AccountProfile profile;
        std::string name = "User";
        if (R_SUCCEEDED(accountGetProfile(&profile, uid))) {
            AccountProfileBase base{};
            if (R_SUCCEEDED(accountProfileGet(&profile, nullptr, &base))) name = std::string(base.nickname, strnlen(base.nickname, sizeof base.nickname));
            accountProfileClose(&profile);
        }
        return name;
    }

    std::string titleName(u64 appId) {
        std::unique_ptr<NsApplicationControlData> ctrl(new NsApplicationControlData);
        u64 size = 0;
        if (R_FAILED(nsGetApplicationControlData(NsApplicationControlSource_Storage, appId, ctrl.get(), sizeof(NsApplicationControlData), &size)))
            return "";
        NacpLanguageEntry* lang = nullptr;
        if (R_FAILED(nacpGetLanguageEntry(&ctrl->nacp, &lang)) || !lang) return "";
        return std::string(lang->name, strnlen(lang->name, sizeof lang->name));
    }

    void scanZip(const std::string& path, const std::string& label, std::vector<SaveSource>& out) {
        std::vector<std::string> names;
        std::string err, prefix;
        if (!poko::zipList(path, names, err) || !poko::zipFindSaveRoot(names, prefix)) return;
        SaveSource s;
        s.kind = SaveSource::Zip;
        s.title = label;
        s.detail = path;
        std::string stem = label.size() > 4 ? label.substr(0, label.size() - 4) : label;  // drop ".zip"
        s.key = "zip_" + sanitize(stem);
        s.path = path;
        out.push_back(s);
    }

    void scanFolder(const std::string& root, const std::string& label, std::vector<SaveSource>& out) {
        if (!poko::looksLikePokopiaSave(root)) return;
        SaveSource s;
        s.kind = SaveSource::Folder;
        s.title = label;
        s.detail = root;
        s.key = "sd_" + sanitize(label);
        s.path = root;
        out.push_back(s);
    }

    std::vector<SaveSource> scan() override {
        std::vector<SaveSource> out;
        // 1) Account saves on the console: any title whose save holds G00/CMNDAT.BIN + S00.
        FsSaveDataInfoReader reader;
        if (R_SUCCEEDED(fsOpenSaveDataInfoReader(&reader, FsSaveDataSpaceId_User))) {
            std::vector<FsSaveDataInfo> infos;
            FsSaveDataInfo info;
            s64 total = 0;
            while (R_SUCCEEDED(fsSaveDataInfoReaderRead(&reader, &info, 1, &total)) && total > 0)
                if (info.save_data_type == FsSaveDataType_Account) infos.push_back(info);
            fsSaveDataInfoReaderClose(&reader);
            int i = 0;
            for (auto& in : infos) {
                if (app) {
                    app->setBusy("Checking saves " + std::to_string(++i) + "/" + std::to_string(infos.size()) + "...");
                }
                FsFileSystem fs;
                if (R_FAILED(fsOpen_SaveDataReadOnly(&fs, in.application_id, in.uid))) continue;
                if (fsdevMountDevice(kScanMount, fs) == -1) continue;
                bool hit = poko::looksLikePokopiaSave(std::string(kScanMount) + ":/");
                fsdevUnmountDevice(kScanMount);
                if (!hit) continue;
                SaveSource s;
                s.kind = SaveSource::Console;
                s.appId = in.application_id;
                memcpy(s.uid, &in.uid, sizeof s.uid);
                s.title = userName(in.uid);
                std::string tn = titleName(in.application_id);
                s.detail = "Console save  ·  " + (tn.empty() ? std::string("Pokopia") : tn) + "  ·  " + hex16(in.application_id);
                s.key = hex16(in.application_id) + "_" + sanitize(s.title);
                out.push_back(s);
            }
        }
        // 2) Folders on the SD card: our own drop folder, then JKSV backups.
        std::string drop = std::string(kBase) + "/saves";
        poko::fsutil::mkdirs(drop);
        for (auto& d : poko::fsutil::listDirs(drop)) scanFolder(drop + "/" + d, "PoKoHeX/saves/" + d, out);
        std::string jksv = "sdmc:/JKSV";
        for (auto& title : poko::fsutil::listDirs(jksv)) {
            std::string tdir = jksv + "/" + title;
            for (auto& b : poko::fsutil::listDirs(tdir)) scanFolder(tdir + "/" + b, "JKSV / " + title + " / " + b, out);
            for (auto& f : poko::fsutil::listFiles(tdir)) {
                if (f.find('/') != std::string::npos || f.size() < 5) continue;
                std::string ext = f.substr(f.size() - 4);
                if (ext != ".zip" && ext != ".ZIP") continue;
                if (app) app->setBusy("Checking JKSV zips: " + f);
                scanZip(tdir + "/" + f, "JKSV / " + title + " / " + f, out);
            }
        }
        return out;
    }

    bool mount(const SaveSource& src, std::string& root, std::string& err) override {
        unmount();
        if (src.kind == SaveSource::Folder) {
            root = src.path;
            mounted = true;
            mountedIsConsole = false;
            return true;
        }
        if (src.kind == SaveSource::Zip) {
            if (!poko::zipExtractSave(src.path, workDir(), root, err)) return false;
            zipPath = src.path;
            mounted = true;
            mountedIsConsole = false;
            return true;
        }
        AccountUid uid;
        memcpy(&uid, src.uid, sizeof uid);
        FsFileSystem fs;
        Result rc = fsOpen_SaveData(&fs, src.appId, uid);
        if (R_FAILED(rc)) {
            char b[96];
            snprintf(b, sizeof b, "Opening the save failed (0x%X). Close the game first if it's suspended.", rc);
            err = b;
            return false;
        }
        if (fsdevMountDevice(kMount, fs) == -1) {
            err = "Mounting the save failed.";
            return false;
        }
        root = std::string(kMount) + ":/";
        mounted = true;
        mountedIsConsole = true;
        return true;
    }

    bool commit() override {
        if (!mountedIsConsole) return true;
        return R_SUCCEEDED(fsdevCommitDevice(kMount));
    }

    bool finalize(std::string& err) override {
        if (zipPath.empty()) return true;
        return poko::zipRepackSave(zipPath, workDir(), err);
    }

    void unmount() override {
        if (mounted && mountedIsConsole) fsdevUnmountDevice(kMount);
        if (!zipPath.empty()) poko::fsutil::removeTree(workDir(), false);
        zipPath.clear();
        mounted = false;
        mountedIsConsole = false;
    }

    bool keyboard(const std::string& header, const std::string& initial, bool numeric, int maxChars, std::string& out) override {
        SwkbdConfig kbd;
        if (R_FAILED(swkbdCreate(&kbd, 0))) return false;
        swkbdConfigMakePresetDefault(&kbd);
        if (numeric) swkbdConfigSetType(&kbd, SwkbdType_NumPad);
        swkbdConfigSetHeaderText(&kbd, header.c_str());
        swkbdConfigSetGuideText(&kbd, header.c_str());
        swkbdConfigSetInitialText(&kbd, initial.c_str());
        swkbdConfigSetStringLenMax(&kbd, (u32)maxChars);
        char buf[512] = {0};
        Result rc = swkbdShow(&kbd, buf, sizeof buf);
        swkbdClose(&kbd);
        if (R_FAILED(rc)) return false;
        out = buf;
        if (app) app->dirty = true;
        return true;
    }

    std::string backupBase() override { return std::string(kBase) + "/backups"; }

    std::string timestamp() override {
        u64 t = 0;
        if (R_FAILED(timeGetCurrentTime(TimeType_LocalSystemClock, &t))) t = (u64)time(nullptr);
        time_t tt = (time_t)t;
        struct tm* tm = gmtime(&tt);
        char b[64];
        strftime(b, sizeof b, "%Y-%m-%d_%H-%M-%S", tm);
        return b;
    }

    void present() override {
        if (!app) return;
        u32 stride;
        uint32_t* px = (uint32_t*)framebufferBegin(&fb, &stride);
        canvas.attach(px, 1280, 720, (int)(stride / sizeof(uint32_t)));
        app->draw(canvas);
        framebufferEnd(&fb);
    }

    // The Switch's own Light/Dark setting (System Settings > Themes).
    bool darkTheme() override {
        ColorSetId id;
        return R_SUCCEEDED(setsysGetColorSetId(&id)) && id == ColorSetId_Dark;
    }

    std::string about() override { return "Switch"; }
};

int main(int, char**) {
    romfsInit();
    poko::res::setRoot("romfs:/");
    plInitialize(PlServiceType_User);
    if (R_FAILED(accountInitialize(AccountServiceType_Administrator))) accountInitialize(AccountServiceType_Application);
    nsInitialize();
    setsysInitialize();

    ui::Fonts fonts;
    // Inter for Latin text; the system fonts fill in everything it lacks (Japanese, Chinese, Korean).
    if (fonts.addFaceFile("romfs:/font/Inter-Regular.otf")) fonts.setBoldFile("romfs:/font/Inter-SemiBold.otf");
    PlSharedFontType order[] = {PlSharedFontType_Standard, PlSharedFontType_ChineseSimplified, PlSharedFontType_ExtChineseSimplified,
                                PlSharedFontType_ChineseTraditional, PlSharedFontType_KO, PlSharedFontType_NintendoExt};
    for (auto t : order) {
        PlFontData font;
        if (R_SUCCEEDED(plGetSharedFontByType(&font, t))) fonts.addFace((const uint8_t*)font.address, font.size);
    }

    NxPlatform plat;
    framebufferCreate(&plat.fb, nwindowGetDefault(), 1280, 720, PIXEL_FORMAT_RGBA_8888, 2);
    framebufferMakeLinear(&plat.fb);

    App app(plat, fonts);
    plat.app = &app;

    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeAny(&pad);

    struct Map {
        u64 nx;
        uint32_t btn;
        bool repeat;
    };
    const Map map[] = {
        {HidNpadButton_A, BtnA, false},          {HidNpadButton_B, BtnB, false},
        {HidNpadButton_X, BtnX, false},          {HidNpadButton_Y, BtnY, false},
        {HidNpadButton_L, BtnL, true},           {HidNpadButton_R, BtnR, true},
        {HidNpadButton_ZL, BtnZL, false},        {HidNpadButton_ZR, BtnZR, false},
        {HidNpadButton_Plus, BtnPlus, false},    {HidNpadButton_Minus, BtnMinus, false},
        {HidNpadButton_AnyUp, BtnUp, true},      {HidNpadButton_AnyDown, BtnDown, true},
        {HidNpadButton_AnyLeft, BtnLeft, true},  {HidNpadButton_AnyRight, BtnRight, true},
        {HidNpadButton_StickL, BtnLS, false},    {HidNpadButton_StickR, BtnRS, false},
    };
    constexpr int kMapped = sizeof map / sizeof *map;
    int heldFrames[kMapped] = {0};

    int themeFrames = 0;
    plat.present();
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        u64 held = padGetButtons(&pad);
        Input in;
        for (int i = 0; i < kMapped; i++) {
            if (down & map[i].nx) {
                in.pressed |= map[i].btn;
                heldFrames[i] = 1;
            } else if ((held & map[i].nx) && map[i].repeat) {
                heldFrames[i]++;
                if (heldFrames[i] > 20 && (heldFrames[i] - 20) % 4 == 0) in.pressed |= map[i].btn;
            } else {
                heldFrames[i] = 0;
            }
        }
        if (++themeFrames >= 60) {  // the theme can be changed from the HOME Menu while this runs
            themeFrames = 0;
            app.setDark(plat.darkTheme());
        }
        app.update(in);
        if (app.wantsQuit()) break;
        if (app.dirty) plat.present();
        else svcSleepThread(16'000'000ULL);
    }

    plat.unmount();
    framebufferClose(&plat.fb);
    setsysExit();
    nsExit();
    accountExit();
    plExit();
    romfsExit();
    return 0;
}
