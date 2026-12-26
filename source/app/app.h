// PoKoHeX editor application (UI state machine). Platform independent.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../core/extras.h"
#include "../core/photos.h"
#include "../core/storage.h"
#include "../ui/canvas.h"
#include "../ui/font.h"
#include "platform.h"

namespace app {

struct ListNav {
    int sel = 0, top = 0;
    void clamp(int n, int visible);
    void move(int delta, int n, int visible);
};

class App;

struct Modal {
    virtual ~Modal() = default;
    // Return false to close the modal.
    virtual bool update(App& app, const Input& in) = 0;
    virtual void draw(App& app, ui::Canvas& c) = 0;
    virtual std::vector<std::pair<std::string, std::string>> hints() const { return {{"B", "Close"}}; }
};

struct BackupInfo {
    std::string name, path;
    uint64_t size = 0;
};

class App {
   public:
    App(Platform& platform, ui::Fonts& fonts);
    void update(const Input& in);
    void draw(ui::Canvas& c);
    void setDark(bool dark);  // follow the system theme
    bool wantsQuit() const { return quit_; }
    bool dirty = true;

    // ---- used by modals / helpers
    Platform& platform;
    ui::Fonts& fonts;
    poko::SaveSession* session() { return session_.get(); }
    void push(Modal* m) { modals_.emplace_back(m); dirty = true; }
    void toast(const std::string& text, bool error = false);
    void message(const std::string& title, const std::string& body);
    void confirm(const std::string& title, const std::string& body, const std::string& yes, std::function<void()> onYes,
                 bool danger = false);
    void setBusy(const std::string& text);
    void clearBusy();
    bool askNumber(const std::string& header, int current, int minV, int maxV, int& out);
    void refreshLists();
    // Changes made during this update join the previous undo step if it had the same key (holding a direction on a value).
    void mergeUndo(const std::string& key) { undoKey_ = key; }

    // drawing helpers
    // `hot` means the row under it has the focus color, so everything on it turns white.
    void card(ui::Canvas& c, int x, int y, int w, int h);
    void sheet(ui::Canvas& c, int x, int y, int w, int h);  // modal background with shadow
    // Text centered vertically on cy (by cap height). Returns the drawn width.
    int text(ui::Canvas& c, int x, int cy, const std::string& s, int size, ui::Color col, bool bold = false, int maxW = -1,
             ui::Align align = ui::Align::Left);
    // Separator or selection for visible row i of a card at (x, w). Returns whether the row is hot.
    bool listRow(ui::Canvas& c, int x, int y, int w, int h, int i, int sel, bool focused, int inset);
    int badge(ui::Canvas& c, int right, int cy, const std::string& label, ui::Color col, bool hot);  // returns the next right edge
    void toggle(ui::Canvas& c, int right, int cy, bool on, bool hot);
    void check(ui::Canvas& c, int cx, int cy, bool on, bool hot);
    void chevron(ui::Canvas& c, int right, int cy, bool hot);
    void searchField(ui::Canvas& c, int x, int y, int w, const std::string& query);
    void segments(ui::Canvas& c, int x, int y, int w, const std::vector<std::string>& names, int on);  // tabs between L and R
    void stepper(ui::Canvas& c, int x, int y, int w, const std::string& label);  // L [label] R
    void button(ui::Canvas& c, int x, int y, int w, int h, const std::string& glyph, const std::string& label, ui::Color bg, ui::Color fg);
    void notice(ui::Canvas& c, int x, int y, int w, const std::string& body);
    void scrollbar(ui::Canvas& c, int x, int y, int h, int top, int visible, int total);
    void buttonGlyph(ui::Canvas& c, int cx, int cy, const std::string& label);
    void buttonGlyph(ui::Canvas& c, int cx, int cy, const std::string& label, ui::Color bg, ui::Color fg);
    void drawHints(ui::Canvas& c, const std::vector<std::pair<std::string, std::string>>& hints, bool dimmed = false);
    void drawIcon(ui::Canvas& c, const ui::Image* img, int x, int y, int size, bool hot = false);
    void progressBar(ui::Canvas& c, int x, int y, int w, int h, float t, ui::Color fill, bool hot = false);

    std::string itemName(int id) const;
    std::string villagerName(int index) const;
    std::string areaName(int area) const;

   private:
    enum class Screen { Sources, Editor };
    enum Sec { SecPlayer, SecBag, SecResidents, SecMoves, SecReactions, SecUpgrades, SecCatalogue, SecCollection, SecPhotos,
               SecQuests, SecFlags, SecSave, SecCount };

    void updateImpl(const Input& in);
    void updateSources(const Input& in);
    void updateEditor(const Input& in);
    void drawSources(ui::Canvas& c);
    void drawEditor(ui::Canvas& c);
    void drawBrand(ui::Canvas& c, int x, int y);
    void drawSidebar(ui::Canvas& c);

    void openSource(int index);
    void closeSession();
    void rescan();
    void writeChanges();
    bool backupNow();
    void loadBackups();
    std::string newBackupDir(const std::string& suffix = "");

