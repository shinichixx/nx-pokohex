#include "app.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "../core/resources.h"
#include "../ui/images.h"

using namespace poko;
using ui::Align;
using ui::Canvas;
using ui::Color;
using ui::rgb;

namespace app {

// ------------------------------------------------------------------ theme
namespace theme {
constexpr Color bg = rgb(0x0E1318);
constexpr Color bg2 = rgb(0x121A21);
constexpr Color panel = rgb(0x18222C);
constexpr Color panel2 = rgb(0x1F2B37);
constexpr Color line = rgb(0x2A3946);
constexpr Color text = rgb(0xEAF1F6);
constexpr Color dim = rgb(0x8FA3B4);
constexpr Color faint = rgb(0x5D7182);
constexpr Color accent = rgb(0x5FD6A4);   // leaf green
constexpr Color accent2 = rgb(0x3BB3C9);  // water teal
constexpr Color pink = rgb(0xF59AC8);     // Ditto
constexpr Color warn = rgb(0xFFC061);
constexpr Color danger = rgb(0xFF6F7A);
constexpr int W = 1280, H = 720;
constexpr int headerH = 76, footerH = 56, sideW = 292;
}  // namespace theme

static const char* kSecNames[] = {"Player", "Bag", "Residents", "Moves", "Reactions", "Catalogue",
                                  "Collection", "Quests", "Flags", "Save & Backups"};
static const char* kSecSub[] = {"Name, Life Coins, language",
                                "120 slots + secondary bar",
                                "Friendship & story flags",
                                "Learn moves, food boosts",
                                "Emote wheel",
                                "Pokédex, habitats, recipes",
                                "Wardrobe, records, photos",
                                "Advanced: quest states",
                                "Advanced progress flags",
                                "Write, back up, restore"};
static const Color kSecColor[] = {theme::pink, theme::warn, theme::accent, theme::accent2,
                                  rgb(0xB59CFF), rgb(0x7FD1FF), rgb(0xFFD98A), rgb(0xE58BFF), rgb(0xFF9F7A), theme::accent};

// ------------------------------------------------------------------ list nav
void ListNav::clamp(int n, int visible) {
    if (n <= 0) {
        sel = top = 0;
        return;
    }
    sel = std::clamp(sel, 0, n - 1);
    if (sel < top) top = sel;
    if (sel >= top + visible) top = sel - visible + 1;
    top = std::clamp(top, 0, std::max(0, n - visible));
}

void ListNav::move(int delta, int n, int visible) {
    if (n <= 0) return;
    int next = sel + delta;
    if (delta == 1 || delta == -1) {
        if (next < 0) next = n - 1;  // wrap single steps
        else if (next >= n) next = 0;
    }
    sel = std::clamp(next, 0, n - 1);
    clamp(n, visible);
}

static int listDelta(const Input& in, int page) {
    int d = 0;
    if (in.has(BtnUp)) d -= 1;
    if (in.has(BtnDown)) d += 1;
    if (in.has(BtnL)) d -= page;
    if (in.has(BtnR)) d += page;
    return d;
}

static std::string lower(const std::string& s) {
    std::string o = s;
    for (auto& ch : o) ch = (char)std::tolower((unsigned char)ch);
    return o;
}

static bool matches(const std::string& text, int id, const std::string& query) {
    if (query.empty()) return true;
    if (lower(text).find(lower(query)) != std::string::npos) return true;
    return std::to_string(id).find(query) != std::string::npos;
}

static std::string fmtInt(long long v) {
    std::string s = std::to_string(v < 0 ? -v : v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
    return v < 0 ? "-" + s : s;
}

static std::string fmtSize(uint64_t b) {
    char buf[32];
    if (b >= 1024 * 1024) snprintf(buf, sizeof buf, "%.1f MB", b / 1048576.0);
    else snprintf(buf, sizeof buf, "%.0f KB", b / 1024.0);
    return buf;
}

static std::string pad4(int v) {
    char b[16];
    snprintf(b, sizeof b, "%04d", v);
    return b;
}

// ------------------------------------------------------------------ App basics
App::App(Platform& p, ui::Fonts& f) : platform(p), fonts(f) {}

void App::toast(const std::string& text, bool error) {
    toast_ = text;
    toastError_ = error;
    toastFrames_ = error ? 300 : 200;
    dirty = true;
}

std::string App::itemName(int id) const {
    auto& s = game::strings().items;
    if (id == 0) return "(Empty)";
    if ((size_t)id < s.size() && !s[id].empty()) return s[id];
    return "Item " + pad4(id);
}

std::string App::villagerName(int index) const {
    auto& s = game::strings().villagers;
    if (index >= 0 && (size_t)index < s.size() && !s[index].empty()) return s[index];
    return "Resident " + pad4(index);
}

std::string App::areaName(int area) const {
    if (area == 0) return "No home";
    auto& s = game::strings().areas;
    if (area > 0 && (size_t)area < s.size() && !s[area].empty()) return s[area];
    return "Area " + std::to_string(area);
}

void App::setBusy(const std::string& text) {
    busy_ = text;
    dirty = true;
    platform.present();
}

void App::clearBusy() {
    busy_.clear();
    dirty = true;
}

// ------------------------------------------------------------------ drawing helpers
void App::panel(Canvas& c, int x, int y, int w, int h, bool raised) {
    c.roundRect(x, y, w, h, 16, raised ? theme::panel2 : theme::panel);
}

void App::rowBg(Canvas& c, int x, int y, int w, int h, bool selected, bool focused) {
    if (!selected) return;
    if (focused) {
        c.roundRect(x, y, w, h, 12, theme::accent.alpha(40));
        c.roundRectStroke(x, y, w, h, 12, 2.5f, theme::accent);
    } else {
        c.roundRect(x, y, w, h, 12, Color(255, 255, 255, 14));
    }
}

void App::badge(Canvas& c, int x, int y, const std::string& text, Color bg, Color fg, Align align) {
    int tw = fonts.width(text, 17, true);
    int w = tw + 20, h = 28;
    if (align == Align::Right) x -= w;
    else if (align == Align::Center) x -= w / 2;
    c.roundRect(x, y, w, h, 14, bg);
    fonts.draw(c, x + 10, y + 4, text, 17, fg, true);
}

void App::buttonGlyph(Canvas& c, int cx, int cy, const std::string& label) {
    bool wide = label.size() > 1;
    if (wide) {
        int w = fonts.width(label, 15, true) + 18;
        c.roundRect(cx - w / 2, cy - 13, w, 26, 13, theme::text);
        fonts.draw(c, cx, cy - 10, label, 15, theme::bg, true, -1, Align::Center);
    } else {
        c.circle((float)cx, (float)cy, 13.5f, theme::text);
        fonts.draw(c, cx, cy - 11, label, 18, theme::bg, true, -1, Align::Center);
    }
}

void App::drawHints(Canvas& c, const std::vector<std::pair<std::string, std::string>>& hints) {
    int y = theme::H - theme::footerH;
    c.fill(0, y, theme::W, theme::footerH, theme::bg2);
    c.fill(0, y, theme::W, 1, theme::line);
    int x = theme::W - 28;
    for (int i = (int)hints.size() - 1; i >= 0; i--) {
        auto& h = hints[i];
        int tw = fonts.width(h.second, 19);
        x -= tw;
        fonts.draw(c, x, y + 15, h.second, 19, theme::text);
        int gw = h.first.size() > 1 ? fonts.width(h.first, 15, true) + 18 : 27;
        x -= 8 + gw / 2;
        buttonGlyph(c, x, y + theme::footerH / 2, h.first);
        x -= gw / 2 + 26;
    }
}

void App::drawIcon(Canvas& c, const ui::Image* img, int x, int y, int size, bool plate) {
    if (plate) c.roundRect(x, y, size, size, size * 0.28f, Color(255, 255, 255, 18));
    if (img) {
        int inset = plate ? size / 10 : 0;
        c.image(*img, x + inset, y + inset, size - 2 * inset, size - 2 * inset);
    }
}

void App::progressBar(Canvas& c, int x, int y, int w, int h, float t, Color fill) {
    c.roundRect(x, y, w, h, h / 2.0f, Color(255, 255, 255, 22));
    int fw = (int)(w * std::clamp(t, 0.0f, 1.0f));
    if (fw > 0) c.roundRect(x, y, std::max(fw, h), h, h / 2.0f, fill);
}

// ------------------------------------------------------------------ modals
struct MessageModal : Modal {
    std::string title, body;
    bool update(App&, const Input& in) override { return !(in.has(BtnA) || in.has(BtnB)); }
    void draw(App& a, Canvas& c) override {
        auto lines = a.fonts.wrap(body, 21, 560);
        int h = 150 + (int)lines.size() * 30;
        int x = (theme::W - 640) / 2, y = (theme::H - h) / 2;
        c.roundRect(x, y, 640, h, 20, theme::panel2);
        a.fonts.draw(c, x + 40, y + 32, title, 27, theme::text, true, 560);
        int ty = y + 84;
        for (auto& l : lines) {
            a.fonts.draw(c, x + 40, ty, l, 21, theme::dim);
            ty += 30;
        }
    }
    std::vector<std::pair<std::string, std::string>> hints() const override { return {{"A", "OK"}}; }
};

void App::message(const std::string& title, const std::string& body) {
    auto* m = new MessageModal;
    m->title = title;
    m->body = body;
    push(m);
}

struct ConfirmModal : Modal {
    std::string title, body, yes;
    std::function<void()> onYes;
    bool danger = false;
    bool update(App&, const Input& in) override {
        if (in.has(BtnA)) {
            auto f = onYes;
            onYes = nullptr;
            if (f) f();
            return false;
        }
        return !in.has(BtnB);
    }
    void draw(App& a, Canvas& c) override {
        auto lines = a.fonts.wrap(body, 21, 600);
        int h = 210 + (int)lines.size() * 30;
        int x = (theme::W - 680) / 2, y = (theme::H - h) / 2;
        c.roundRect(x, y, 680, h, 20, theme::panel2);
        c.roundRect(x, y, 8, h, 4, danger ? theme::danger : theme::accent);
        a.fonts.draw(c, x + 40, y + 32, title, 27, theme::text, true, 600);
        int ty = y + 84;
        for (auto& l : lines) {
            a.fonts.draw(c, x + 40, ty, l, 21, theme::dim);
            ty += 30;
        }
        int by = y + h - 78;
        int bw = a.fonts.width(yes, 21, true) + 80;
        c.roundRect(x + 40, by, bw, 48, 24, danger ? theme::danger : theme::accent);
        a.buttonGlyph(c, x + 68, by + 24, "A");
        a.fonts.draw(c, x + 92, by + 11, yes, 21, theme::bg, true);
        int cx = x + 40 + bw + 16;
        c.roundRectStroke(cx, by, 160, 48, 24, 2, theme::line);
        a.buttonGlyph(c, cx + 28, by + 24, "B");
        a.fonts.draw(c, cx + 52, by + 11, "Cancel", 21, theme::text);
    }
    std::vector<std::pair<std::string, std::string>> hints() const override { return {{"A", yes}, {"B", "Cancel"}}; }
};

void App::confirm(const std::string& title, const std::string& body, const std::string& yes, std::function<void()> onYes,
                  bool danger) {
    auto* m = new ConfirmModal;
    m->title = title;
    m->body = body;
    m->yes = yes;
    m->onYes = std::move(onYes);
    m->danger = danger;
    push(m);
}

bool App::askNumber(const std::string& header, int current, int minV, int maxV, int& out) {
    std::string text;
    if (!platform.keyboard(header, std::to_string(current), true, 9, text)) return false;
    if (text.empty()) return false;
    for (char ch : text)
        if (!std::isdigit((unsigned char)ch)) {
            toast("Enter digits only.", true);
            return false;
        }
    long long v = std::stoll(text);
    if (v < minV || v > maxV) {
        toast("Enter a number from " + fmtInt(minV) + " to " + fmtInt(maxV) + ".", true);
        return false;
    }
    out = (int)v;
    return true;
}

// Generic searchable picker (items, etc.)
struct PickerModal : Modal {
    std::string title;
    std::vector<Entry> all;
    std::vector<int> view;  // indices into all
    std::string query;
    ListNav nav;
    int current = -1;
    std::function<const ui::Image*(int)> icon;
    std::function<void(int)> onPick;
    static constexpr int rows = 8, rowH = 52;

    void filter() {
        view.clear();
        for (size_t i = 0; i < all.size(); i++)
            if (matches(all[i].text, all[i].value, query)) view.push_back((int)i);
        nav.sel = 0;
        nav.top = 0;
        if (current >= 0)
            for (size_t i = 0; i < view.size(); i++)
                if (all[view[i]].value == current) {
                    nav.sel = (int)i;
                    break;
                }
        nav.clamp((int)view.size(), rows);
    }
    bool update(App& a, const Input& in) override {
        if (in.has(BtnB)) return false;
        if (in.has(BtnY)) {
            std::string q;
            if (a.platform.keyboard("Search by name or ID", query, false, 40, q)) {
                query = q;
                current = -1;
                filter();
            }
        }
        if (in.has(BtnX) && !query.empty()) {
            query.clear();
            filter();
        }
        int d = listDelta(in, rows);
        if (d) nav.move(d, (int)view.size(), rows);
        if (in.has(BtnA) && !view.empty()) {
            int v = all[view[nav.sel]].value;
            auto f = onPick;
            if (f) f(v);
            return false;
        }
        return true;
    }
    void draw(App& a, Canvas& c) override {
        int x = 200, y = 54, w = 880, h = 600;
        c.roundRect(x, y, w, h, 20, theme::panel2);
        a.fonts.draw(c, x + 32, y + 24, title, 27, theme::text, true);
        // search field
        int sx = x + 32, sy = y + 70, sw = w - 64;
        c.roundRect(sx, sy, sw, 44, 22, theme::bg2);
        a.buttonGlyph(c, sx + 26, sy + 22, "Y");
        a.fonts.draw(c, sx + 50, sy + 10, query.empty() ? "Search..." : query, 20, query.empty() ? theme::faint : theme::text);
        std::string count = fmtInt((long long)view.size()) + " results";
        a.fonts.draw(c, sx + sw - 20, sy + 11, count, 18, theme::dim, false, -1, Align::Right);
        int ly = sy + 60;
        c.pushClip({x, ly, w, rows * rowH});
        for (int i = 0; i < rows && nav.top + i < (int)view.size(); i++) {
            int idx = nav.top + i;
            const Entry& e = all[view[idx]];
            int ry = ly + i * rowH;
            a.rowBg(c, x + 20, ry + 2, w - 40, rowH - 4, idx == nav.sel, true);
            int tx = x + 40;
            if (icon) {
                a.drawIcon(c, icon(e.value), tx, ry + 5, 42);
                tx += 56;
            }
            a.fonts.draw(c, tx, ry + 13, e.text, 21, theme::text, idx == nav.sel, w - 260);
            a.fonts.draw(c, x + w - 44, ry + 15, "#" + pad4(e.value), 18, theme::faint, false, -1, Align::Right);
        }
        c.popClip();
        if (view.empty()) a.fonts.draw(c, x + w / 2, ly + 120, "Nothing matches your search.", 21, theme::dim, false, -1, Align::Center);
        // scrollbar
        if ((int)view.size() > rows) {
            int th = rows * rowH;
            float frac = (float)rows / view.size();
            int bh = std::max(30, (int)(th * frac));
            int by = ly + (int)((th - bh) * (float)nav.top / std::max(1, (int)view.size() - rows));
            c.roundRect(x + w - 14, by, 5, bh, 2.5f, theme::faint);
        }
    }
    std::vector<std::pair<std::string, std::string>> hints() const override {
        std::vector<std::pair<std::string, std::string>> h = {{"A", "Choose"}, {"Y", "Search"}};
        if (!query.empty()) h.push_back({"X", "Clear search"});
        h.push_back({"L/R", "Page"});
        h.push_back({"B", "Cancel"});
        return h;
    }
};

// Simple action menu
struct MenuModal : Modal {
    struct Option {
        std::string label, note;
        bool enabled;
        std::function<void()> run;
    };
    std::string title, subtitle;
    std::string body;  // optional wrapped text above the options
    const ui::Image* icon = nullptr;
    std::vector<Option> options;
    ListNav nav;
    bool update(App&, const Input& in) override {
        if (in.has(BtnB)) return false;
        int d = listDelta(in, 0);
        if (d) nav.move(d, (int)options.size(), 10);
        if (in.has(BtnA) && !options.empty()) {
            auto& o = options[nav.sel];
            if (o.enabled && o.run) {
                auto f = o.run;
                f();
                return false;
            }
        }
        return true;
    }
    void draw(App& a, Canvas& c) override {
        int w = 640;
        auto lines = body.empty() ? std::vector<std::string>() : a.fonts.wrap(body, 18, w - 64);
        int bodyH = lines.empty() ? 0 : (int)lines.size() * 26 + 12;
        int h = 146 + bodyH + (int)options.size() * 72;
        int x = (theme::W - w) / 2, y = (theme::H - h) / 2;
        c.roundRect(x, y, w, h, 20, theme::panel2);
        int tx = x + 32;
        if (icon) {
            a.drawIcon(c, icon, tx, y + 26, 64);
            tx += 84;
        }
        a.fonts.draw(c, tx, y + 28, title, 27, theme::text, true, w - (tx - x) - 32);
        a.fonts.draw(c, tx, y + 64, subtitle, 19, theme::dim, false, w - (tx - x) - 32);
        int oy = y + 118;
        for (auto& l : lines) {
            a.fonts.draw(c, x + 32, oy, l, 18, theme::dim);
            oy += 26;
        }
        oy = y + 118 + bodyH;
        for (size_t i = 0; i < options.size(); i++) {
            auto& o = options[i];
            a.rowBg(c, x + 20, oy, w - 40, 64, (int)i == nav.sel, true);
            a.fonts.draw(c, x + 44, oy + 9, o.label, 21, o.enabled ? theme::text : theme::faint, (int)i == nav.sel);
            a.fonts.draw(c, x + 44, oy + 37, o.note, 16, o.enabled ? theme::dim : theme::faint);
            oy += 72;
        }
    }
    std::vector<std::pair<std::string, std::string>> hints() const override { return {{"A", "Select"}, {"B", "Close"}}; }
};

// Scrollable list of the edits, with the write confirmation
struct ReviewModal : Modal {
    std::string title, body;
    std::vector<std::string> changes;
    std::function<void()> onYes;
    ListNav nav;
    static constexpr int rows = 11, rowH = 32;
    bool update(App&, const Input& in) override {
        if (in.has(BtnA)) {
            auto f = std::move(onYes);
            f();
            return false;
        }
        // The list only scrolls; nothing in it can be selected.
        int d = listDelta(in, rows);
        nav.top = std::clamp(nav.top + d, 0, std::max(0, (int)changes.size() - rows));
        return !in.has(BtnB);
    }
    void draw(App& a, Canvas& c) override {
        int x = 180, w = 920, y = 40, h = 610;
        c.roundRect(x, y, w, h, 20, theme::panel2);
        a.fonts.draw(c, x + 36, y + 24, title, 27, theme::text, true, w - 220);
        a.fonts.draw(c, x + w - 36, y + 32, fmtInt((long long)changes.size()) + (changes.size() == 1 ? " change" : " changes"), 18,
                     theme::dim, false, -1, Align::Right);
        int ly = y + 74;
        c.roundRect(x + 24, ly, w - 48, rows * rowH + 16, 14, theme::bg2);
        for (int i = 0; i < rows && nav.top + i < (int)changes.size(); i++)
            a.fonts.draw(c, x + 44, ly + 12 + i * rowH, changes[nav.top + i], 18, theme::text, false, w - 100);
        if ((int)changes.size() > rows) {
            int th = rows * rowH, bh = std::max(30, th * rows / (int)changes.size());
            c.roundRect(x + w - 38, ly + 8 + (th - bh) * nav.top / ((int)changes.size() - rows), 5, bh, 2.5f, theme::faint);
        }
        int ty = ly + rows * rowH + 30;
        for (auto& l : a.fonts.wrap(body, 17, w - 72)) {
            a.fonts.draw(c, x + 36, ty, l, 17, theme::dim);
            ty += 25;
        }
    }
    std::vector<std::pair<std::string, std::string>> hints() const override {
        std::vector<std::pair<std::string, std::string>> h = {{"A", "Back up and write"}};
        if ((int)changes.size() > rows) h.push_back({"L/R", "Scroll"});
        h.push_back({"B", "Cancel"});
        return h;
    }
};

// ------------------------------------------------------------------ slot editor
struct SlotEditor : Modal {
    int slot;
    ListNav nav;
    enum Row { RItem, RCount, RPattern, RColor1, RColor2, RColor3, RClear };
    std::vector<Row> rows(App& a) {
        Item it = a.session()->common().item(slot);
        std::vector<Row> r = {RItem};
        if (!it.isEmpty()) {
            r.push_back(RCount);
            int pc = it.paintCount();
            if (pc > 0) {
                if (it.allowsPattern()) r.push_back(RPattern);
                r.push_back(RColor1);
                if (pc > 1) r.push_back(RColor2);
                if (pc > 2) r.push_back(RColor3);
            }
            r.push_back(RClear);
        }
        return r;
    }
    void adjustPaint(App& a, Row row, int delta) {
        Item it = a.session()->common().item(slot);
        ItemPaint p = it.paint();
        auto cyc = [](int v, int d, int maxV) { return (uint16_t)(((v + d) % (maxV + 1) + (maxV + 1)) % (maxV + 1)); };
        switch (row) {
            case RPattern: p.pattern = cyc(p.pattern, delta, paintinfo::PatternCount); break;
            case RColor1:
                if (p.pattern != 0) return;
                p.color1 = cyc(p.color1, delta, paintinfo::ColorCount);
                break;
            case RColor2: p.color2 = cyc(p.color2, delta, paintinfo::ColorCount); break;
            case RColor3: p.color3 = cyc(p.color3, delta, paintinfo::ColorCount); break;
            default: return;
        }
        try {
            it.setPaint(p);
        } catch (const SaveError& e) {
            a.toast(e.what(), true);
        }
    }
    bool update(App& a, const Input& in) override {
        if (in.has(BtnB)) return false;
        auto r = rows(a);
        if (in.has(BtnUp)) nav.move(-1, (int)r.size(), 10);
        if (in.has(BtnDown)) nav.move(1, (int)r.size(), 10);
        nav.clamp((int)r.size(), 10);
        Row row = r[nav.sel];
        Item it = a.session()->common().item(slot);
        int lr = (in.has(BtnRight) ? 1 : 0) - (in.has(BtnLeft) ? 1 : 0);
        int big = (in.has(BtnR) ? 10 : 0) - (in.has(BtnL) ? 10 : 0);
        try {
            if (row == RCount && (lr || big)) {
                int n = std::clamp((int)it.count() + lr + big, 1, Item::MaxCount);
                it.setCount((uint8_t)n);
            } else if ((row == RPattern || row == RColor1 || row == RColor2 || row == RColor3) && (lr || big)) {
                adjustPaint(a, row, lr ? lr : big);
            }
            if (in.has(BtnA)) {
                if (row == RItem) {
                    auto* p = new PickerModal;
                    p->title = "Choose an item";
                    for (auto& e : game::strings().itemSource)
                        if (a.session()->common().layout().knows("item", e.value)) p->all.push_back(e);
                    std::sort(p->all.begin(), p->all.end(), [](const Entry& x, const Entry& y) {
                        std::string lx = lower(x.text), ly = lower(y.text);
                        return lx != ly ? lx < ly : x.value < y.value;
                    });
                    p->current = it.itemId();
                    p->icon = [](int v) { return ui::itemIcon(v); };
                    int s = slot;
                    p->onPick = [&a, s](int v) {
                        Item item = a.session()->common().item(s);
                        int count = item.isEmpty() ? 1 : std::max<int>(1, item.count());
                        try {
                            item.set((uint16_t)v, count);
                            a.toast("Slot set to " + a.itemName(v));
                        } catch (const SaveError& e) {
                            a.toast(e.what(), true);
                        }
                    };
                    p->filter();
                    a.push(p);
                } else if (row == RCount) {
                    int v;
                    if (a.askNumber("Item count (1-255)", it.count(), 1, Item::MaxCount, v)) it.setCount((uint8_t)v);
                } else if (row == RClear) {
                    it.set(0, 0);
                    nav.sel = 0;
                    a.toast("Slot cleared");
                } else {
                    adjustPaint(a, row, 1);
                }
            }
        } catch (const SaveError& e) {
            a.toast(e.what(), true);
        }
        return true;
    }
    void draw(App& a, Canvas& c) override {
        Item it = a.session()->common().item(slot);
        auto r = rows(a);
        int w = 720, h = 200 + (int)r.size() * 62;
        int x = (theme::W - w) / 2, y = std::max(30, (theme::H - h) / 2 - 10);
        c.roundRect(x, y, w, h, 20, theme::panel2);
        a.drawIcon(c, ui::itemIcon(it.itemId()), x + 32, y + 28, 96);
        std::string where = slot < SaveLayout::MainInventoryCount
                                ? "Bag slot " + std::to_string(slot + 1)
                                : "Secondary bar slot " + std::to_string(slot - SaveLayout::MainInventoryCount + 1);
        a.fonts.draw(c, x + 148, y + 34, where, 18, theme::dim);
        a.fonts.draw(c, x + 148, y + 60, a.itemName(it.itemId()), 28, theme::text, true, w - 190);
        if (!it.isEmpty()) a.fonts.draw(c, x + 148, y + 98, "Item #" + pad4(it.itemId()) + "   Raw 0x" + [&] {
                char b[16];
                snprintf(b, sizeof b, "%08X", (unsigned)it.rawValue());
                return std::string(b);
            }(), 17, theme::faint);
        int ry = y + 150;
        ItemPaint p = it.paint();
        for (size_t i = 0; i < r.size(); i++) {
            bool sel = (int)i == nav.sel;
            a.rowBg(c, x + 20, ry, w - 40, 54, sel, true);
            std::string label, value;
            int swatch = -1;
            bool arrows = false;
            switch (r[i]) {
                case RItem: label = "Item"; value = it.isEmpty() ? "Choose an item" : "Change item"; break;
                case RCount: label = "Count"; value = std::to_string(it.count()); arrows = true; break;
                case RPattern: label = "Pattern"; value = p.pattern ? "Pattern " + std::to_string(p.pattern) : "None"; arrows = true; break;
                case RColor1:
                    label = "Color 1";
                    value = p.pattern ? "(pattern)" : paintinfo::colorName(p.color1);
                    swatch = p.pattern ? -1 : p.color1;
                    arrows = !p.pattern;
                    break;
                case RColor2: label = "Color 2"; value = paintinfo::colorName(p.color2); swatch = p.color2; arrows = true; break;
                case RColor3: label = "Color 3"; value = paintinfo::colorName(p.color3); swatch = p.color3; arrows = true; break;
                case RClear: label = "Clear slot"; value = "Remove this item"; break;
            }
            Color lc = r[i] == RClear ? theme::danger : theme::text;
            a.fonts.draw(c, x + 44, ry + 14, label, 21, lc, sel);
            int vx = x + w - 48;
            if (arrows && sel) {
                a.fonts.draw(c, vx, ry + 13, ">", 22, theme::accent, true, -1, Align::Right);
                vx -= 24;
            }
            int vw = a.fonts.draw(c, vx, ry + 14, value, 21, theme::dim, false, -1, Align::Right);
            if (swatch > 0) {
                const ui::Image* sw = ui::paintSwatch(swatch);
                if (sw) c.image(*sw, vx - vw - 40, ry + 12, 30, 30);
            }
            if (arrows && sel) a.fonts.draw(c, vx - vw - (swatch > 0 ? 48 : 8), ry + 13, "<", 22, theme::accent, true, -1, Align::Right);
            ry += 62;
        }
    }
    std::vector<std::pair<std::string, std::string>> hints() const override {
        return {{"A", "Select"}, {"<>", "Adjust"}, {"L/R", "-10/+10"}, {"B", "Done"}};
    }
};

void App::withCaution(bool& accepted, const std::string& what, std::function<void()> then) {
    if (accepted) {
        then();
        return;
    }
    auto* m = new MenuModal;
    m->title = "Proceed with caution";
    m->subtitle = "Back up your save before proceeding.";
    m->body = what + " is experimental and hasn't been tested in-game with PoKoHeX. A wrong change can upset your game's "
              "progress. If something looks wrong afterwards, restore the backup in Save & Backups.";
    bool* flag = &accepted;
    m->options.push_back({"Back up now, then continue", "Copies the whole save to the SD card first (recommended)", true,
                          [this, flag, then] {
                              if (!backupNow()) return;
                              *flag = true;
                              then();
                          }});
    m->options.push_back({"I already have a backup, continue", "Writing still makes its usual backup", true, [flag, then] {
                              *flag = true;
                              then();
                          }});
    push(m);
}

void App::openSlotEditor(int slot) {
    auto* m = new SlotEditor;
    m->slot = slot;
    push(m);
}

// ------------------------------------------------------------------ villager editor
struct AccessoryEditor : Modal {
    int index;
    ListNav nav;
    static std::string name(App& a, int accessory) {
        return accessory == 0 ? "Nothing" : a.itemName(accessoryinfo::item(accessory));
    }
    void set(App& a, int slot, int accessory) {
        int resident = index;
        a.withCaution(a.accessoryCaution_, "Accessory editing", [&a, resident, slot, accessory] {
            try {
                SaveFile& s = a.session()->common();
                for (auto& sl : accessoryinfo::slots(resident))
                    if (slot < 0 || sl.slot == slot) s.setAccessory(resident, sl.slot, accessory);
                a.toast(accessory ? a.villagerName(resident) + " wears: " + name(a, accessory) : "Taken off");
            } catch (const SaveError& e) {
                a.toast(e.what(), true);
            }
        });
    }
    bool update(App& a, const Input& in) override {
        if (in.has(BtnB)) return false;
        auto slots = accessoryinfo::slots(index);
        int n = (int)slots.size() + 1;
        if (in.has(BtnUp)) nav.move(-1, n, n);
        if (in.has(BtnDown)) nav.move(1, n, n);
        if (!in.has(BtnA)) return true;
        if (nav.sel == n - 1) {
            set(a, -1, 0);
            return true;
        }
        auto slot = slots[nav.sel];
        auto* p = new PickerModal;
        p->title = a.villagerName(index) + ": " + accessoryinfo::partName(slot.part);
        p->all.push_back({0, "Nothing"});
        for (int i : accessoryinfo::choices(slot.part)) p->all.push_back({i, name(a, i)});
        p->current = a.session()->common().accessory(index, slot.slot);
        p->icon = [](int v) { return ui::itemIcon(accessoryinfo::item(v)); };
        p->onPick = [this, &a, slot](int v) { set(a, slot.slot, v); };
        p->filter();
        a.push(p);
        return true;
    }
    void draw(App& a, Canvas& c) override {
        auto slots = accessoryinfo::slots(index);
        int rowH = 48, w = 760, h = 186 + ((int)slots.size() + 1) * rowH;
        int x = (theme::W - w) / 2, y = std::max(10, (theme::H - theme::footerH - h) / 2);
        c.roundRect(x, y, w, h, 20, theme::panel2);
        a.drawIcon(c, ui::villagerIcon(index), x + 32, y + 24, 80);
        a.fonts.draw(c, x + 132, y + 32, a.villagerName(index) + ": accessories", 27, theme::text, true, w - 170);
        a.fonts.draw(c, x + 132, y + 70, "Proceed with caution: back up your save before changing these.", 17, theme::warn, false, w - 170);
        int ry = y + 122;
        for (int i = 0; i <= (int)slots.size(); i++) {
            bool sel = i == nav.sel, last = i == (int)slots.size();
            a.rowBg(c, x + 20, ry, w - 40, rowH - 4, sel, true);
            a.fonts.draw(c, x + 44, ry + 10, last ? "Take everything off" : accessoryinfo::partName(slots[i].part), 20,
                         last ? theme::danger : theme::text, sel);
            if (!last) {
                int acc = a.session()->common().accessory(index, slots[i].slot);
                a.fonts.draw(c, x + w - 48, ry + 10, name(a, acc), 20, acc ? theme::accent : theme::faint, false, 400, Align::Right);
            }
            ry += rowH;
        }
    }
    std::vector<std::pair<std::string, std::string>> hints() const override { return {{"A", "Change"}, {"B", "Done"}}; }
};

struct VillagerEditor : Modal {
    int index;
    ListNav nav;
    bool canWear(App& a) const { return a.session()->common().hasAccessories() && !accessoryinfo::slots(index).empty(); }
    bool update(App& a, const Input& in) override {
        if (in.has(BtnB)) return false;
        int rows = canWear(a) ? 3 : 2;
        if (in.has(BtnUp)) nav.move(-1, rows, rows);
        if (in.has(BtnDown)) nav.move(1, rows, rows);
        Villager v = a.session()->common().villager(index);
        int maxF = std::max<int>(Villager::FriendshipTierMaximum, v.friendship());
        int lr = (in.has(BtnRight) ? 1 : 0) - (in.has(BtnLeft) ? 1 : 0) + (in.has(BtnR) ? 10 : 0) - (in.has(BtnL) ? 10 : 0);
        if (nav.sel == 0) {
            if (lr) v.setFriendship((uint16_t)std::clamp(v.friendship() + lr, 0, maxF));
            int n;
            if (in.has(BtnA) && a.askNumber("Friendship (0-" + std::to_string(maxF) + ")", v.friendship(), 0, maxF, n))
                v.setFriendship((uint16_t)n);
        } else if (nav.sel == 2) {
            if (in.has(BtnA)) {
                auto* m = new AccessoryEditor;
                m->index = index;
                a.push(m);
            }
        } else if (in.has(BtnA) || lr) {
            v.setNameConversationFinished(!v.nameConversationFinished());
        }
        return true;
    }
    void draw(App& a, Canvas& c) override {
        Villager v = a.session()->common().villager(index);
        bool wear = canWear(a);
        int w = 760, h = wear ? 484 : 420;
        int x = (theme::W - w) / 2, y = (theme::H - h) / 2 - 10;
        c.roundRect(x, y, w, h, 20, theme::panel2);
        a.drawIcon(c, ui::villagerIcon(index), x + 32, y + 28, 104);
        a.fonts.draw(c, x + 156, y + 36, a.villagerName(index), 30, theme::text, true, w - 200);
        a.fonts.draw(c, x + 156, y + 78, "Resident #" + pad4(index), 18, theme::dim);
        auto home = v.home();
        std::string homeText = home.type() == 0 ? "No home assigned" : a.areaName(home.stageId()) + "  ·  Home " + std::to_string(home.uniqueId());
        a.fonts.draw(c, x + 156, y + 104, homeText, 18, theme::dim, false, w - 200);

        int ry = y + 160;
        int maxF = std::max<int>(Villager::FriendshipTierMaximum, v.friendship());
        a.rowBg(c, x + 20, ry, w - 40, 84, nav.sel == 0, true);
        a.fonts.draw(c, x + 44, ry + 12, "Friendship", 21, theme::text, nav.sel == 0);
        a.fonts.draw(c, x + w - 48, ry + 12, std::to_string(v.friendship()) + " / " + std::to_string(maxF), 21, theme::dim, false, -1, Align::Right);
        a.progressBar(c, x + 44, ry + 52, w - 92, 12, (float)v.friendship() / maxF, theme::pink);
        ry += 96;
        a.rowBg(c, x + 20, ry, w - 40, 56, nav.sel == 1, true);
        a.fonts.draw(c, x + 44, ry + 15, "Name conversation finished", 21, theme::text, nav.sel == 1);
        bool on = v.nameConversationFinished();
        int tx = x + w - 104;
        c.roundRect(tx, ry + 13, 56, 30, 15, on ? theme::accent : theme::line);
        c.circle(on ? tx + 41.0f : tx + 15.0f, ry + 28.0f, 11, theme::text);
        ry += 64;
        if (wear) {
            int worn = 0;
            for (auto& s : accessoryinfo::slots(index)) worn += a.session()->common().accessory(index, s.slot) != 0;
            a.rowBg(c, x + 20, ry, w - 40, 56, nav.sel == 2, true);
            a.fonts.draw(c, x + 44, ry + 15, "Accessories", 21, theme::text, nav.sel == 2);
            a.fonts.draw(c, x + w - 48, ry + 15, worn ? std::to_string(worn) + " worn  >" : "None  >", 21, theme::dim, false, -1, Align::Right);
            ry += 64;
        }
        ry += 12;
        std::string info = "Thank points " + std::to_string(v.thankPoints()) + "    Present level " +
                           std::to_string(v.receivedPresentLevel()) + "    Waiting for present: " +
                           (v.waitingForPresent() ? "Yes" : "No");
        a.fonts.draw(c, x + 44, ry, info, 18, theme::faint, false, w - 88);
        if (home.type() != 0)
            a.fonts.draw(c, x + 44, ry + 28,
                         "Last home block " + std::to_string(home.blockX()) + ", " + std::to_string(home.blockY()) + ", " +
                             std::to_string(home.blockZ()),
                         18, theme::faint);
    }
    std::vector<std::pair<std::string, std::string>> hints() const override {
        return {{"A", "Edit"}, {"<>", "-1/+1"}, {"L/R", "-10/+10"}, {"B", "Done"}};
    }
};

void App::openVillagerEditor(int index) {
    auto* m = new VillagerEditor;
    m->index = index;
    push(m);
}

// ------------------------------------------------------------------ update / draw roots
void App::update(const Input& in) {
    try {
        updateImpl(in);
    } catch (const std::exception& e) {
        clearBusy();
        toast(std::string("Error: ") + e.what(), true);
    }
}

void App::updateImpl(const Input& in) {
    if (toastFrames_ > 0 && --toastFrames_ == 0) dirty = true;
    if (!scanned_) {
        rescan();
        return;
    }
    if (in.pressed == 0) return;
    dirty = true;
    if (!modals_.empty()) {
        Modal* top = modals_.back().get();
        size_t before = modals_.size();
        bool keep = top->update(*this, in);
        if (!keep) {
            // The modal may have pushed another modal; remove only `top`.
            for (size_t i = 0; i < modals_.size(); i++)
                if (modals_[i].get() == top) {
                    modals_.erase(modals_.begin() + i);
                    break;
                }
        }
        (void)before;
        if (screen_ == Screen::Editor) refreshLists();
        return;
    }
    if (screen_ == Screen::Sources) updateSources(in);
    else updateEditor(in);
}

void App::draw(Canvas& c) {
    c.clear(theme::bg);
    try {
        if (screen_ == Screen::Sources) drawSources(c);
        else drawEditor(c);
    } catch (const std::exception& e) {
        c.clear(theme::bg);
        fonts.draw(c, 60, 300, std::string("Display error: ") + e.what(), 22, theme::danger);
    }

    if (!modals_.empty()) {
        c.fill(0, 0, theme::W, theme::H, Color(4, 8, 12, 170));
        modals_.back()->draw(*this, c);
        drawHints(c, modals_.back()->hints());
    }
    if (toastFrames_ > 0 && !toast_.empty()) {
        int tw = fonts.width(toast_, 20, true) + 56;
        int x = (theme::W - tw) / 2, y = theme::H - theme::footerH - 72;
        c.roundRect(x, y, tw, 50, 25, toastError_ ? theme::danger : theme::text);
        fonts.draw(c, x + 28, y + 13, toast_, 20, theme::bg, true);
    }
    if (!busy_.empty()) {
        c.fill(0, 0, theme::W, theme::H, Color(4, 8, 12, 200));
        int w = 560, h = 130, x = (theme::W - w) / 2, y = (theme::H - h) / 2;
        c.roundRect(x, y, w, h, 20, theme::panel2);
        for (int i = 0; i < 3; i++) c.circle(x + 52.0f + i * 22, y + h / 2.0f, 7, i == 1 ? theme::accent : theme::accent.alpha(120));
        fonts.draw(c, x + 140, y + 30, "Please wait", 24, theme::text, true);
        fonts.draw(c, x + 140, y + 66, busy_, 19, theme::dim, false, w - 170);
    }
    dirty = false;
}

void App::drawHeader(Canvas& c) {
    c.vgradient(0, 0, theme::W, theme::headerH, theme::bg2, theme::bg);
    c.fill(0, theme::headerH - 1, theme::W, 1, theme::line);
    // Logo: two blobs (Ditto pink + leaf green)
    c.circle(42, 38, 18, theme::pink);
    c.circle(58, 30, 11, theme::accent);
    c.circle(36, 34, 3, theme::bg);
    c.circle(47, 34, 3, theme::bg);
    fonts.draw(c, 84, 12, "PoKoHeX", 30, theme::text, true);
    fonts.draw(c, 86, 48, "Pokopia save editor  ·  based on PokoHex by berichan", 16, theme::dim);
    if (screen_ == Screen::Editor && session_) {
        int x = theme::W - 28;
        if (session_->isEdited()) {
            badge(c, x, 24, "Unsaved changes", theme::pink, theme::bg, Align::Right);
            x -= fonts.width("Unsaved changes", 17, true) + 36;
        } else {
            badge(c, x, 24, "No changes", Color(255, 255, 255, 22), theme::dim, Align::Right);
            x -= fonts.width("No changes", 17, true) + 36;
        }
        std::string who = current_.title;
        fonts.draw(c, x, 16, who, 21, theme::text, true, 420, Align::Right);
        fonts.draw(c, x, 44, current_.kind == SaveSource::Console ? "Console save" : current_.kind == SaveSource::Zip ? "JKSV zip on SD card" : "Folder on SD card", 16, theme::dim, false, 420, Align::Right);
    }
}

// ------------------------------------------------------------------ sources screen
void App::rescan() {
    scanned_ = true;
    setBusy("Looking for Pokopia saves...");
    sources_ = platform.scan();
    clearBusy();
    srcNav_.clamp((int)sources_.size(), 6);
}

void App::updateSources(const Input& in) {
    int n = (int)sources_.size();
    if (in.has(BtnUp)) srcNav_.move(-1, n, 6);
    if (in.has(BtnDown)) srcNav_.move(1, n, 6);
    if (in.has(BtnA) && n) openSource(srcNav_.sel);
    if (in.has(BtnX)) rescan();
    if (in.has(BtnPlus) || in.has(BtnMinus) || in.has(BtnB)) quit_ = true;
}

void App::drawSources(Canvas& c) {
    drawHeader(c);
    int x = 120, w = theme::W - 240, y = theme::headerH + 34;
    fonts.draw(c, x, y, "Choose a save", 34, theme::text, true);
    fonts.draw(c, x, y + 48,
               "Pokopia saves on this console (Ounce2NX), plus JKSV backups (.zip or folder) on the SD card.", 19,
               theme::dim);
    int ly = y + 100;
    if (sources_.empty()) {
        panel(c, x, ly, w, 300);
        fonts.draw(c, x + 40, ly + 40, "No Pokopia save found", 26, theme::text, true);
        auto lines = fonts.wrap(
            "Start Pokopia once so it creates a save, then press X to scan again. You can also copy a save folder "
            "(containing G00 and S00) to sdmc:/switch/PoKoHeX/saves/<any name>/ or keep JKSV backups in sdmc:/JKSV/.",
            20, w - 80);
        int ty = ly + 92;
        for (auto& l : lines) {
            fonts.draw(c, x + 40, ty, l, 20, theme::dim);
            ty += 30;
        }
    }
    for (int i = 0; i < 6 && srcNav_.top + i < (int)sources_.size(); i++) {
        int idx = srcNav_.top + i;
        auto& s = sources_[idx];
        int ry = ly + i * 84;
        bool sel = idx == srcNav_.sel;
        c.roundRect(x, ry, w, 74, 16, sel ? theme::panel2 : theme::panel);
        if (sel) c.roundRectStroke(x, ry, w, 74, 16, 2.5f, theme::accent);
        Color dot = s.kind == SaveSource::Console ? theme::accent : s.kind == SaveSource::Zip ? theme::accent2 : theme::warn;
        c.roundRect(x + 22, ry + 17, 40, 40, 12, dot.alpha(50));
        fonts.draw(c, x + 42, ry + 22, s.kind == SaveSource::Console ? "S" : s.kind == SaveSource::Zip ? "Z" : "F", 21, dot, true, -1, Align::Center);
        fonts.draw(c, x + 82, ry + 12, s.title, 23, theme::text, true, w - 300);
        fonts.draw(c, x + 82, ry + 42, s.detail, 17, theme::dim, false, w - 300);
        badge(c, x + w - 24, ry + 23, s.kind == SaveSource::Console ? "Console" : s.kind == SaveSource::Zip ? "JKSV zip" : "SD folder",
              dot.alpha(60), dot, Align::Right);
    }
    int by = theme::H - theme::footerH - 46;
    fonts.draw(c, x, by, "Every write makes a full backup first in sdmc:/switch/PoKoHeX/backups/", 17, theme::faint);
    if (modals_.empty()) {
        std::vector<std::pair<std::string, std::string>> h;
        if (!sources_.empty()) h.push_back({"A", "Open"});
        h.push_back({"X", "Scan again"});
        h.push_back({"+", "Exit"});
        drawHints(c, h);
    }
}

std::string App::newBackupDir(const std::string& suffix) {
    std::string key = current_.key.empty() ? "save" : current_.key;
    return fsutil::join(fsutil::join(platform.backupBase(), key), platform.timestamp() + suffix);
}

void App::openSource(int index) {
    current_ = sources_[index];
    std::string err;
    setBusy("Opening " + current_.title + "...");
    if (!platform.mount(current_, root_, err)) {
        clearBusy();
        message("Couldn't open the save", err);
        return;
    }
    try {
        session_.reset(new SaveSession(SaveSession::open(root_)));
    } catch (const SaveError& e) {
        platform.unmount();
        clearBusy();
        message("Couldn't read the save", std::string(e.what()) +
                                              "\n\nPoKoHeX supports game versions 1.0.4, 2.0.1 and 3.0.0.");
        return;
    }
    clearBusy();
    screen_ = Screen::Editor;
    sec_ = SecPlayer;
    content_ = false;
    bagSel_ = 0;
    bagTab_ = 0;
    resArea_ = 0;
    playerNav_ = ListNav();
    saveNav_ = ListNav();
    questNav_ = ListNav();
    questCaution_ = accessoryCaution_ = false;
    loadBackups();
    refreshLists();
    toast("Loaded save version " + std::string(session_->common().layout().label));
}

void App::closeSession() {
    session_.reset();
    platform.unmount();
    screen_ = Screen::Sources;
    modals_.clear();
}

// ------------------------------------------------------------------ editor root
void App::refreshLists() {
    if (!session_) return;
    buildResidents();
    buildMoves();
    buildReactions();
    buildCatalogue();
    buildQuests();
    buildFlags();
}

std::vector<std::pair<std::string, std::string>> App::editorHints() const {
    std::vector<std::pair<std::string, std::string>> h;
    if (!content_) {
        h = {{"A", "Open"}, {"ZL/ZR", "Section"}, {"+", "Write to console"}, {"B", "Close save"}};
        return h;
    }
    switch (sec_) {
        case SecPlayer: h = {{"A", "Edit"}, {"<>", "Change"}}; break;
        case SecBag: h = {{"A", "Edit slot"}, {"Y", "Clear slot"}, {"X", bagTab_ ? "Bag" : "Secondary bar"}}; break;
        case SecResidents: h = {{"A", "Edit"}, {"Y", "Search"}, {"L/R", "Area"}, {"X", "Max friendship"}}; break;
        case SecMoves: h = {{"A", "Actions"}, {"X", "Learn all"}}; break;
        case SecReactions: h = {{"A", "Learn"}, {"X", "Learn all"}}; break;
        case SecCatalogue:
        case SecCollection: h = {{"A", catalogueinfo::action((CatalogueType)catType(), false)}, {"Y", "Search"}, {"L/R", "Tab"}, {"X", "All"}}; break;
        case SecQuests: h = {{"A", "Edit"}, {"Y", "Search"}, {"L/R", "Area"}, {"X", "Filter"}}; break;
        case SecFlags: h = {{"A", "Toggle"}, {"Y", "Search"}, {"X", flagKnown_ ? "Show all" : "Known only"}}; break;
        case SecSave: h = {{"A", "Select"}, {"Y", "Delete backup"}}; break;
    }
    h.push_back({"+", "Write"});
    h.push_back({"B", "Back"});
    return h;
}

void App::setSection(int sec) {
    sec_ = (sec + SecCount) % SecCount;
    buildCatalogue();
}

void App::updateEditor(const Input& in) {
    if (in.has(BtnZL)) {
        setSection(sec_ - 1);
        return;
    }
    if (in.has(BtnZR)) {
        setSection(sec_ + 1);
        return;
    }
    if (in.has(BtnPlus)) {
        writeChanges();
        return;
    }
    if (in.has(BtnMinus)) {
        if (session_ && session_->isEdited())
            confirm("Quit without writing?", "Your unsaved changes will be lost. The console save stays as it was.",
                    "Quit", [this] { quit_ = true; }, true);
        else
            quit_ = true;
        return;
    }
    if (!content_) {
        if (in.has(BtnUp)) setSection(sec_ - 1);
        if (in.has(BtnDown)) setSection(sec_ + 1);
        if (in.has(BtnA) || in.has(BtnRight)) content_ = true;
        if (in.has(BtnB)) {
            if (session_->isEdited())
                confirm("Close this save?", "You have unsaved changes. Closing discards them; the console save is not touched.",
                        "Discard and close", [this] { closeSession(); }, true);
            else
                closeSession();
        }
        return;
    }
    if (in.has(BtnB)) {
        content_ = false;
        return;
    }
    switch (sec_) {
        case SecPlayer: updatePlayer(in); break;
        case SecBag: updateBag(in); break;
        case SecResidents: updateResidents(in); break;
        case SecMoves: updateMoves(in); break;
        case SecReactions: updateReactions(in); break;
        case SecCatalogue:
        case SecCollection: updateCatalogue(in); break;
        case SecQuests: updateQuests(in); break;
        case SecFlags: updateFlags(in); break;
        case SecSave: updateSave(in); break;
    }
}

void App::drawSidebar(Canvas& c) {
    int y0 = theme::headerH;
    int h = theme::H - theme::headerH - theme::footerH;
    c.fill(0, y0, theme::sideW, h, theme::bg2);
    c.fill(theme::sideW, y0, 1, h, theme::line);
    int y = y0 + 9;
    for (int i = 0; i < SecCount; i++) {
        bool sel = i == sec_;
        int rh = 53;
        if (sel) {
            if (!content_) {
                c.roundRect(12, y, theme::sideW - 24, rh, 14, theme::accent.alpha(40));
                c.roundRectStroke(12, y, theme::sideW - 24, rh, 14, 2.5f, theme::accent);
            } else {
                c.roundRect(12, y, theme::sideW - 24, rh, 14, Color(255, 255, 255, 16));
            }
        }
        c.roundRect(28, y + 15, 24, 24, 8, kSecColor[i].alpha(sel ? 255 : 140));
        fonts.draw(c, 66, y + 4, kSecNames[i], 20, sel ? theme::text : theme::dim, sel);
        fonts.draw(c, 66, y + 29, kSecSub[i], 15, sel ? theme::dim : theme::faint, false, theme::sideW - 84);
        y += rh + 4;
    }
}

void App::drawEditor(Canvas& c) {
    drawHeader(c);
    drawSidebar(c);
    ui::Rect r{theme::sideW + 1, theme::headerH, theme::W - theme::sideW - 1, theme::H - theme::headerH - theme::footerH};
    c.pushClip(r);
    switch (sec_) {
        case SecPlayer: drawPlayer(c, r); break;
        case SecBag: drawBag(c, r); break;
        case SecResidents: drawResidents(c, r); break;
        case SecMoves: drawMoves(c, r); break;
        case SecReactions: drawReactions(c, r); break;
        case SecCatalogue:
        case SecCollection: drawCatalogue(c, r); break;
        case SecQuests: drawQuests(c, r); break;
        case SecFlags: drawFlags(c, r); break;
        case SecSave: drawSave(c, r); break;
    }
    c.popClip();
    if (modals_.empty()) drawHints(c, editorHints());
}

// Section title helper
static void sectionTitle(App& a, Canvas& c, ui::Rect r, const std::string& title, const std::string& sub) {
    a.fonts.draw(c, r.x + 36, r.y + 22, title, 30, theme::text, true);
    a.fonts.draw(c, r.x + 36, r.y + 62, sub, 18, theme::dim, false, r.w - 72);
}

// ------------------------------------------------------------------ Player
void App::updatePlayer(const Input& in) {
    SaveFile& s = session_->common();
    int rows = s.lifeCoinsEditable() ? 3 : 2;
    if (in.has(BtnUp)) playerNav_.move(-1, rows, rows);
    if (in.has(BtnDown)) playerNav_.move(1, rows, rows);
    int row = playerNav_.sel;
    if (!s.lifeCoinsEditable() && row >= 1) row++;  // skip coins
    int lr = (in.has(BtnRight) ? 1 : 0) - (in.has(BtnLeft) ? 1 : 0);
    try {
        if (row == 0 && in.has(BtnA)) {
            std::string name;
            if (platform.keyboard("Player name (max 24 bytes)", s.playerName(), false, 24, name) && name != s.playerName()) {
                s.setPlayerName(name);
                toast("Name changed to " + name);
            }
        } else if (row == 1) {
            if (in.has(BtnA)) {
                int v;
                if (askNumber("Life Coins (0-999,999)", s.lifeCoins(), 0, SaveLayout::LifeCoinsMax, v)) s.setLifeCoins(v);
            }
        } else if (row == 2 && (lr || in.has(BtnA))) {
            int li = (game::languageIndex() + (lr ? lr : 1) + kLanguageCount) % kLanguageCount;
            game::setLanguage(li);
            catalogueinfo::invalidate();
            refreshLists();
        }
    } catch (const SaveError& e) {
        toast(e.what(), true);
    }
}

void App::drawPlayer(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    sectionTitle(*this, c, r, "Player", "Your Ditto's name and Life Coins. Text language only changes how names show here.");
    int x = r.x + 36, w = r.w - 72, y = r.y + 104;
    struct Row {
        std::string label, value;
        int real;
    };
    std::vector<Row> rows;
    std::string name;
    try {
        name = s.playerName();
    } catch (...) {
        name = "?";
    }
    rows.push_back({"Player name", name, 0});
    if (s.lifeCoinsEditable()) rows.push_back({"Life Coins", fmtInt(s.lifeCoins()), 1});
    rows.push_back({"Game text language", kLanguageNames[game::languageIndex()], 2});
    for (size_t i = 0; i < rows.size(); i++) {
        bool sel = content_ && (int)i == playerNav_.sel;
        c.roundRect(x, y, w, 66, 16, theme::panel);
        rowBg(c, x, y, w, 66, sel, true);
        fonts.draw(c, x + 26, y + 20, rows[i].label, 21, theme::dim);
        int vx = x + w - 26;
        if (rows[i].real == 2) {
            fonts.draw(c, vx, y + 18, ">", 22, sel ? theme::accent : theme::faint, true, -1, Align::Right);
            vx -= 26;
        }
        int vw = fonts.draw(c, vx, y + 18, rows[i].value, 23, theme::text, true, w - 300, Align::Right);
        if (rows[i].real == 2)
            fonts.draw(c, vx - vw - 10, y + 18, "<", 22, sel ? theme::accent : theme::faint, true, -1, Align::Right);
        y += 78;
    }
    if (!s.lifeCoinsEditable()) {
        fonts.draw(c, x + 4, y, "Life Coins can be edited on save version 2.0.1 or later.", 17, theme::faint);
        y += 30;
    }

    // Overview cards
    y += 14;
    fonts.draw(c, x, y, "Overview", 22, theme::text, true);
    y += 40;
    int cw = (w - 3 * 16) / 4, ch = 128;
    struct Card {
        std::string title, value;
        float t;
        Color col;
    };
    std::vector<Card> cards;
    int items = 0;
    for (int i = 0; i < SaveLayout::MainInventoryCount; i++)
        if (!s.item(i).isEmpty()) items++;
    cards.push_back({"Bag slots used", std::to_string(items) + " / 120", items / 120.0f, theme::warn});
    int res = 0;
    for (int i = 0; i < s.villagerCount(); i++)
        if (!s.villager(i).isEmpty()) res++;
    cards.push_back({"Residents", s.villagerCount() ? std::to_string(res) : "n/a", s.villagerCount() ? 1.0f : 0.0f, theme::accent});
    if (s.hasCatalogue()) {
        auto cat = s.catalogue();
        int done = cat.count(CatalogueType::Pokedex);
        auto& dex = cat.entries(CatalogueType::Pokedex);
        cards.push_back({"Pokédex registered", std::to_string(done) + " / " + std::to_string(dex.size()), dex.empty() ? 0 : (float)done / dex.size(), theme::pink});
        int rec = cat.count(CatalogueType::Crafting);
        auto& rl = cat.entries(CatalogueType::Crafting);
        cards.push_back({"Recipes learned", std::to_string(rec) + " / " + std::to_string(rl.size()), rl.empty() ? 0 : (float)rec / rl.size(), theme::accent2});
    } else {
        cards.push_back({"Pokédex", "n/a", 0, theme::pink});
        cards.push_back({"Recipes", "n/a", 0, theme::accent2});
    }
    for (size_t i = 0; i < cards.size(); i++) {
        int cx = x + (int)i * (cw + 16);
        c.roundRect(cx, y, cw, ch, 16, theme::panel);
        fonts.draw(c, cx + 20, y + 18, cards[i].title, 17, theme::dim, false, cw - 40);
        fonts.draw(c, cx + 20, y + 48, cards[i].value, 26, theme::text, true, cw - 40);
        progressBar(c, cx + 20, y + 98, cw - 40, 8, cards[i].t, cards[i].col);
    }
    y += ch + 22;
    std::string info = "Save version " + std::string(s.layout().label) + "  ·  " + std::to_string(session_->files().size()) +
                       " files  ·  " + current_.detail;
    fonts.draw(c, x, y, info, 16, theme::faint, false, w);
}

// ------------------------------------------------------------------ Bag
void App::updateBag(const Input& in) {
    int count = bagTab_ == 0 ? SaveLayout::MainInventoryCount : SaveLayout::InventoryCount - SaveLayout::MainInventoryCount;
    int cols = bagTab_ == 0 ? 12 : 10;
    if (in.has(BtnX)) {
        bagTab_ ^= 1;
        bagSel_ = 0;
        return;
    }
    if (in.has(BtnLeft)) bagSel_ = (bagSel_ % cols == 0) ? bagSel_ + cols - 1 : bagSel_ - 1;
    if (in.has(BtnRight)) bagSel_ = (bagSel_ % cols == cols - 1) ? bagSel_ - cols + 1 : bagSel_ + 1;
    if (in.has(BtnUp)) bagSel_ = bagSel_ - cols < 0 ? bagSel_ + count - cols : bagSel_ - cols;
    if (in.has(BtnDown)) bagSel_ = bagSel_ + cols >= count ? bagSel_ % cols : bagSel_ + cols;
    bagSel_ = std::clamp(bagSel_, 0, count - 1);
    int slot = (bagTab_ == 0 ? 0 : SaveLayout::MainInventoryCount) + bagSel_;
    if (in.has(BtnA)) openSlotEditor(slot);
    if (in.has(BtnY)) {
        Item it = session_->common().item(slot);
        if (!it.isEmpty()) {
            std::string n = itemName(it.itemId());
            confirm("Clear this slot?", "Remove " + n + " x" + std::to_string(it.count()) + " from slot " + std::to_string(bagSel_ + 1) + ".",
                    "Clear slot", [this, slot] {
                        session_->common().item(slot).set(0, 0);
                        toast("Slot cleared");
                    });
        }
    }
}

void App::drawBag(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    sectionTitle(*this, c, r, bagTab_ == 0 ? "Bag" : "Secondary bar",
                 bagTab_ == 0 ? "All 120 bag slots, in game order. Press X for the secondary bar."
                              : "The 10 slots of the secondary bar. Press X for the bag.");
    int base = bagTab_ == 0 ? 0 : SaveLayout::MainInventoryCount;
    int count = bagTab_ == 0 ? SaveLayout::MainInventoryCount : SaveLayout::InventoryCount - SaveLayout::MainInventoryCount;
    int cols = bagTab_ == 0 ? 12 : 10;
    int cell = 44, gap = 4;
    int gx = r.x + 36, gy = r.y + 100;
    for (int i = 0; i < count; i++) {
        int cx = gx + (i % cols) * (cell + gap), cy = gy + (i / cols) * (cell + gap);
        Item it = s.item(base + i);
        bool sel = i == bagSel_;
        c.roundRect(cx, cy, cell, cell, 10, it.isEmpty() ? theme::bg2 : theme::panel);
        if (!it.isEmpty()) {
            const ui::Image* img = ui::itemIcon(it.itemId());
            if (img) c.image(*img, cx + 3, cy + 2, cell - 6, cell - 6);
            if (it.count() > 1) {
                std::string n = std::to_string(it.count());
                int tw = fonts.width(n, 14, true);
                c.roundRect(cx + cell - tw - 9, cy + cell - 19, tw + 8, 17, 8, Color(0, 0, 0, 170));
                fonts.draw(c, cx + cell - tw - 5, cy + cell - 19, n, 14, theme::text, true);
            }
        }
        if (sel) c.roundRectStroke(cx - 3, cy - 3, cell + 6, cell + 6, 12, 3, content_ ? theme::accent : theme::faint);
    }
    // Detail panel
    int px = gx + 12 * (cell + gap) + 24, pw = r.x + r.w - px - 36, py = gy;
    int ph = 10 * (cell + gap) - gap;
    panel(c, px, py, pw, ph);
    Item it = s.item(base + bagSel_);
    int cx = px + pw / 2;
    std::string slotText = (bagTab_ == 0 ? "Slot " : "Bar slot ") + std::to_string(bagSel_ + 1);
    fonts.draw(c, cx, py + 20, slotText, 17, theme::dim, false, -1, Align::Center);
    c.circle((float)cx, py + 120.0f, 68, Color(255, 255, 255, 12));
    if (!it.isEmpty()) {
        const ui::Image* img = ui::itemIcon(it.itemId());
        if (img) c.image(*img, cx - 56, py + 64, 112, 112);
        auto lines = fonts.wrap(itemName(it.itemId()), 23, pw - 40, true);
        int ty = py + 204;
        for (size_t i = 0; i < lines.size() && i < 2; i++) {
            fonts.draw(c, cx, ty, lines[i], 23, theme::text, true, pw - 30, Align::Center);
            ty += 30;
        }
        fonts.draw(c, cx, ty + 4, "#" + pad4(it.itemId()), 17, theme::faint, false, -1, Align::Center);
        ty += 44;
        badge(c, cx, ty, "x " + std::to_string(it.count()), theme::warn.alpha(60), theme::warn, Align::Center);
        ty += 46;
        std::string paint = it.paintDescription();
        if (!paint.empty()) {
            auto pl = fonts.wrap(paint, 17, pw - 40);
            for (auto& l : pl) {
                fonts.draw(c, cx, ty, l, 17, theme::dim, false, -1, Align::Center);
                ty += 24;
            }
        } else if (it.paintCount() > 0) {
            fonts.draw(c, cx, ty, "Paintable", 17, theme::faint, false, -1, Align::Center);
        }
    } else {
        fonts.draw(c, cx, py + 108, "Empty", 22, theme::faint, true, -1, Align::Center);
        fonts.draw(c, cx, py + 220, "Press A to add an item", 18, theme::dim, false, -1, Align::Center);
    }
}

// ------------------------------------------------------------------ Residents
void App::buildResidents() {
    SaveFile& s = session_->common();
    std::vector<int> areas;
    for (int i = 0; i < s.villagerCount(); i++) {
        Villager v = s.villager(i);
        if (!v.isEmpty()) areas.push_back(v.home().stageId());
    }
    std::sort(areas.begin(), areas.end());
    areas.erase(std::unique(areas.begin(), areas.end()), areas.end());
    resAreas_.assign(1, -1);
    resAreas_.insert(resAreas_.end(), areas.begin(), areas.end());
    resArea_ = std::clamp(resArea_, 0, (int)resAreas_.size() - 1);
    int area = resAreas_[resArea_];
    resList_.clear();
    for (int i = 0; i < s.villagerCount(); i++) {
        Villager v = s.villager(i);
        if (v.isEmpty() || (area >= 0 && v.home().stageId() != area)) continue;
        if (!matches(villagerName(i), i, resSearch_)) continue;
        resList_.push_back(i);
    }
    std::sort(resList_.begin(), resList_.end(), [this](int a, int b) {
        std::string na = villagerName(a), nb = villagerName(b);
        return na != nb ? na < nb : a < b;
    });
    resNav_.clamp((int)resList_.size(), 7);
}

void App::updateResidents(const Input& in) {
    SaveFile& s = session_->common();
    if (s.villagerCount() == 0) return;
    if (in.has(BtnUp)) resNav_.move(-1, (int)resList_.size(), 7);
    if (in.has(BtnDown)) resNav_.move(1, (int)resList_.size(), 7);
    if (in.has(BtnL) || in.has(BtnR)) {
        int n = (int)resAreas_.size();
        resArea_ = (resArea_ + (in.has(BtnR) ? 1 : n - 1)) % n;
        resNav_ = ListNav();
        buildResidents();
    }
    if (in.has(BtnY)) {
        std::string q;
        if (platform.keyboard("Search residents", resSearch_, false, 30, q)) {
            resSearch_ = q;
            resNav_ = ListNav();
            buildResidents();
        }
    }
    if (in.has(BtnA) && !resList_.empty()) openVillagerEditor(resList_[resNav_.sel]);
    if (in.has(BtnX) && !resList_.empty()) {
        std::string scope = resAreas_[resArea_] < 0 ? "every resident" : "every resident in " + areaName(resAreas_[resArea_]);
        auto list = resList_;
        confirm("Max out friendship?",
                "Sets friendship to " + std::to_string(Villager::FriendshipTierMaximum) + " for " + scope +
                    " shown in the list (" + std::to_string(list.size()) + "). Higher values are kept.",
                "Max friendship", [this, list] {
                    int n = 0;
                    for (int i : list) {
                        Villager v = session_->common().villager(i);
                        if (v.friendship() < Villager::FriendshipTierMaximum) {
                            v.setFriendship(Villager::FriendshipTierMaximum);
                            n++;
                        }
                    }
                    toast("Friendship maxed for " + std::to_string(n) + " residents");
                });
    }
}

void App::drawResidents(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    sectionTitle(*this, c, r, "Residents", "Friendship levels and the name conversation for each Pokémon living in your town.");
    int x = r.x + 36, w = r.w - 72, y = r.y + 100;
    if (s.villagerCount() == 0) {
        fonts.draw(c, x, y + 20, "Resident editing needs save version 2.0.1 or later.", 21, theme::dim);
        return;
    }
    // Filter bar
    std::string areaLabel = resAreas_[resArea_] < 0 ? "All areas" : areaName(resAreas_[resArea_]);
    int bx = x;
    c.roundRect(bx, y, 300, 40, 20, theme::panel);
    buttonGlyph(c, bx + 24, y + 20, "L");
    fonts.draw(c, bx + 150, y + 9, areaLabel, 18, theme::text, true, 200, Align::Center);
    buttonGlyph(c, bx + 276, y + 20, "R");
    bx += 316;
    c.roundRect(bx, y, 300, 40, 20, theme::panel);
    buttonGlyph(c, bx + 24, y + 20, "Y");
    fonts.draw(c, bx + 48, y + 9, resSearch_.empty() ? "Search" : resSearch_, 18, resSearch_.empty() ? theme::faint : theme::text, false, 230);
    fonts.draw(c, x + w, y + 10, std::to_string(resList_.size()) + " residents", 18, theme::dim, false, -1, Align::Right);
    y += 56;
    int rowH = 58;
    for (int i = 0; i < 7 && resNav_.top + i < (int)resList_.size(); i++) {
        int idx = resNav_.top + i;
        int vi = resList_[idx];
        Villager v = s.villager(vi);
        int ry = y + i * rowH;
        bool sel = idx == resNav_.sel;
        rowBg(c, x - 8, ry, w + 16, rowH - 6, sel, content_);
        drawIcon(c, ui::villagerIcon(vi), x, ry + 3, 46);
        fonts.draw(c, x + 62, ry + 4, villagerName(vi), 21, theme::text, sel, 300);
        fonts.draw(c, x + 62, ry + 29, v.home().type() ? areaName(v.home().stageId()) : "No home", 15, theme::dim, false, 300);
        int bx2 = x + 400, bw = w - 400 - 150;
        int maxF = std::max<int>(Villager::FriendshipTierMaximum, v.friendship());
        progressBar(c, bx2, ry + 20, bw, 10, (float)v.friendship() / maxF, theme::pink);
        fonts.draw(c, x + w - 8, ry + 12, std::to_string(v.friendship()) + " / " + std::to_string(Villager::FriendshipTierMaximum), 18,
                   theme::dim, false, -1, Align::Right);
    }
    if (resList_.empty()) fonts.draw(c, x, y + 20, "No residents match.", 20, theme::dim);
}

// ------------------------------------------------------------------ Moves
void App::buildMoves() {
    moveList_.clear();
    auto& names = game::strings().skills;
    for (int i = 0; i < (int)names.size(); i++)
        if (Skill::isPublic(i) && !names[i].empty()) moveList_.push_back(i);
    moveNav_.clamp((int)moveList_.size(), 10);
}

void App::updateMoves(const Input& in) {
    SaveFile& s = session_->common();
    if (!s.hasAbilities()) return;
    if (in.has(BtnUp)) moveNav_.move(-1, (int)moveList_.size(), 10);
    if (in.has(BtnDown)) moveNav_.move(1, (int)moveList_.size(), 10);
    if (moveList_.empty()) return;
    int idx = moveList_[moveNav_.sel];
    if (in.has(BtnA)) {
        auto ab = s.abilities();
        auto* m = new MenuModal;
        m->title = game::strings().skills[idx];
        m->icon = ui::skillIcon(idx);
        m->subtitle = ab.isSkillLearned(idx) ? "Learned · used " + fmtInt(ab.skill(idx).uses()) + " times" : "Not learned yet";
        bool learned = ab.isSkillLearned(idx);
        m->options.push_back({learned ? "Already learned" : "Learn this move",
                              learned ? "Nothing to do" : "Also adds it to the move wheel if there's room", !learned,
                              [this, idx] {
                                  auto a = session_->common().abilities();
                                  a.learnSkill(idx);
                                  toast(game::strings().skills[idx] + " learned");
                              }});
        if (PlayerAbilities::hasFoodBoost(idx)) {
            bool on = ab.isFoodBoostUnlocked(idx);
            bool can = ab.canUnlockFoodBoost(idx);
            m->options.push_back({on ? "Food boost unlocked" : "Unlock food boost",
                                  on ? "Already unlocked" : can ? "Lets food power up this move" : (idx == 10 ? "Learn the move and unlock Dive first" : "Learn the move first"),
                                  !on && can, [this, idx] {
                                      try {
                                          session_->common().abilities().unlockFoodBoost(idx);
                                          toast("Food boost unlocked");
                                      } catch (const SaveError& e) {
                                          toast(e.what(), true);
                                      }
                                  }});
        }
        if (idx == 10) {
            bool on = ab.diveUnlocked();
            bool can = ab.isSkillLearned(10);
            m->options.push_back({on ? "Dive unlocked" : "Unlock Dive", on ? "Already unlocked" : can ? "Underwater exploration (Bubbly Basin)" : "Learn Surf first",
                                  !on && can, [this] {
                                      session_->common().abilities().unlockDive();
                                      toast("Dive unlocked");
                                  }});
        }
        if (idx == 3) {
            bool on = ab.liquidAbsorptionUnlocked();
            bool can = ab.skill(3).learned();
            m->options.push_back({on ? "Absorption unlocked" : "Unlock liquid absorption", on ? "Already unlocked" : can ? "Water Gun can soak up liquids" : "Learn Water Gun first",
                                  !on && can, [this] {
                                      session_->common().abilities().unlockLiquidAbsorption();
                                      toast("Liquid absorption unlocked");
                                  }});
        }
        for (size_t k = 0; k < m->options.size(); k++)
            if (m->options[k].enabled) {
                m->nav.sel = (int)k;
                break;
            }
        push(m);
    }
    if (in.has(BtnX)) {
        confirm("Learn every move?", "Learns all " + std::to_string(moveList_.size()) +
                                         " moves, including Surf and Glide permissions. Food boosts and Dive stay as they are.",
                "Learn all", [this] {
                    auto a = session_->common().abilities();
                    for (int i : moveList_) a.learnSkill(i);
                    toast("All moves learned");
                });
    }
}

void App::drawMoves(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    sectionTitle(*this, c, r, "Moves", "Ditto's transformation moves. Food boosts and Dive are unlocked per move.");
    int x = r.x + 36, w = r.w - 72, y = r.y + 104;
    if (!s.hasAbilities()) {
        fonts.draw(c, x, y + 20, "Moves need save version 2.0.1 or later.", 21, theme::dim);
        return;
    }
    auto ab = s.abilities();
    int learned = 0;
    for (int i : moveList_)
        if (ab.isSkillLearned(i)) learned++;
    fonts.draw(c, x + w, y - 40, std::to_string(learned) + " of " + std::to_string(moveList_.size()) + " learned", 18, theme::dim, false, -1, Align::Right);
    int rowH = 48;
    for (int i = 0; i < 10 && moveNav_.top + i < (int)moveList_.size(); i++) {
        int li = moveNav_.top + i;
        int idx = moveList_[li];
        int ry = y + i * rowH;
        bool sel = li == moveNav_.sel;
        rowBg(c, x - 8, ry, w + 16, rowH - 4, sel, content_);
        drawIcon(c, ui::skillIcon(idx), x, ry + 2, 40);
        bool on = ab.isSkillLearned(idx);
        int nw = fonts.draw(c, x + 56, ry + 9, game::strings().skills[idx], 21, on ? theme::text : theme::dim, sel, 220);
        if (on) fonts.draw(c, x + 56 + nw + 14, ry + 13, "used " + fmtInt(ab.skill(idx).uses()) + "x", 16, theme::faint);
        int bx = x + w;
        badge(c, bx, ry + 8, on ? "Learned" : "Not learned", on ? theme::accent.alpha(55) : Color(255, 255, 255, 18),
              on ? theme::accent : theme::faint, Align::Right);
        bx -= fonts.width(on ? "Learned" : "Not learned", 17, true) + 32;
        if (PlayerAbilities::hasFoodBoost(idx)) {
            bool f = ab.isFoodBoostUnlocked(idx);
            badge(c, bx, ry + 8, f ? "Food boost" : "No food boost", f ? theme::warn.alpha(55) : Color(255, 255, 255, 12),
                  f ? theme::warn : theme::faint, Align::Right);
            bx -= fonts.width(f ? "Food boost" : "No food boost", 17, true) + 32;
        }
        if (idx == 10) {
            bool d = ab.diveUnlocked();
            badge(c, bx, ry + 8, d ? "Dive" : "No Dive", d ? theme::accent2.alpha(55) : Color(255, 255, 255, 12), d ? theme::accent2 : theme::faint, Align::Right);
        }
        if (idx == 3) {
            bool d = ab.liquidAbsorptionUnlocked();
            badge(c, bx, ry + 8, d ? "Absorption" : "No absorption", d ? theme::accent2.alpha(55) : Color(255, 255, 255, 12), d ? theme::accent2 : theme::faint, Align::Right);
        }
    }
}

// ------------------------------------------------------------------ Reactions
void App::buildReactions() {
    reactList_.clear();
    auto& names = game::strings().reactions;
    for (int i = 0; i < (int)names.size(); i++)
        if (Reaction::isPublic(i) && session_->common().layout().knows("reaction", i)) reactList_.push_back(i);
    reactNav_.clamp((int)reactList_.size(), 8);
}

void App::updateReactions(const Input& in) {
    SaveFile& s = session_->common();
    if (!s.hasAbilities()) return;
    int d = listDelta(in, 8);
    if (d) reactNav_.move(d, (int)reactList_.size(), 8);
    if (reactList_.empty()) return;
    int idx = reactList_[reactNav_.sel];
    if (in.has(BtnA)) {
        auto ab = s.abilities();
        if (ab.reaction(idx).learned()) toast("Already learned");
        else {
            ab.learnReaction(idx);
            toast(game::strings().reactions[idx] + " learned");
        }
    }
    if (in.has(BtnX))
        confirm("Learn every reaction?", "Learns all " + std::to_string(reactList_.size()) + " reactions and fills empty wheel slots.",
                "Learn all", [this] {
                    auto a = session_->common().abilities();
                    for (int i : reactList_) a.learnReaction(i);
                    toast("All reactions learned");
                });
}

void App::drawReactions(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    sectionTitle(*this, c, r, "Reactions", "Emotes for Ditto. Learning one also places it on the reaction wheel if a slot is free.");
    int x = r.x + 36, w = r.w - 72, y = r.y + 104;
    if (!s.hasAbilities()) {
        fonts.draw(c, x, y + 20, "Reactions need save version 2.0.1 or later.", 21, theme::dim);
        return;
    }
    auto ab = s.abilities();
    int learned = 0;
    for (int i : reactList_)
        if (ab.reaction(i).learned()) learned++;
    fonts.draw(c, x + w, y - 40, std::to_string(learned) + " of " + std::to_string(reactList_.size()) + " learned", 18, theme::dim, false, -1, Align::Right);
    // two columns
    int colW = (w - 20) / 2, rowH = 56;
    int perCol = 8;
    int first = (reactNav_.sel / (perCol * 2)) * perCol * 2;
    for (int k = 0; k < perCol * 2 && first + k < (int)reactList_.size(); k++) {
        int li = first + k;
        int idx = reactList_[li];
        int cx = x + (k / perCol) * (colW + 20), ry = y + (k % perCol) * rowH;
        bool sel = li == reactNav_.sel;
        rowBg(c, cx - 6, ry, colW + 12, rowH - 6, sel, content_);
        drawIcon(c, ui::reactionIcon(idx), cx, ry + 2, 44);
        bool on = ab.reaction(idx).learned();
        fonts.draw(c, cx + 58, ry + 12, game::strings().reactions[idx], 20, on ? theme::text : theme::dim, sel, colW - 190);
        c.circle(cx + colW - 18.0f, ry + 24.0f, 9, on ? theme::accent : Color(255, 255, 255, 30));
    }
    int pages = ((int)reactList_.size() + perCol * 2 - 1) / (perCol * 2);
    fonts.draw(c, x + w / 2, y + perCol * rowH + 4, "Page " + std::to_string(reactNav_.sel / (perCol * 2) + 1) + " of " + std::to_string(pages), 16, theme::faint, false, -1, Align::Center);
}

// ------------------------------------------------------------------ Catalogue
void App::buildCatalogue() {
    if (!session_->common().hasCatalogue()) {
        catList_.clear();
        return;
    }
    catList_.clear();
    for (auto& e : session_->common().catalogue().entries((CatalogueType)catType()))
        if (matches(e.text, e.value, catSearch_[catType()])) catList_.push_back(e);
    catNav_[catType()].clamp((int)catList_.size(), 7);
}

void App::updateCatalogue(const Input& in) {
    SaveFile& s = session_->common();
    if (!s.hasCatalogue()) return;
    if (in.has(BtnL) || in.has(BtnR)) {
        int& tab = catTab_[sec_ == SecCollection];
        tab = (tab + (in.has(BtnR) ? 1 : catTabs() - 1)) % catTabs();
        buildCatalogue();
        return;
    }
    ListNav& nav = catNav_[catType()];
    if (in.has(BtnUp)) nav.move(-1, (int)catList_.size(), 7);
    if (in.has(BtnDown)) nav.move(1, (int)catList_.size(), 7);
    if (in.has(BtnLeft)) nav.move(-7, (int)catList_.size(), 7);
    if (in.has(BtnRight)) nav.move(7, (int)catList_.size(), 7);
    auto type = (CatalogueType)catType();
    if (in.has(BtnY)) {
        std::string q;
        if (platform.keyboard("Search " + std::string(catalogueinfo::title(type)), catSearch_[catType()], false, 30, q)) {
            catSearch_[catType()] = q;
            nav = ListNav();
            buildCatalogue();
        }
    }
    if (in.has(BtnA) && !catList_.empty()) {
        auto cat = s.catalogue();
        int v = catList_[nav.sel].value;
        if (cat.canUnlock(type, v)) {
            try {
                cat.unlock(type, v);
                toast(catList_[nav.sel].text + ": " + catalogueinfo::status(type, 2));
            } catch (const SaveError& e) {
                toast(e.what(), true);
            }
        } else {
            toast("Already " + lower(catalogueinfo::status(type, 2)));
        }
    }
    if (in.has(BtnX)) {
        std::string what = catalogueinfo::title(type);
        confirm(std::string(catalogueinfo::action(type, true)) + "?",
                "Marks every " + what + " entry as " + lower(catalogueinfo::status(type, 2)) +
                    ". This can unlock things earlier than the story would.",
                catalogueinfo::action(type, true), [this, type] {
                    try {
                        int n = session_->common().catalogue().unlockAll(type);
                        toast(std::to_string(n) + " entries updated");
                    } catch (const SaveError& e) {
                        toast(e.what(), true);
                    }
                });
    }
}

void App::drawCatalogue(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    if (sec_ == SecCollection)
        sectionTitle(*this, c, r, "Collection", "Outfits, hairstyles, Human Records, Ancient Artifacts, Highlight Reel and photo extras.");
    else
        sectionTitle(*this, c, r, "Catalogue", "Register Pokédex entries, record habitats, learn crafting recipes and cooking.");
    int x = r.x + 36, w = r.w - 72, y = r.y + 100;
    if (!s.hasCatalogue()) {
        fonts.draw(c, x, y + 20, "This section needs save version 2.0.1 or later.", 21, theme::dim);
        return;
    }
    auto type = (CatalogueType)catType();
    auto cat = s.catalogue();
    // Tabs
    int tx = x;
    buttonGlyph(c, tx + 14, y + 20, "L");
    tx += 36;
    for (int t = catFirst(); t < catFirst() + catTabs(); t++) {
        std::string name = catalogueinfo::title((CatalogueType)t);
        int tw = fonts.width(name, 19, true) + (sec_ == SecCollection ? 24 : 36);
        bool on = t == catType();
        c.roundRect(tx, y, tw, 40, 20, on ? theme::accent : theme::panel);
        fonts.draw(c, tx + tw / 2, y + 9, name, 19, on ? theme::bg : theme::dim, true, -1, Align::Center);
        tx += tw + (sec_ == SecCollection ? 4 : 8);
    }
    buttonGlyph(c, tx + 14, y + 20, "R");
    // Progress for this tab
    auto& all = cat.entries(type);
    int done = cat.count(type);
    fonts.draw(c, x + w, y + 64, std::to_string(done) + " / " + std::to_string(all.size()) + " " + lower(catalogueinfo::status(type, 2)), 18, theme::dim, false, -1, Align::Right);
    y += 54;
    // Search bar
    c.roundRect(x, y, 360, 38, 19, theme::panel);
    buttonGlyph(c, x + 22, y + 19, "Y");
    fonts.draw(c, x + 44, y + 8, catSearch_[catType()].empty() ? "Search" : catSearch_[catType()], 18,
               catSearch_[catType()].empty() ? theme::faint : theme::text, false, 290);
    progressBar(c, x + 380, y + 14, w - 380 - 260, 10, all.empty() ? 0 : (float)done / all.size(), theme::accent);
    y += 50;
    ListNav& nav = catNav_[catType()];
    int rowH = 54;
    for (int i = 0; i < 7 && nav.top + i < (int)catList_.size(); i++) {
        int li = nav.top + i;
        auto& e = catList_[li];
        int ry = y + i * rowH;
        bool sel = li == nav.sel;
        rowBg(c, x - 8, ry, w + 16, rowH - 6, sel, content_);
        const ui::Image* icon = nullptr;
        if (type == CatalogueType::Outfits || type == CatalogueType::Hairstyles) icon = ui::wardrobeIcon(e.value);
        else if (int item = catalogueinfo::item(type, e.value)) icon = ui::itemIcon(item);
        else if (type == CatalogueType::Pokedex) icon = ui::villagerIcon(catalogueinfo::resident(e.value));
        drawIcon(c, icon, x, ry + 2, 44);
        fonts.draw(c, x + 60, ry + 11, e.text, 20, theme::text, sel, w - 330);
        fonts.draw(c, x + w - 200, ry + 13, "#" + pad4(e.value), 16, theme::faint, false, -1, Align::Right);
        int st = cat.state(type, e.value);
        Color bg = st == 2 ? theme::accent.alpha(55) : st == 1 ? theme::warn.alpha(50) : Color(255, 255, 255, 14);
        Color fg = st == 2 ? theme::accent : st == 1 ? theme::warn : theme::faint;
        badge(c, x + w, ry + 10, catalogueinfo::status(type, st), bg, fg, Align::Right);
    }
    if (catList_.empty()) fonts.draw(c, x, y + 20, "Nothing matches.", 20, theme::dim);
}

// ------------------------------------------------------------------ Quests
struct QuestFilter {
    const char* name;
    unsigned states;  // bit per QuestState
};
static const QuestFilter kQuestFilters[] = {{"All states", 0xFFFFFFFF}, {"In progress", 1u << 2 | 1u << 3}, {"Not started", 1u << 1}, {"Done", 1u << 4}};

static std::string questSummary(const QuestInfo& q) {
    std::string out;
    int flags = 0;
    for (auto& e : q.done) {
        if (e.kind == 'f' || e.kind == 'u') flags++;
        else out += (out.empty() ? "" : ", ") + questinfo::describe(e);
    }
    if (flags) out += (out.empty() ? "" : ", ") + std::to_string(flags) + (flags == 1 ? " story flag" : " story flags");
    return out;
}

void App::buildQuests() {
    questList_.clear();
    SaveFile& s = session_->common();
    if (!s.hasQuests()) return;
    if (!s.layout().is300() && questArea_ == questinfo::AreaCount) questArea_ = 0;
    for (int id : s.questIds()) {
        if (questArea_ && questinfo::area(id) != questArea_ - 1) continue;
        if (!(kQuestFilters[questFilter_].states >> (s.questState(id) & 31) & 1)) continue;
        if (!matches(questinfo::title(id) + " " + questSummary(*questinfo::find(id)), id, questSearch_)) continue;
        questList_.push_back(id);
    }
    questNav_.clamp((int)questList_.size(), 6);
}

void App::openQuestMenu(int id) {
    SaveFile& s = session_->common();
    int state = s.questState(id);
    auto& q = *questinfo::find(id);
    auto* m = new MenuModal;
    m->title = questinfo::title(id);
    m->subtitle = "Quest " + std::to_string(id) + "  ·  " + questinfo::areaName(questinfo::area(id)) + "  ·  " + questinfo::stateName(state);
    std::string gives;
    bool fresh = state < (int)QuestState::InProgress;
    int skipped = q.doneOther + (fresh ? q.startOther : 0), n = 0;
    auto effects = q.done;
    if (fresh) effects.insert(effects.begin(), q.start.begin(), q.start.end());
    for (auto& e : effects)
        if (++n <= 8) gives += (n > 1 ? ", " : "") + questinfo::describe(e);
    if (n > 8) gives += " and " + std::to_string(n - 8) + " more";
    m->body = gives.empty() ? "PoKoHeX knows no rewards for this quest." : "Gives: " + gives + ".";
    if (skipped)
        m->body += " " + std::to_string(skipped) + (skipped == 1 ? " step" : " steps") +
                   " only the game can do (scenes, buildings, move-ins) would be skipped.";
    if (q.titleFromPlayer) m->body += " The title was mapped by a player and may be off.";
    auto add = [&](const std::string& label, const std::string& note, bool enabled, std::function<void()> run) {
        m->options.push_back({label, note, enabled, [this, run] {
                                  withCaution(questCaution_, "Quest editing", [this, run] {
                                      try {
                                          run();
                                      } catch (const SaveError& e) {
                                          toast(e.what(), true);
                                      }
                                      buildQuests();
                                  });
                              }});
    };
    bool done = state == (int)QuestState::Done;
    if (!effects.empty()) add("Complete with rewards", "Marks it done and applies the flags, moves and recipes above", !done, [this, id] {
        int left = session_->common().completeQuest(id);
        toast(left ? "Quest done. " + std::to_string(left) + (left == 1 ? " step was" : " steps were") + " left to the game" : "Quest done");
    });
    add(effects.empty() ? "Complete" : "Complete, state only", "Marks it done and changes nothing else", !done, [this, id] {
        session_->common().setQuestState(id, QuestState::Done);
        toast("Quest marked done");
    });
    add("Mark in progress", "Also applies what starting it gives", state != (int)QuestState::InProgress, [this, id] {
        session_->common().startQuest(id);
        toast("Quest marked in progress");
    });
    add("Mark not started", "Only the state changes; rewards stay", state != (int)QuestState::NotStarted, [this, id] {
        session_->common().setQuestState(id, QuestState::NotStarted);
        toast("Quest marked not started");
    });
    while (!m->options[m->nav.sel].enabled) m->nav.sel++;
    push(m);
}

void App::updateQuests(const Input& in) {
    SaveFile& s = session_->common();
    if (!s.hasQuests()) return;
    int n = (int)questList_.size();
    if (in.has(BtnUp)) questNav_.move(-1, n, 6);
    if (in.has(BtnDown)) questNav_.move(1, n, 6);
    if (in.has(BtnLeft)) questNav_.move(-6, n, 6);
    if (in.has(BtnRight)) questNav_.move(6, n, 6);
    bool rebuild = false;
    if (in.has(BtnL) || in.has(BtnR)) {
        int areas = questinfo::AreaCount + (s.layout().is300() ? 1 : 0);
        questArea_ = (questArea_ + (in.has(BtnR) ? 1 : areas - 1)) % areas;
        rebuild = true;
    }
    if (in.has(BtnX)) {
        questFilter_ = (questFilter_ + 1) % (int)(sizeof kQuestFilters / sizeof *kQuestFilters);
        rebuild = true;
    }
    if (in.has(BtnY)) {
        std::string q;
        if (platform.keyboard("Search quests", questSearch_, false, 30, q)) {
            questSearch_ = q;
            rebuild = true;
        }
    }
    if (rebuild) {
        questNav_ = ListNav();
        buildQuests();
        return;
    }
    if (in.has(BtnA) && n) openQuestMenu(questList_[questNav_.sel]);
}

void App::drawQuests(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    sectionTitle(*this, c, r, "Quests", "See where every quest stands, and finish one that is stuck.");
    int x = r.x + 36, w = r.w - 72, y = r.y + 96;
    if (!s.hasQuests()) {
        fonts.draw(c, x, y + 20, "Quests need save version 2.0.1 or later.", 21, theme::dim);
        return;
    }
    c.roundRect(x, y, w, 40, 12, theme::warn.alpha(40));
    fonts.draw(c, x + 18, y + 9, "Proceed with caution: back up your save before proceeding. Only edit stuck quests.", 17,
               theme::warn, true, w - 36);
    y += 52;
    c.roundRect(x, y, 330, 40, 20, theme::panel);
    buttonGlyph(c, x + 24, y + 20, "L");
    fonts.draw(c, x + 165, y + 9, questArea_ ? questinfo::areaName(questArea_ - 1) : "All areas", 18, theme::text, true, 240, Align::Center);
    buttonGlyph(c, x + 306, y + 20, "R");
    c.roundRect(x + 342, y, 190, 40, 20, theme::panel);
    buttonGlyph(c, x + 366, y + 20, "X");
    fonts.draw(c, x + 390, y + 9, kQuestFilters[questFilter_].name, 18, theme::text, true, 130);
    c.roundRect(x + 544, y, 230, 40, 20, theme::panel);
    buttonGlyph(c, x + 568, y + 20, "Y");
    fonts.draw(c, x + 592, y + 9, questSearch_.empty() ? "Search" : questSearch_, 18, questSearch_.empty() ? theme::faint : theme::text, false, 170);
    fonts.draw(c, x + w, y + 10, std::to_string(questList_.size()) + " quests", 18, theme::dim, false, -1, Align::Right);
    y += 52;
    int rowH = 62;
    for (int i = 0; i < 6 && questNav_.top + i < (int)questList_.size(); i++) {
        int li = questNav_.top + i, id = questList_[li];
        int ry = y + i * rowH;
        bool sel = li == questNav_.sel;
        auto& q = *questinfo::find(id);
        rowBg(c, x - 8, ry, w + 16, rowH - 6, sel, content_);
        fonts.draw(c, x + 8, ry + 17, pad4(id), 17, theme::faint);
        fonts.draw(c, x + 70, ry + 5, questinfo::title(id), 20, q.title.empty() ? theme::dim : theme::text, sel, w - 240);
        std::string gives = questSummary(q);
        fonts.draw(c, x + 70, ry + 31, questinfo::areaName(questinfo::area(id)) + (gives.empty() ? "" : "  ·  " + gives), 15, theme::dim, false, w - 240);
        int st = s.questState(id);
        Color col = st == (int)QuestState::Done ? theme::accent : st == (int)QuestState::InProgress || st == (int)QuestState::Unlocked ? theme::warn : theme::faint;
        badge(c, x + w, ry + 14, questinfo::stateName(st), col.alpha(50), col, Align::Right);
    }
    if (questList_.empty()) fonts.draw(c, x, y + 20, "No quests match.", 20, theme::dim);
}

// ------------------------------------------------------------------ Flags
void App::buildFlags() {
    flagList_.clear();
    for (int i = 1; i < FunctionFlags::Count; i++) {
        if (flagKnown_ && !FunctionFlags::isKnown(i)) continue;
        if (!matches(FunctionFlags::name(i), i, flagSearch_)) continue;
        flagList_.push_back(i);
    }
    flagNav_.clamp((int)flagList_.size(), 7);
}

void App::updateFlags(const Input& in) {
    SaveFile& s = session_->common();
    if (!s.hasFlags()) return;
    int d = listDelta(in, 7);
    if (d) flagNav_.move(d, (int)flagList_.size(), 7);
    if (in.has(BtnX)) {
        flagKnown_ = !flagKnown_;
        flagNav_ = ListNav();
        buildFlags();
    }
    if (in.has(BtnY)) {
        std::string q;
        if (platform.keyboard("Search flags", flagSearch_, false, 30, q)) {
            flagSearch_ = q;
            flagNav_ = ListNav();
            buildFlags();
        }
    }
    if (in.has(BtnA) && !flagList_.empty()) {
        int i = flagList_[flagNav_.sel];
        auto f = s.flags();
        f.set(i, !f.get(i));
    }
}

void App::drawFlags(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    sectionTitle(*this, c, r, "Flags", "Feature and progress switches. Change these with care; keep a backup.");
    int x = r.x + 36, w = r.w - 72, y = r.y + 100;
    if (!s.hasFlags()) {
        fonts.draw(c, x, y + 20, "Flags need save version 2.0.1 or later.", 21, theme::dim);
        return;
    }
    c.roundRect(x, y, 300, 38, 19, theme::panel);
    buttonGlyph(c, x + 22, y + 19, "Y");
    fonts.draw(c, x + 44, y + 8, flagSearch_.empty() ? "Search" : flagSearch_, 18, flagSearch_.empty() ? theme::faint : theme::text, false, 240);
    badge(c, x + 316, y + 5, flagKnown_ ? "Known flags" : "All 249 flags", theme::panel2, theme::dim);
    fonts.draw(c, x + w, y + 9, std::to_string(flagList_.size()) + " shown", 18, theme::dim, false, -1, Align::Right);
    y += 52;
    auto f = s.flags();
    int rowH = 56;
    for (int i = 0; i < 7 && flagNav_.top + i < (int)flagList_.size(); i++) {
        int li = flagNav_.top + i;
        int id = flagList_[li];
        int ry = y + i * rowH;
        bool sel = li == flagNav_.sel;
        rowBg(c, x - 8, ry, w + 16, rowH - 6, sel, content_);
        fonts.draw(c, x + 8, ry + 13, pad4(id).substr(1), 18, theme::faint);
        fonts.draw(c, x + 70, ry + 12, FunctionFlags::name(id), 20, FunctionFlags::isKnown(id) ? theme::text : theme::dim, sel, w - 200);
        bool on = f.get(id);
        int tx = x + w - 64;
        c.roundRect(tx, ry + 10, 56, 30, 15, on ? theme::accent : theme::line);
        c.circle(on ? tx + 41.0f : tx + 15.0f, ry + 25.0f, 11, theme::text);
    }
}

// ------------------------------------------------------------------ Save & backups
void App::loadBackups() {
    backups_.clear();
    std::string dir = fsutil::join(platform.backupBase(), current_.key.empty() ? "save" : current_.key);
    auto names = fsutil::listDirs(dir);
    std::sort(names.rbegin(), names.rend());
    for (auto& n : names) {
        BackupInfo b;
        b.name = n;
        b.path = fsutil::join(dir, n);
        b.size = fsutil::treeSize(b.path);
        backups_.push_back(b);
    }
}

void App::writeChanges() {
    if (!session_) return;
    if (!session_->isEdited()) {
        toast("No changes to write");
        return;
    }
    std::string dir = newBackupDir();
    std::string what = current_.kind == SaveSource::Console ? "the console save"
                       : current_.kind == SaveSource::Zip ? "this zip" : "this folder";
    std::string zipNote = current_.kind == SaveSource::Zip ? " The zip is then rebuilt with the new file and checked." : "";
    auto* review = new ReviewModal;
    review->title = "Write these changes to " + what + "?";
    SaveFile before = session_->common().asOpened();
    review->changes = describeChanges(before, session_->common());
    if (review->changes.empty()) review->changes.push_back("Small internal changes only");
    review->body = "First a full backup of the current save is copied to " + dir +
                ". Then only G00/CMNDAT.BIN is replaced and read back to check it." + zipNote;
    review->onYes = [this, dir] {
                std::string err;
                setBusy("Backing up the current save...");
                if (!session_->backupTo(dir, err, [this](const std::string& f, int i, int n) {
                        busy_ = "Backing up " + std::to_string(i) + "/" + std::to_string(n) + "  " + f;
                        platform.present();
                    })) {
                    clearBusy();
                    message("Backup failed - nothing was written", err);
                    return;
                }
                setBusy("Writing G00/CMNDAT.BIN...");
                try {
                    session_->writeBack([this] { return platform.commit(); });
                } catch (const SaveError& e) {
                    clearBusy();
                    message("Write failed", std::string(e.what()) + "\n\nYour backup is at " + dir);
                    loadBackups();
                    return;
                }
                if (current_.kind == SaveSource::Zip) setBusy("Packing the zip...");
                if (!platform.finalize(err)) {
                    clearBusy();
                    message("Zip update failed", err + "\n\nYour backup is at " + dir);
                    loadBackups();
                    return;
                }
                clearBusy();
                loadBackups();
                toast("Saved! Backup kept in " + dir.substr(dir.find_last_of('/') + 1));
            };
    push(review);
}

bool App::backupNow() {
    std::string dir = newBackupDir("_manual");
    std::string err;
    setBusy("Backing up...");
    bool ok = session_->backupTo(dir, err);
    clearBusy();
    loadBackups();
    if (ok) toast("Backup created");
    else message("Backup failed", err);
    return ok;
}

void App::updateSave(const Input& in) {
    int n = 3 + (int)backups_.size();
    int d = listDelta(in, 6);
    if (d) saveNav_.move(d, n, 7);
    int sel = saveNav_.sel;
    if (in.has(BtnA)) {
        if (sel == 0) writeChanges();
        else if (sel == 1) backupNow();
        else if (sel == 2) {
            if (session_->isEdited())
                confirm("Revert all changes?", "Undo every edit since the save was opened (or last written).", "Revert", [this] {
                    session_->common().revert();
                    refreshLists();
                    toast("Changes reverted");
                });
            else
                toast("Nothing to revert");
        } else {
            BackupInfo b = backups_[sel - 3];
            std::string safety = newBackupDir("_before-restore");
            confirm("Restore this backup?",
                    "The save is replaced with backup " + b.name + ". The current save is backed up first to " + safety +
                        (session_->isEdited() ? ". Unsaved edits in PoKoHeX are discarded." : "."),
                    "Restore", [this, b, safety] {
                        std::string err;
                        setBusy("Backing up the current save...");
                        if (!session_->backupTo(safety, err)) {
                            clearBusy();
                            message("Restore cancelled", "Couldn't back up the current save first: " + err);
                            return;
                        }
                        setBusy("Restoring " + b.name + "...");
                        bool ok = restoreBackup(b.path, root_, [this] { return platform.commit(); }, err,
                                                [this](const std::string& f, int i, int total) {
                                                    busy_ = "Restoring " + std::to_string(i) + "/" + std::to_string(total) + "  " + f;
                                                    platform.present();
                                                });
                        if (ok && current_.kind == SaveSource::Zip) {
                            setBusy("Packing the zip...");
                            ok = platform.finalize(err);
                        }
                        try {
                            session_.reset(new SaveSession(SaveSession::open(root_)));
                        } catch (const SaveError& e) {
                            if (ok) err = e.what();
                            ok = false;
                        }
                        clearBusy();
                        loadBackups();
                        refreshLists();
                        if (ok) toast("Backup restored");
                        else message("Restore problem", err + "\n\nThe save from before the restore is in " + safety);
                    },
                    true);
        }
    }
    if (in.has(BtnY) && sel >= 3) {
        BackupInfo b = backups_[sel - 3];
        confirm("Delete this backup?", "Permanently deletes " + b.path + " (" + fmtSize(b.size) + ") from the SD card.", "Delete",
                [this, b] {
                    fsutil::removeTree(b.path, false);
                    loadBackups();
                    saveNav_.clamp(3 + (int)backups_.size(), 7);
                    toast("Backup deleted");
                },
                true);
    }
}

void App::drawSave(Canvas& c, ui::Rect r) {
    sectionTitle(*this, c, r, "Save & Backups", "Nothing reaches the console until you write. Every write and restore makes a backup first.");
    int x = r.x + 36, w = r.w - 72, y = r.y + 104;
    bool edited = session_->isEdited();
    struct Act {
        std::string title, sub;
        Color col;
    };
    Act acts[3] = {
        {current_.kind == SaveSource::Console ? "Write to console" : current_.kind == SaveSource::Zip ? "Write to zip" : "Write to folder",
         edited ? "Backs up first, then replaces G00/CMNDAT.BIN" : "No unsaved changes", edited ? theme::accent : theme::faint},
        {"Back up now", "Copies the whole save to the SD card", theme::accent2},
        {"Revert all changes", edited ? "Go back to the save as loaded" : "Nothing to revert", edited ? theme::warn : theme::faint},
    };
    int cw = (w - 32) / 3;
    for (int i = 0; i < 3; i++) {
        int cx = x + i * (cw + 16);
        bool sel = content_ && saveNav_.sel == i;
        c.roundRect(cx, y, cw, 104, 16, theme::panel);
        rowBg(c, cx, y, cw, 104, sel, true);
        c.roundRect(cx + 20, y + 22, 10, 60, 5, acts[i].col);
        fonts.draw(c, cx + 46, y + 20, acts[i].title, 20, theme::text, true, cw - 64);
        auto lines = fonts.wrap(acts[i].sub, 16, cw - 66);
        for (size_t k = 0; k < lines.size() && k < 2; k++) fonts.draw(c, cx + 46, y + 52 + (int)k * 22, lines[k], 16, theme::dim);
    }
    y += 130;
    fonts.draw(c, x, y, "Backups for this save", 22, theme::text, true);
    std::string where = fsutil::join(platform.backupBase(), current_.key);
    fonts.draw(c, x + w, y + 4, where, 15, theme::faint, false, w - 300, Align::Right);
    y += 42;
    if (backups_.empty()) {
        panel(c, x, y, w, 80);
        fonts.draw(c, x + 24, y + 26, "No backups yet. One is made automatically the first time you write.", 19, theme::dim);
        return;
    }
    int rows = 5, rowH = 52;
    int sel = saveNav_.sel - 3;
    int top = sel >= rows ? sel - rows + 1 : 0;
    for (int i = 0; i < rows && top + i < (int)backups_.size(); i++) {
        auto& b = backups_[top + i];
        int ry = y + i * rowH;
        bool s = content_ && top + i == sel;
        c.roundRect(x, ry, w, rowH - 6, 12, theme::panel);
        rowBg(c, x, ry, w, rowH - 6, s, true);
        std::string label = b.name;
        std::string kind = "Before write";
        if (label.find("_before-restore") != std::string::npos) kind = "Before restore";
        else if (label.find("_manual") != std::string::npos) kind = "Manual";
        fonts.draw(c, x + 20, ry + 11, label.substr(0, 19), 20, theme::text, s);
        badge(c, x + 300, ry + 9, kind, Color(255, 255, 255, 16), theme::dim);
        fonts.draw(c, x + w - 20, ry + 12, fmtSize(b.size), 18, theme::dim, false, -1, Align::Right);
    }
    if ((int)backups_.size() > rows)
        fonts.draw(c, x, y + rows * rowH + 2, std::to_string(backups_.size()) + " backups", 16, theme::faint);
}

}  // namespace app