    // sections
    void updatePlayer(const Input& in);
    void drawPlayer(ui::Canvas& c, ui::Rect r);
    void updateBag(const Input& in);
    void drawBag(ui::Canvas& c, ui::Rect r);
    void updateResidents(const Input& in);
    void drawResidents(ui::Canvas& c, ui::Rect r);
    void updateMoves(const Input& in);
    void drawMoves(ui::Canvas& c, ui::Rect r);
    void updateReactions(const Input& in);
    void drawReactions(ui::Canvas& c, ui::Rect r);
    void updateMoveWheel(const Input& in);
    void drawMoveWheel(ui::Canvas& c, ui::Rect r);
    void updateReactionWheel(const Input& in);
    void drawReactionWheel(ui::Canvas& c, ui::Rect r);
    void updateUpgrades(const Input& in);
    void drawUpgrades(ui::Canvas& c, ui::Rect r);
    void updatePhotos(const Input& in);
    void drawPhotos(ui::Canvas& c, ui::Rect r);
    void loadPhotos();    // reads the photos, then prepares one small picture per call
    void exportPhotos(const std::vector<int>& which);
    void updateCatalogue(const Input& in);
    void drawCatalogue(ui::Canvas& c, ui::Rect r);
    void updateQuests(const Input& in);
    void drawQuests(ui::Canvas& c, ui::Rect r);
    void openQuestMenu(int id);
    void updateFlags(const Input& in);
    void drawFlags(ui::Canvas& c, ui::Rect r);
    void updateSave(const Input& in);
    void drawSave(ui::Canvas& c, ui::Rect r);
    std::vector<std::pair<std::string, std::string>> editorHints() const;

    void buildResidents();
    void buildMoves();
    void buildReactions();
    void buildCatalogue();
    void buildQuests();
    void buildFlags();
    void setSection(int sec);
    void undoRedo(bool redo);
    std::string appFolder(const std::string& name) const;  // sdmc:/switch/PoKoHeX/<name>
    // Catalogue and Collection share one list screen with different tabs.
    int catFirst() const { return sec_ == SecCollection ? 4 : 0; }
    int catTabs() const { return sec_ == SecCollection ? poko::kCatalogueTypeCount - 4 : 4; }
    int catType() const { return catFirst() + catTab_[sec_ == SecCollection]; }
    // Asks once per opened save, offering a backup, before the first edit of a risky kind.
    void withCaution(bool& accepted, const std::string& what, std::function<void()> then);
    void openSlotEditor(int slot);
    void openVillagerEditor(int index);
    void openBagTools(int slot);

    Screen screen_ = Screen::Sources;
    std::vector<SaveSource> sources_;
    ListNav srcNav_;
    bool scanned_ = false;
    std::unique_ptr<poko::SaveSession> session_;
    SaveSource current_;
    std::string root_;
    bool quit_ = false;

    int sec_ = 0;
    bool content_ = false;
    std::vector<std::unique_ptr<Modal>> modals_;
    std::string toast_;
    bool toastError_ = false;
    int toastFrames_ = 0;
    std::string busy_;

    // section state
    ListNav playerNav_;
    int bagTab_ = 0, bagSel_ = 0;
    int hold_ = -1;  // slot picked up to be moved, in the bag or on a wheel
    int moveTab_ = 0, moveSlot_ = 0, reactTab_ = 0, reactSlot_ = 0;  // tab 1 = the wheel
    int upRow_ = 0, upCol_ = 0;
    std::vector<poko::Jpeg> photos_;
    std::vector<ui::Image> thumbs_;
    std::vector<char> thumbTried_, exported_;
    bool photosRead_ = false;
    std::string photoError_;
    int photoSel_ = 0, photoTop_ = 0;  // top is a row of three
    std::vector<int> resList_, resAreas_;
    int resArea_ = 0;  // index into resAreas_ (0 = all)
    std::string resSearch_;
    ListNav resNav_;
    std::vector<int> moveList_, reactList_;
    ListNav moveNav_, reactNav_;
    int catTab_[2] = {0, 0};
    std::vector<poko::Entry> catList_;
    std::string catSearch_[poko::kCatalogueTypeCount];
    ListNav catNav_[poko::kCatalogueTypeCount];
    std::vector<int> questList_;
    int questArea_ = 0;    // 0 = all, else questinfo area + 1
    int questFilter_ = 0;  // index into kQuestFilters
    std::string questSearch_;
    ListNav questNav_;
    bool questCaution_ = false, accessoryCaution_ = false, giftCaution_ = false;  // warning accepted for this save
    std::vector<int> flagList_;
    bool flagKnown_ = true;
    std::string flagSearch_;
    ListNav flagNav_;
    ListNav saveNav_;
    std::vector<BackupInfo> backups_;
    poko::EditHistory history_;
    std::string undoKey_;

    friend struct SlotEditor;
    friend struct VillagerEditor;
    friend struct AccessoryEditor;
    friend struct BagTools;
    friend struct PhotoViewer;
};

}  // namespace app
