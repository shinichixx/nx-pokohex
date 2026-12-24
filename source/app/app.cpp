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
// Two palettes, picked by the system theme (App::setDark). Names describe the role, not the color.
namespace theme {
static bool dark = false;
static Color bg, card, slot, fill, thumb, track, line, text, dim, faint, accent, glyph, scrim, toast;
static Color green, orange, red, blue;  // for text; the fills below are too light to read on white
constexpr Color onAccent = rgb(0xFFFFFF);
constexpr Color fillGreen = rgb(0x34C759), fillOrange = rgb(0xFF9500), fillPink = rgb(0xFF2D55), danger = rgb(0xFF3B30);
constexpr int W = 1280, H = 720;
constexpr int sideW = 276, left = 318, right = 1252, hintY = 692;

static void apply(bool d) {
    dark = d;
    bg = rgb(d ? 0x000000 : 0xF2F2F7);
    card = rgb(d ? 0x1C1C1E : 0xFFFFFF);
    slot = rgb(d ? 0x2A2A2D : 0xF2F2F7);  // wells inside a card
    fill = rgb(d ? 0x38383B : 0xE3E3E8);  // controls and progress tracks
    thumb = rgb(d ? 0x636366 : 0xFFFFFF);
    track = rgb(d ? 0x48484A : 0xD1D1D6);
    line = rgb(d ? 0x38383B : 0xDCDCE1);
    text = rgb(d ? 0xFFFFFF : 0x000000);
    dim = rgb(d ? 0xA1A1A8 : 0x6C6C70);
    faint = rgb(d ? 0x7C7C80 : 0xAEAEB2);
    accent = rgb(d ? 0x0A84FF : 0x007AFF);
    glyph = rgb(d ? 0xD1D1D6 : 0x636366);
    scrim = Color(0, 0, 0, d ? 165 : 140);
    toast = rgb(d ? 0xF2F2F7 : 0x1C1C1E);
    green = rgb(d ? 0x30D158 : 0x248A3D);
    orange = rgb(d ? 0xFFB340 : 0xB25000);
    red = rgb(d ? 0xFF6961 : 0xD70015);
    blue = rgb(d ? 0x409CFF : 0x0062CC);
}
}  // namespace theme

static const char* kSecNames[] = {"Player", "Bag", "Residents", "Moves", "Reactions", "Catalogue",
                                  "Collection", "Quests", "Flags", "Save & Backups"};
static const char* kSecIcons[] = {"player", "bag", "residents", "moves", "reactions", "catalogue",
                                  "collection", "quests", "flags", "save"};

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
App::App(Platform& p, ui::Fonts& f) : platform(p), fonts(f) { theme::apply(p.darkTheme()); }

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
void App::card(Canvas& c, int x, int y, int w, int h) { c.roundRect(x, y, w, h, 20, theme::card); }

void App::sheet(Canvas& c, int x, int y, int w, int h) {
    c.shadow(x, y + 10, w, h, 28, 36, Color(0, 0, 0, 90));
    c.roundRect(x, y, w, h, 28, theme::card);
}

int App::text(Canvas& c, int x, int cy, const std::string& s, int size, Color col, bool bold, int maxW, Align align) {
    int off = (size + 2) / 5, cap = fonts.ascent(size) - off;
    return fonts.draw(c, x, cy - (cap + 1) / 2 - off, s, size, col, bold, maxW, align);
}

bool App::listRow(Canvas& c, int x, int y, int w, int h, int i, int sel, bool focused, int inset) {
    bool hot = i == sel && focused;
    if (i == sel) c.roundRect(x + 4, y, w - 8, h, 16, hot ? theme::accent : theme::fill);
    else if (i > 0 && i - 1 != sel) c.fill(x + inset, y, w - inset - 20, 1, theme::line);
    return hot;
}

int App::badge(Canvas& c, int right, int cy, const std::string& label, Color col, bool hot) {
    int w = fonts.width(label, 16, true) + 22;
    Color fg = hot ? theme::onAccent : col;
    c.roundRect(right - w, cy - 14, w, 28, 14, fg.alpha(hot ? 60 : 34));
    text(c, right - w / 2, cy, label, 16, fg, true, -1, Align::Center);
    return right - w - 10;
}

void App::toggle(Canvas& c, int right, int cy, bool on, bool hot) {
    int x = right - 54;
    c.roundRect(x, cy - 16, 54, 32, 16, on ? theme::fillGreen : hot ? theme::onAccent.alpha(90) : theme::track);
    c.circle(on ? x + 38.0f : x + 16.0f, (float)cy, 13, theme::onAccent);
}

void App::chevron(Canvas& c, int right, int cy, bool hot) {
    text(c, right, cy - 1, "›", 26, hot ? theme::onAccent : theme::faint, false, -1, Align::Right);
}

void App::searchField(Canvas& c, int x, int y, int w, const std::string& query) {
    c.roundRect(x, y, w, 42, 21, theme::fill);
    buttonGlyph(c, x + 22, y + 21, "Y");
    text(c, x + 46, y + 21, query.empty() ? "Search" : query, 18, query.empty() ? theme::dim : theme::text, false, w - 64);
}

void App::stepper(Canvas& c, int x, int y, int w, const std::string& label) {
    buttonGlyph(c, x + 13, y + 21, "L");
    c.roundRect(x + 36, y, w - 72, 42, 21, theme::fill);
    text(c, x + w / 2, y + 21, label, 18, theme::text, true, w - 96, Align::Center);
    buttonGlyph(c, x + w - 13, y + 21, "R");
}

void App::button(Canvas& c, int x, int y, int w, int h, const std::string& glyph, const std::string& label, Color bg, Color fg) {
    c.roundRect(x, y, w, h, h / 2.0f, bg);
    int gw = glyph.empty() ? 0 : 36, tw = fonts.width(label, 18, true);
    int tx = x + (w - tw - gw) / 2;
    if (gw) buttonGlyph(c, tx + 13, y + h / 2, glyph, fg, bg);
    text(c, tx + gw, y + h / 2, label, 18, fg, true);
}

void App::notice(Canvas& c, int x, int y, int w, const std::string& body) {
    card(c, x, y, w, 76);
    text(c, x + 24, y + 38, body, 19, theme::dim, false, w - 48);
}

void App::scrollbar(Canvas& c, int x, int y, int h, int top, int visible, int total) {
    if (total <= visible) return;
    int bh = std::max(30, h * visible / total);
    c.roundRect(x, y + (h - bh) * top / (total - visible), 5, bh, 2.5f, theme::faint);
}

void App::buttonGlyph(Canvas& c, int cx, int cy, const std::string& label) { buttonGlyph(c, cx, cy, label, theme::glyph, theme::bg); }

void App::buttonGlyph(Canvas& c, int cx, int cy, const std::string& label, Color bg, Color fg) {
    std::string s = label == "<>" ? "←→" : label;
    if (label.size() > 1) {
        int w = fonts.width(s, 14, true) + 18;
        c.roundRect(cx - w / 2, cy - 13, w, 26, 13, bg);
        text(c, cx, cy, s, 14, fg, true, -1, Align::Center);
    } else {
        c.circle((float)cx, (float)cy, 13, bg);
        text(c, cx, cy, s, 15, fg, true, -1, Align::Center);
    }
}

void App::drawHints(Canvas& c, const std::vector<std::pair<std::string, std::string>>& hints, bool dimmed) {
    int cy = theme::hintY, x = theme::right;
    Color label = dimmed ? theme::onAccent : theme::dim, bg = dimmed ? theme::onAccent : theme::glyph;
    Color fg = dimmed ? rgb(0x3A3A3C) : theme::bg;
    for (int i = (int)hints.size() - 1; i >= 0; i--) {
        auto& h = hints[i];
        x -= fonts.width(h.second, 18);
        text(c, x, cy, h.second, 18, label);
        int gw = h.first.size() > 1 ? fonts.width(h.first == "<>" ? "←→" : h.first, 14, true) + 18 : 26;
        x -= 8 + gw / 2;
        buttonGlyph(c, x, cy, h.first, bg, fg);
        x -= gw / 2 + 24;
    }
}

void App::drawIcon(Canvas& c, const ui::Image* img, int x, int y, int size, bool hot) {
    c.roundRect(x, y, size, size, size * 0.25f, hot ? theme::onAccent : theme::slot);
    int inset = size / 12;
    if (img) c.image(*img, x + inset, y + inset, size - 2 * inset, size - 2 * inset);
}

void App::progressBar(Canvas& c, int x, int y, int w, int h, float t, Color fill, bool hot) {
    c.roundRect(x, y, w, h, h / 2.0f, hot ? theme::onAccent.alpha(80) : theme::fill);
    int fw = (int)(w * std::clamp(t, 0.0f, 1.0f));
    if (fw > 0) c.roundRect(x, y, std::max(fw, h), h, h / 2.0f, hot ? theme::onAccent : fill);
}

// ------------------------------------------------------------------ modals
struct MessageModal : Modal {
    std::string title, body;
    bool update(App&, const Input& in) override { return !(in.has(BtnA) || in.has(BtnB)); }
    void draw(App& a, Canvas& c) override {
        auto lines = a.fonts.wrap(body, 19, 540);
        int w = 620, h = 168 + (int)lines.size() * 28;
        int x = (theme::W - w) / 2, y = (theme::H - h) / 2;
        a.sheet(c, x, y, w, h);
        a.text(c, x + w / 2, y + 46, title, 25, theme::text, true, 560, Align::Center);
        int cy = y + 88;
        for (auto& l : lines) {
            a.text(c, x + w / 2, cy, l, 19, theme::dim, false, -1, Align::Center);
            cy += 28;
        }
        a.button(c, x + 30, y + h - 80, w - 60, 52, "A", "OK", theme::accent, theme::onAccent);
    }
    std::vector<std::pair<std::string, std::string>> hints() const override { return {}; }  // on the button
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
        auto lines = a.fonts.wrap(body, 19, 560);
        int w = 640, h = 168 + (int)lines.size() * 28;
        int x = (theme::W - w) / 2, y = (theme::H - h) / 2;
        a.sheet(c, x, y, w, h);
        a.text(c, x + w / 2, y + 46, title, 25, theme::text, true, 580, Align::Center);
        int cy = y + 88;
        for (auto& l : lines) {
            a.text(c, x + w / 2, cy, l, 19, theme::dim, false, -1, Align::Center);
            cy += 28;
        }
        int bw = (w - 74) / 2, by = y + h - 80;
        a.button(c, x + 30, by, bw, 52, "B", "Cancel", theme::fill, theme::text);
        a.button(c, x + 44 + bw, by, bw, 52, "A", yes, danger ? theme::danger : theme::accent, theme::onAccent);
    }
    std::vector<std::pair<std::string, std::string>> hints() const override { return {}; }  // on the buttons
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
    bool showIds = true;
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
        int x = 200, y = 44, w = 880, h = 590;
        a.sheet(c, x, y, w, h);
        a.text(c, x + 32, y + 42, title, 26, theme::text, true, w - 64);
        int sx = x + 28, sy = y + 72, sw = w - 56;
        a.searchField(c, sx, sy, sw, query);
        a.text(c, sx + sw - 20, sy + 21, fmtInt((long long)view.size()) + " results", 17, theme::dim, false, -1, Align::Right);
        int ly = sy + 56;
        c.roundRect(sx, ly, sw, rows * rowH + 8, 20, theme::slot);
        for (int i = 0; i < rows && nav.top + i < (int)view.size(); i++) {
            const Entry& e = all[view[nav.top + i]];
            int ry = ly + 4 + i * rowH, cy = ry + rowH / 2, tx = sx + 20;
            bool hot = a.listRow(c, sx, ry, sw, rowH, i, nav.sel - nav.top, true, icon ? 72 : 20);
            if (icon) {
                a.drawIcon(c, icon(e.value), sx + 16, ry + 5, 42, hot);
                tx = sx + 72;
            }
            a.text(c, tx, cy, e.text, 19, hot ? theme::onAccent : theme::text, hot, sw - 200);
            if (e.value == current) a.text(c, sx + sw - (showIds ? 104 : 24), cy, "✓", 20, hot ? theme::onAccent : theme::accent, true, -1, Align::Right);
            if (showIds) a.text(c, sx + sw - 24, cy, "#" + pad4(e.value), 17, hot ? theme::onAccent : theme::dim, false, -1, Align::Right);
        }
        if (view.empty()) a.text(c, x + w / 2, ly + 130, "Nothing matches your search.", 20, theme::dim, false, -1, Align::Center);
        a.scrollbar(c, x + w - 16, ly + 12, rows * rowH - 16, nav.top, rows, (int)view.size());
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
        int w = 660, rowH = 70;
        auto lines = body.empty() ? std::vector<std::string>() : a.fonts.wrap(body, 17, w - 64);
        int bodyH = lines.empty() ? 0 : (int)lines.size() * 25 + 14;
        int lh = (int)options.size() * rowH + 8;
        int h = 112 + bodyH + lh + 26;
        int x = (theme::W - w) / 2, y = std::max(14, (theme::hintY - 20 - h) / 2);
        a.sheet(c, x, y, w, h);
        int tx = x + 32;
        if (icon) {
            a.drawIcon(c, icon, x + 28, y + 26, 64);
            tx = x + 110;
        }
        a.text(c, tx, y + 45, title, 25, theme::text, true, x + w - 32 - tx);
        a.text(c, tx, y + 76, subtitle, 18, theme::dim, false, x + w - 32 - tx);
        int cy = y + 120;
        for (auto& l : lines) {
            a.text(c, x + 32, cy, l, 17, theme::dim);
            cy += 25;
        }
        int ly = y + 112 + bodyH;
        c.roundRect(x + 26, ly, w - 52, lh, 20, theme::slot);
        for (size_t i = 0; i < options.size(); i++) {
            auto& o = options[i];
            int ry = ly + 4 + (int)i * rowH;
            bool hot = a.listRow(c, x + 26, ry, w - 52, rowH, (int)i, nav.sel, o.enabled, 20);
            a.text(c, x + 46, ry + 24, o.label, 19, hot ? theme::onAccent : o.enabled ? theme::text : theme::dim, o.enabled, w - 120);
            a.text(c, x + 46, ry + 49, o.note, 16, hot ? theme::onAccent : theme::dim, false, w - 120);
            if (o.enabled) a.chevron(c, x + w - 46, ry + rowH / 2, hot);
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
    static constexpr int rows = 8, rowH = 44;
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
        int n = (int)changes.size(), shown = std::min(n, rows);
        auto lines = a.fonts.wrap(body, 16, 720);
        int w = 800, lh = shown * rowH + 8;
        int h = 100 + lh + 18 + (int)lines.size() * 23 + 18 + 52 + 26;
        int x = (theme::W - w) / 2, y = (theme::H - h) / 2;
        a.sheet(c, x, y, w, h);
        a.text(c, x + w / 2, y + 42, title, 25, theme::text, true, w - 60, Align::Center);
        a.text(c, x + w / 2, y + 74, fmtInt(n) + (n == 1 ? " change" : " changes"), 18, theme::dim, false, -1, Align::Center);
        int lx = x + 28, lw = w - 56, ly = y + 100;
        c.roundRect(lx, ly, lw, lh, 20, theme::slot);
        for (int i = 0; i < shown; i++) {
            int ry = ly + 4 + i * rowH, cy = ry + rowH / 2;
            a.listRow(c, lx, ry, lw, rowH, i, -2, false, 20);
            // "What: old > new" reads as a label and a value; anything else stays one line.
            const std::string& s = changes[nav.top + i];
            size_t arrow = s.find(" > "), colon = arrow == std::string::npos ? arrow : s.rfind(": ", arrow);
            if (colon == std::string::npos) {
                a.text(c, lx + 20, cy, s, 18, theme::text, false, lw - 40);
            } else {
                std::string value = s.substr(colon + 2, arrow - colon - 2) + " → " + s.substr(arrow + 3);
                int vw = a.text(c, lx + lw - 20, cy, value, 18, theme::dim, false, lw * 3 / 5, Align::Right);
                a.text(c, lx + 20, cy, s.substr(0, colon), 18, theme::text, false, lw - 56 - vw);
            }
        }
        a.scrollbar(c, x + w - 17, ly + 12, lh - 24, nav.top, rows, n);
        int cy = ly + lh + 28;
        for (auto& l : lines) {
            a.text(c, x + w / 2, cy, l, 16, theme::dim, false, -1, Align::Center);
            cy += 23;
        }
        int bw = (w - 70) / 2, by = y + h - 78;
        a.button(c, x + 28, by, bw, 52, "B", "Cancel", theme::fill, theme::text);
        a.button(c, x + 42 + bw, by, bw, 52, "A", "Back up and write", theme::accent, theme::onAccent);
    }
    std::vector<std::pair<std::string, std::string>> hints() const override {
        if ((int)changes.size() <= rows) return {};
        return {{"L/R", "Scroll"}};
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
        int rowH = 58, w = 720, lh = (int)r.size() * rowH + 8, h = 146 + lh + 26;
        int x = (theme::W - w) / 2, y = std::max(14, (theme::hintY - 20 - h) / 2);
        a.sheet(c, x, y, w, h);
        a.drawIcon(c, ui::itemIcon(it.itemId()), x + 28, y + 26, 96);
        std::string where = slot < SaveLayout::MainInventoryCount
                                ? "Bag slot " + std::to_string(slot + 1)
                                : "Secondary bar slot " + std::to_string(slot - SaveLayout::MainInventoryCount + 1);
        a.text(c, x + 144, y + 44, where, 17, theme::dim);
        a.text(c, x + 144, y + 75, a.itemName(it.itemId()), 27, theme::text, true, w - 176);
        if (!it.isEmpty()) {
            auto& notes = game::strings().itemNotes;
            std::string note = it.itemId() < notes.size() ? notes[it.itemId()] : "";
            char raw[16];
            snprintf(raw, sizeof raw, "%08X", (unsigned)it.rawValue());
            a.text(c, x + 144, y + 105, "Item #" + pad4(it.itemId()) + "  ·  Raw 0x" + raw + (note.empty() ? "" : "  ·  " + note), 16, theme::dim, false, w - 176);
        }
        int lx = x + 26, lw = w - 52, ly = y + 146;
        c.roundRect(lx, ly, lw, lh, 20, theme::slot);
        ItemPaint p = it.paint();
        for (size_t i = 0; i < r.size(); i++) {
            int ry = ly + 4 + (int)i * rowH, cy = ry + rowH / 2;
            bool hot = a.listRow(c, lx, ry, lw, rowH, (int)i, nav.sel, true, 20);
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
                case RClear: label = "Clear slot"; break;
            }
            Color vc = hot ? theme::onAccent : theme::dim;
            a.text(c, lx + 20, cy, label, 19, hot ? theme::onAccent : r[i] == RClear ? theme::red : theme::text, hot);
            int vx = lx + lw - 20;
            if (r[i] == RItem || (arrows && hot)) {
                a.chevron(c, vx, cy, hot);
                vx -= 22;
            }
            vx -= a.text(c, vx, cy, value, 19, vc, false, -1, Align::Right);
            if (swatch > 0) {
                const ui::Image* sw = ui::paintSwatch(swatch);
                if (sw) c.image(*sw, vx - 40, cy - 15, 30, 30);
                vx -= 40;
            }
            if (arrows && hot) a.text(c, vx - 12, cy - 1, "‹", 26, vc, false, -1, Align::Right);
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
        int n = (int)slots.size(), rowH = 50, w = 760, lh = (n + 1) * rowH + 8, h = 124 + lh + 26;
        int x = (theme::W - w) / 2, y = std::max(10, (theme::hintY - 20 - h) / 2);
        a.sheet(c, x, y, w, h);
        a.drawIcon(c, ui::villagerIcon(index), x + 28, y + 24, 80);
        a.text(c, x + 128, y + 50, a.villagerName(index) + ": accessories", 25, theme::text, true, w - 160);
        a.text(c, x + 128, y + 82, "Proceed with caution: back up your save before changing these.", 16, theme::orange, false, w - 160);
        int lx = x + 26, lw = w - 52, ly = y + 124;
        c.roundRect(lx, ly, lw, lh, 20, theme::slot);
        for (int i = 0; i <= n; i++) {
            int ry = ly + 4 + i * rowH, cy = ry + rowH / 2;
            bool last = i == n, hot = a.listRow(c, lx, ry, lw, rowH, i, nav.sel, true, 20);
            a.text(c, lx + 20, cy, last ? "Take everything off" : accessoryinfo::partName(slots[i].part), 19,
                   hot ? theme::onAccent : last ? theme::red : theme::text, hot);
            if (last) continue;
            a.chevron(c, lx + lw - 20, cy, hot);
            a.text(c, lx + lw - 42, cy, name(a, a.session()->common().accessory(index, slots[i].slot)), 19,
                   hot ? theme::onAccent : theme::dim, false, 400, Align::Right);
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
        int rowH = 58, tall = 84, w = 760, lh = tall + rowH * (wear ? 2 : 1) + 8, h = 152 + lh + 84;
        int x = (theme::W - w) / 2, y = (theme::hintY - 20 - h) / 2;
        a.sheet(c, x, y, w, h);
        a.drawIcon(c, ui::villagerIcon(index), x + 28, y + 26, 104);
        a.text(c, x + 152, y + 48, a.villagerName(index), 28, theme::text, true, w - 184);
        a.text(c, x + 152, y + 82, "Resident #" + pad4(index), 17, theme::dim);
        auto home = v.home();
        std::string homeText = home.type() == 0 ? "No home assigned" : a.areaName(home.stageId()) + "  ·  Home " + std::to_string(home.uniqueId());
        a.text(c, x + 152, y + 110, homeText, 17, theme::dim, false, w - 184);

        int lx = x + 26, lw = w - 52, ly = y + 152, r = lx + lw - 20;
        c.roundRect(lx, ly, lw, lh, 20, theme::slot);
        int ry = ly + 4;
        int maxF = std::max<int>(Villager::FriendshipTierMaximum, v.friendship());
        bool hot = a.listRow(c, lx, ry, lw, tall, 0, nav.sel, true, 20);
        a.text(c, lx + 20, ry + 28, "Friendship", 19, hot ? theme::onAccent : theme::text, hot);
        a.text(c, r, ry + 28, std::to_string(v.friendship()) + " / " + std::to_string(maxF), 19, hot ? theme::onAccent : theme::dim, false, -1, Align::Right);
        a.progressBar(c, lx + 20, ry + 54, lw - 40, 10, (float)v.friendship() / maxF, theme::fillPink, hot);
        ry += tall;
        hot = a.listRow(c, lx, ry, lw, rowH, 1, nav.sel, true, 20);
        a.text(c, lx + 20, ry + rowH / 2, "Name conversation finished", 19, hot ? theme::onAccent : theme::text, hot);
        a.toggle(c, r, ry + rowH / 2, v.nameConversationFinished(), hot);
        ry += rowH;
        if (wear) {
            int worn = 0;
            for (auto& s : accessoryinfo::slots(index)) worn += a.session()->common().accessory(index, s.slot) != 0;
            hot = a.listRow(c, lx, ry, lw, rowH, 2, nav.sel, true, 20);
            a.text(c, lx + 20, ry + rowH / 2, "Accessories", 19, hot ? theme::onAccent : theme::text, hot);
            a.chevron(c, r, ry + rowH / 2, hot);
            a.text(c, r - 22, ry + rowH / 2, worn ? std::to_string(worn) + " worn" : "None", 19, hot ? theme::onAccent : theme::dim, false, -1, Align::Right);
        }
        int cy = ly + lh + 26;
        a.text(c, lx + 20, cy,
               "Thank points " + std::to_string(v.thankPoints()) + "  ·  Present level " + std::to_string(v.receivedPresentLevel()) +
                   "  ·  Waiting for present: " + (v.waitingForPresent() ? "Yes" : "No"),
               16, theme::dim, false, lw - 40);
        if (home.type() != 0)
            a.text(c, lx + 20, cy + 26,
                   "Last home block " + std::to_string(home.blockX()) + ", " + std::to_string(home.blockY()) + ", " + std::to_string(home.blockZ()),
                   16, theme::dim);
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

void App::setDark(bool dark) {
    if (dark == theme::dark) return;
    theme::apply(dark);
    dirty = true;
}

void App::draw(Canvas& c) {
    c.clear(theme::bg);
    try {
        if (screen_ == Screen::Sources) drawSources(c);
        else drawEditor(c);
    } catch (const std::exception& e) {
        c.clear(theme::bg);
        fonts.draw(c, 60, 300, std::string("Display error: ") + e.what(), 22, theme::red);
    }

    if (!modals_.empty()) {
        c.fill(0, 0, theme::W, theme::H, theme::scrim);
        modals_.back()->draw(*this, c);
        drawHints(c, modals_.back()->hints(), true);
    }
    if (toastFrames_ > 0 && !toast_.empty()) {
        int tw = std::min(fonts.width(toast_, 18, true), 1100) + 52;
        int x = (theme::W - tw) / 2, y = theme::hintY - 82;
        c.shadow(x, y + 5, tw, 48, 24, 20, Color(0, 0, 0, 80));
        c.roundRect(x, y, tw, 48, 24, toastError_ ? theme::danger : theme::toast);
        text(c, theme::W / 2, y + 24, toast_, 18, toastError_ ? theme::onAccent : theme::bg, true, 1100, Align::Center);
    }
    if (!busy_.empty()) {
        c.fill(0, 0, theme::W, theme::H, theme::scrim);
        int w = 560, h = 124, x = (theme::W - w) / 2, y = (theme::H - h) / 2;
        sheet(c, x, y, w, h);
        for (int i = 0; i < 3; i++) c.circle(x + 44.0f + i * 22, y + h / 2.0f, 7, i == 1 ? theme::accent : theme::accent.alpha(110));
        text(c, x + 128, y + 46, "Please wait", 23, theme::text, true);
        text(c, x + 128, y + 80, busy_, 18, theme::dim, false, w - 156);
    }
    dirty = false;
}

void App::drawBrand(Canvas& c, int x, int y) {
    // Logo: two blobs (Ditto pink + leaf green)
    c.circle(x + 15.5f, y + 20.0f, 15.5f, rgb(0xF59AC8));
    c.circle(x + 29.0f, y + 9.0f, 9, rgb(0x5FD6A4));
    c.circle(x + 10.5f, y + 18.0f, 2.5f, rgb(0x222222));
    c.circle(x + 20.5f, y + 18.0f, 2.5f, rgb(0x222222));
    text(c, x + 48, y + 9, "PoKoHeX", 22, theme::text, true);
    text(c, x + 48, y + 30, "based on PokoHex by berichan", 13, theme::dim);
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
    int x = 120, w = theme::W - 240;
    drawBrand(c, x, 30);
    text(c, x, 111, "Choose a save", 34, theme::text, true);
    text(c, x, 147, "Pokopia saves on this console (Ounce2NX), plus JKSV backups (.zip or folder) on the SD card", 18, theme::dim, false, w);
    int ly = 172, rowH = 72;
    if (sources_.empty()) {
        auto lines = fonts.wrap(
            "Start Pokopia once so it creates a save, then press X to scan again. You can also copy a save folder "
            "(containing G00 and S00) to sdmc:/switch/PoKoHeX/saves/<any name>/ or keep JKSV backups in sdmc:/JKSV/.",
            19, w - 80);
        card(c, x, ly, w, 116 + (int)lines.size() * 28);
        text(c, x + 40, ly + 50, "No Pokopia save found", 24, theme::text, true);
        int cy = ly + 92;
        for (auto& l : lines) {
            text(c, x + 40, cy, l, 19, theme::dim);
            cy += 28;
        }
    } else {
        int shown = std::min(6, (int)sources_.size());
        card(c, x, ly, w, shown * rowH + 8);
        for (int i = 0; i < shown && srcNav_.top + i < (int)sources_.size(); i++) {
            auto& s = sources_[srcNav_.top + i];
            int ry = ly + 4 + i * rowH, cy = ry + rowH / 2;
            bool hot = listRow(c, x, ry, w, rowH, i, srcNav_.sel - srcNav_.top, true, 78);
            Color fg = hot ? theme::onAccent : theme::text, sub = hot ? theme::onAccent : theme::dim;
            const char* kinds[] = {"Console", "SD folder", "JKSV zip"};
            const char* icons[] = {"source_console", "source_folder", "source_zip"};
            if (auto* img = ui::uiIcon(icons[s.kind])) c.image(*img, x + 18, cy - 22, 44, 44);
            text(c, x + 78, cy - 13, s.title, 20, fg, true, w - 270);
            text(c, x + 78, cy + 14, s.detail, 16, sub, false, w - 270);
            chevron(c, x + w - 24, cy, hot);
            text(c, x + w - 46, cy, kinds[s.kind], 18, sub, false, -1, Align::Right);
        }
        scrollbar(c, x + w + 10, ly + 12, shown * rowH - 16, srcNav_.top, 6, (int)sources_.size());
    }
    text(c, x + 20, 634, "Every write makes a full backup first in sdmc:/switch/PoKoHeX/backups/", 16, theme::dim);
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
        h = {{"A", "Open"}, {"ZL/ZR", "Section"}, {"B", "Close save"}};
        return h;
    }
    switch (sec_) {
        case SecPlayer: h = {{"A", "Edit"}}; break;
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
    int x = 14, w = theme::sideW;
    c.roundRect(x, 14, w, theme::H - 28, 24, theme::card);
    drawBrand(c, x + 18, 28);

    // The open save, like the account row in a settings app
    c.roundRect(x + 12, 82, w - 24, 62, 15, theme::slot);
    if (current_.kind == SaveSource::Console) {
        size_t first = 0;
        if (!current_.title.empty()) ui::utf8Next(current_.title, first);
        std::string initial = current_.title.substr(0, first);
        if (initial.size() == 1) initial[0] = (char)std::toupper((unsigned char)initial[0]);
        c.circle(x + 42.0f, 113, 20, rgb(0x8E8E93));
        text(c, x + 42, 113, initial, 19, theme::onAccent, true, -1, Align::Center);
    } else if (auto* img = ui::uiIcon(current_.kind == SaveSource::Zip ? "source_zip" : "source_folder")) {
        c.image(*img, x + 22, 93, 40, 40);
    }
    const char* kinds[] = {"Console save", "SD folder", "JKSV zip"};
    // Backups are titled "JKSV / game / backup"; only the last part tells them apart here.
    size_t slash = current_.kind == SaveSource::Console ? std::string::npos : current_.title.rfind('/');
    std::string who = slash == std::string::npos ? current_.title : current_.title.substr(slash + 1);
    who.erase(0, who.find_first_not_of(' '));
    text(c, x + 74, 102, who, 18, theme::text, true, w - 94);
    text(c, x + 74, 125, std::string(kinds[current_.kind]) + " · " + session_->common().layout().label, 15, theme::dim, false, w - 94);

    int y = 156, rowH = 44;
    for (int i = 0; i < SecCount; i++) {
        if (i == SecCatalogue || i == SecQuests || i == SecSave) {
            c.fill(x + 12, y + 5, w - 24, 1, theme::line);
            y += 11;
        }
        bool sel = i == sec_, hot = sel && !content_;
        if (sel) c.roundRect(x + 12, y, w - 24, rowH, 12, hot ? theme::accent : theme::fill);
        if (auto* img = ui::uiIcon(kSecIcons[i])) c.image(*img, x + 22, y + 8, 28, 28);
        text(c, x + 63, y + rowH / 2, kSecNames[i], 19, hot ? theme::onAccent : theme::text, sel, w - 84);
        y += rowH;
    }
}

void App::drawEditor(Canvas& c) {
    drawSidebar(c);
    ui::Rect r{theme::left, 104, theme::right - theme::left, theme::hintY - 20 - 104};
    if (session_->isEdited()) {
        int bw = fonts.width("Write changes", 18, true) + 72;
        button(c, theme::right - bw, 34, bw, 44, "+", "Write changes", theme::accent, theme::onAccent);
    } else {
        int bw = fonts.width("No changes", 18, true) + 44;
        button(c, theme::right - bw, 34, bw, 44, "", "No changes", theme::fill, theme::dim);
    }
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
    if (modals_.empty()) drawHints(c, editorHints());
}

// Section title helper
static void sectionTitle(App& a, Canvas& c, ui::Rect r, const std::string& title, const std::string& sub) {
    a.text(c, r.x, 45, title, 34, theme::text, true);
    a.text(c, r.x, 78, sub, 18, theme::dim, false, r.w - 220);
}

// ------------------------------------------------------------------ Player
void App::updatePlayer(const Input& in) {
    SaveFile& s = session_->common();
    int rows = s.lifeCoinsEditable() ? 3 : 2;
    if (in.has(BtnUp)) playerNav_.move(-1, rows, rows);
    if (in.has(BtnDown)) playerNav_.move(1, rows, rows);
    int row = playerNav_.sel;
    if (!s.lifeCoinsEditable() && row >= 1) row++;  // skip coins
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
        } else if (row == 2 && in.has(BtnA)) {
            // Only through a list: Left/Right used to switch it, which was easy to do by accident.
            auto* p = new PickerModal;
            p->title = "Game text language";
            p->showIds = false;
            for (int i = 0; i < kLanguageCount; i++) p->all.push_back({i, kLanguageNames[i]});
            p->current = game::languageIndex();
            p->onPick = [this](int i) {
                game::setLanguage(i);
                catalogueinfo::invalidate();
                refreshLists();
            };
            p->filter();
            push(p);
        }
    } catch (const SaveError& e) {
        toast(e.what(), true);
    }
}

void App::drawPlayer(Canvas& c, ui::Rect r) {
    SaveFile& s = session_->common();
    sectionTitle(*this, c, r, "Player", "Your Ditto's name and Life Coins");
    int x = r.x, w = r.w, y = r.y, rowH = 60;
    std::string name;
    try {
        name = s.playerName();
    } catch (...) {
        name = "?";
    }
    std::vector<std::pair<std::string, std::string>> rows = {{"Player name", name}};
    if (s.lifeCoinsEditable()) rows.push_back({"Life Coins", fmtInt(s.lifeCoins())});
    rows.push_back({"Game text language", kLanguageNames[game::languageIndex()]});
    card(c, x, y, w, (int)rows.size() * rowH + 8);
    for (size_t i = 0; i < rows.size(); i++) {
        int ry = y + 4 + (int)i * rowH, cy = ry + rowH / 2;
        bool hot = listRow(c, x, ry, w, rowH, (int)i, content_ ? playerNav_.sel : -2, true, 20);
        text(c, x + 20, cy, rows[i].first, 19, hot ? theme::onAccent : theme::text);
        chevron(c, x + w - 20, cy, hot);
        text(c, x + w - 42, cy, rows[i].second, 19, hot ? theme::onAccent : theme::dim, false, w - 320, Align::Right);
    }
    y += (int)rows.size() * rowH + 8;
    text(c, x + 20, y + 20,
         s.lifeCoinsEditable() ? "Text language only changes how names show here, not in the game."
                               : "Life Coins can be edited on save version 2.0.1 or later.",
         16, theme::dim);

    // Overview cards
    y += 66;
    text(c, x + 4, y, "Overview", 22, theme::text, true);
    y += 26;
    int cw = (w - 3 * 14) / 4, ch = 124;
    struct Card {
        std::string title, value, of;
        float t;
        Color col;
    };
    std::vector<Card> cards;
    int items = 0;
    for (int i = 0; i < SaveLayout::MainInventoryCount; i++)
        if (!s.item(i).isEmpty()) items++;
    cards.push_back({"Bag slots used", std::to_string(items), " of 120", items / 120.0f, theme::fillOrange});
    int res = 0;
    for (int i = 0; i < s.villagerCount(); i++)
        if (!s.villager(i).isEmpty()) res++;
    cards.push_back({"Residents", s.villagerCount() ? std::to_string(res) : "n/a", "", s.villagerCount() ? 1.0f : 0.0f, theme::fillPink});
    if (s.hasCatalogue()) {
        auto cat = s.catalogue();
        int done = cat.count(CatalogueType::Pokedex);
        auto& dex = cat.entries(CatalogueType::Pokedex);
        cards.push_back({"Pokédex registered", std::to_string(done), " of " + std::to_string(dex.size()), dex.empty() ? 0 : (float)done / dex.size(), theme::danger});
        int rec = cat.count(CatalogueType::Crafting);
        auto& rl = cat.entries(CatalogueType::Crafting);
        cards.push_back({"Recipes learned", std::to_string(rec), " of " + std::to_string(rl.size()), rl.empty() ? 0 : (float)rec / rl.size(), theme::accent});
    } else {
        cards.push_back({"Pokédex", "n/a", "", 0, theme::danger});
        cards.push_back({"Recipes", "n/a", "", 0, theme::accent});
    }
    for (size_t i = 0; i < cards.size(); i++) {
        int cx = x + (int)i * (cw + 14);
        card(c, cx, y, cw, ch);
        text(c, cx + 20, y + 28, cards[i].title, 16, theme::dim, false, cw - 40);
        int vw = text(c, cx + 20, y + 64, cards[i].value, 29, theme::text, true);
        text(c, cx + 20 + vw, y + 68, cards[i].of, 17, theme::dim);
        progressBar(c, cx + 20, y + 96, cw - 40, 8, cards[i].t, cards[i].col);
    }
    y += ch + 22;
    std::string info = "Save version " + std::string(s.layout().label) + "  ·  " + std::to_string(session_->files().size()) +
                       " files  ·  " + current_.detail;
    text(c, x + 20, y, info, 16, theme::dim, false, w - 40);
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
    sectionTitle(*this, c, r, bagTab_ == 0 ? "Bag" : "Secondary bar", bagTab_ == 0 ? "120 slots, in game order" : "The 10 slots of the secondary bar");
    int base = bagTab_ == 0 ? 0 : SaveLayout::MainInventoryCount;
    int count = bagTab_ == 0 ? SaveLayout::MainInventoryCount : SaveLayout::InventoryCount - SaveLayout::MainInventoryCount;
    int cols = bagTab_ == 0 ? 12 : 10;
    const int gap = 5, pad = 12, gridW = 12 * 46 + 11 * gap + 2 * pad, gridH = 10 * 46 + 9 * gap + 2 * pad;
    int cell = (gridW - 2 * pad - (cols - 1) * gap) / cols;
    int lines = (count + cols - 1) / cols;
    card(c, r.x, r.y, gridW, lines * (cell + gap) - gap + 2 * pad);
    int selX = 0, selY = 0;
    for (int i = 0; i < count; i++) {
        int cx = r.x + pad + (i % cols) * (cell + gap), cy = r.y + pad + (i / cols) * (cell + gap);
        Item it = s.item(base + i);
        if (i == bagSel_) {
            selX = cx;
            selY = cy;
        }
        c.roundRect(cx, cy, cell, cell, 11, theme::slot);
        if (it.isEmpty()) continue;
        if (const ui::Image* img = ui::itemIcon(it.itemId())) c.image(*img, cx + 3, cy + 2, cell - 6, cell - 6);
        if (it.count() > 1) {
            std::string n = std::to_string(it.count());
            int tw = fonts.width(n, 14, true) + 10;
            c.roundRect(cx + cell - tw - 1, cy + cell - 19, tw, 18, 9, theme::card);
            text(c, cx + cell - 1 - tw / 2, cy + cell - 10, n, 14, theme::text, true, -1, Align::Center);
        }
    }
    c.roundRectStroke(selX - 4, selY - 4, cell + 8, cell + 8, 15, 4, content_ ? theme::accent : theme::faint);

    // Detail panel
    int px = r.x + gridW + 16, pw = r.x + r.w - px, py = r.y;
    card(c, px, py, pw, gridH);
    Item it = s.item(base + bagSel_);
    int cx = px + pw / 2;
    text(c, cx, py + 28, (bagTab_ == 0 ? "Slot " : "Bar slot ") + std::to_string(bagSel_ + 1), 17, theme::dim, false, -1, Align::Center);
    c.roundRect(cx - 74, py + 50, 148, 148, 34, theme::slot);
    if (it.isEmpty()) {
        text(c, cx, py + 232, "Empty", 23, theme::dim, true, -1, Align::Center);
        text(c, cx, py + 264, "Press A to add an item", 17, theme::dim, false, -1, Align::Center);
        return;
    }
    if (const ui::Image* img = ui::itemIcon(it.itemId())) c.image(*img, cx - 58, py + 66, 116, 116);
    auto name = fonts.wrap(itemName(it.itemId()), 22, pw - 32, true);
    int ty = py + 230;
    for (size_t i = 0; i < name.size() && i < 2; i++) {
        text(c, cx, ty, name[i], 22, theme::text, true, pw - 24, Align::Center);
        ty += 29;
    }
    text(c, cx, ty, "#" + pad4(it.itemId()), 17, theme::dim, false, -1, Align::Center);
    std::string paint = it.paintDescription();
    auto desc = paint.empty() ? std::vector<std::string>() : fonts.wrap(paint, 16, pw - 60);
    int extra = desc.empty() ? 0 : (int)desc.size() * 23 + 6;
    int lh = 104 + extra, ly = py + gridH - 14 - lh, lx = px + 14, lw = pw - 28;
    c.roundRect(lx, ly, lw, lh, 16, theme::slot);
    text(c, lx + 16, ly + 26, "Count", 18, theme::text);
    text(c, lx + lw - 16, ly + 26, std::to_string(it.count()), 18, theme::dim, false, -1, Align::Right);
    c.fill(lx + 16, ly + 52, lw - 32, 1, theme::line);
    text(c, lx + 16, ly + 78, "Paint", 18, theme::text);
    text(c, lx + lw - 16, ly + 78, !paint.empty() ? "Painted" : it.paintCount() > 0 ? "None" : "Not paintable", 18, theme::dim, false, -1, Align::Right);
    for (size_t i = 0; i < desc.size(); i++) text(c, lx + 16, ly + 108 + (int)i * 23, desc[i], 16, theme::dim);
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
    sectionTitle(*this, c, r, "Residents", "Friendship with each Pokémon living in your town");
    int x = r.x, w = r.w, y = r.y;
    if (s.villagerCount() == 0) {
        notice(c, x, y, w, "Resident editing needs save version 2.0.1 or later.");
        return;
    }
    stepper(c, x, y, 300, resAreas_[resArea_] < 0 ? "All areas" : areaName(resAreas_[resArea_]));
    searchField(c, x + 318, y, 300, resSearch_);
    text(c, x + w, y + 21, std::to_string(resList_.size()) + " residents", 18, theme::dim, false, -1, Align::Right);
    y += 54;
    if (resList_.empty()) {
        notice(c, x, y, w, "No residents match.");
        return;
    }
    int rowH = 66, shown = std::min(7, (int)resList_.size());
    card(c, x, y, w, shown * rowH + 8);
    for (int i = 0; i < shown && resNav_.top + i < (int)resList_.size(); i++) {
        int vi = resList_[resNav_.top + i];
        Villager v = s.villager(vi);
        int ry = y + 4 + i * rowH, cy = ry + rowH / 2;
        bool hot = listRow(c, x, ry, w, rowH, i, resNav_.sel - resNav_.top, content_, 76);
        Color sub = hot ? theme::onAccent : theme::dim;
        drawIcon(c, ui::villagerIcon(vi), x + 16, cy - 22, 44, hot);
        text(c, x + 76, cy - 12, villagerName(vi), 19, hot ? theme::onAccent : theme::text, true, 340);
        text(c, x + 76, cy + 13, v.home().type() ? areaName(v.home().stageId()) : "No home", 15, sub, false, 340);
        int maxF = std::max<int>(Villager::FriendshipTierMaximum, v.friendship());
        progressBar(c, x + 440, cy - 4, 330, 8, (float)v.friendship() / maxF, theme::fillPink, hot);
        text(c, x + w - 44, cy, std::to_string(v.friendship()) + " / " + std::to_string(Villager::FriendshipTierMaximum), 17, sub, false, -1, Align::Right);
        chevron(c, x + w - 20, cy, hot);
    }
    scrollbar(c, x + w + 10, y + 12, shown * rowH - 16, resNav_.top, 7, (int)resList_.size());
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
    int x = r.x, w = r.w, y = r.y;
    if (!s.hasAbilities()) {
        sectionTitle(*this, c, r, "Moves", "Ditto's transformation moves");
        notice(c, x, y, w, "Moves need save version 2.0.1 or later.");
        return;
    }
    auto ab = s.abilities();
    int learned = 0;
    for (int i : moveList_)
        if (ab.isSkillLearned(i)) learned++;
    sectionTitle(*this, c, r, "Moves",
                 std::to_string(learned) + " of " + std::to_string(moveList_.size()) + " learned. Food boosts and Dive are unlocked per move.");
    int rowH = 54, shown = std::min(10, (int)moveList_.size());
    card(c, x, y, w, shown * rowH + 8);
    for (int i = 0; i < shown && moveNav_.top + i < (int)moveList_.size(); i++) {
        int idx = moveList_[moveNav_.top + i];
        int ry = y + 4 + i * rowH, cy = ry + rowH / 2;
        bool hot = listRow(c, x, ry, w, rowH, i, moveNav_.sel - moveNav_.top, content_, 72);
        drawIcon(c, ui::skillIcon(idx), x + 16, cy - 20, 40, hot);
        bool on = ab.isSkillLearned(idx);
        int nw = text(c, x + 72, cy, game::strings().skills[idx], 19, hot ? theme::onAccent : on ? theme::text : theme::dim, on, 240);
        if (on) text(c, x + 86 + nw, cy, "used " + fmtInt(ab.skill(idx).uses()) + "x", 16, hot ? theme::onAccent : theme::dim);
        chevron(c, x + w - 20, cy, hot);
        int bx = badge(c, x + w - 44, cy, on ? "Learned" : "Not learned", on ? theme::green : theme::dim, hot);
        if (PlayerAbilities::hasFoodBoost(idx)) {
            bool f = ab.isFoodBoostUnlocked(idx);
            bx = badge(c, bx, cy, f ? "Food boost" : "No food boost", f ? theme::orange : theme::dim, hot);
        }
        if (idx == 10) badge(c, bx, cy, ab.diveUnlocked() ? "Dive" : "No Dive", ab.diveUnlocked() ? theme::blue : theme::dim, hot);
        if (idx == 3) {
            bool d = ab.liquidAbsorptionUnlocked();
            badge(c, bx, cy, d ? "Absorption" : "No absorption", d ? theme::blue : theme::dim, hot);
        }
    }
    scrollbar(c, x + w + 10, y + 12, shown * rowH - 16, moveNav_.top, 10, (int)moveList_.size());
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
    int x = r.x, w = r.w, y = r.y;
    if (!s.hasAbilities()) {
        sectionTitle(*this, c, r, "Reactions", "Emotes for Ditto");
        notice(c, x, y, w, "Reactions need save version 2.0.1 or later.");
        return;
    }
    auto ab = s.abilities();
    int learned = 0;
    for (int i : reactList_)
        if (ab.reaction(i).learned()) learned++;
    sectionTitle(*this, c, r, "Reactions",
                 std::to_string(learned) + " of " + std::to_string(reactList_.size()) + " learned. New ones join the wheel if a slot is free.");
    // two columns
    int colW = (w - 16) / 2, rowH = 61;
    int perCol = 8;
    int first = (reactNav_.sel / (perCol * 2)) * perCol * 2;
    int onPage = std::min(perCol * 2, (int)reactList_.size() - first);
    for (int col = 0; col < 2; col++) {
        int n = std::clamp(onPage - col * perCol, 0, perCol);
        int cx = x + col * (colW + 16);
        if (n) card(c, cx, y, colW, n * rowH + 8);
        for (int k = 0; k < n; k++) {
            int idx = reactList_[first + col * perCol + k];
            int ry = y + 4 + k * rowH, cy = ry + rowH / 2;
            bool hot = listRow(c, cx, ry, colW, rowH, k, reactNav_.sel - first - col * perCol, content_, 76);
            drawIcon(c, ui::reactionIcon(idx), cx + 16, cy - 22, 44, hot);
            bool on = ab.reaction(idx).learned();
            text(c, cx + 76, cy, game::strings().reactions[idx], 19, hot ? theme::onAccent : on ? theme::text : theme::dim, on, colW - 140);
            check(c, cx + colW - 32, cy, on, hot);
        }
    }
    int pages = ((int)reactList_.size() + perCol * 2 - 1) / (perCol * 2);
    text(c, x + w / 2, y + perCol * rowH + 28, "Page " + std::to_string(reactNav_.sel / (perCol * 2) + 1) + " of " + std::to_string(pages), 16,
         theme::dim, false, -1, Align::Center);
}

void App::check(Canvas& c, int cx, int cy, bool on, bool hot) {
    if (!on) {
        c.roundRectStroke(cx - 12, cy - 12, 24, 24, 12, 2, hot ? theme::onAccent : theme::faint);
        return;
    }
    c.circle((float)cx, (float)cy, 12, hot ? theme::onAccent : theme::fillGreen);
    text(c, cx, cy, "✓", 17, hot ? theme::accent : theme::onAccent, true, -1, Align::Center);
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
    if (sec_ == SecCollection) sectionTitle(*this, c, r, "Collection", "Outfits, records, artifacts, Highlight Reel and photo extras");
    else sectionTitle(*this, c, r, "Catalogue", "Pokédex entries, habitats, crafting recipes and cooking");
    int x = r.x, w = r.w, y = r.y;
    if (!s.hasCatalogue()) {
        notice(c, x, y, w, "This section needs save version 2.0.1 or later.");
        return;
    }
    auto type = (CatalogueType)catType();
    auto cat = s.catalogue();
    // Tabs: one segmented control, spare width shared out evenly
    buttonGlyph(c, x + 13, y + 21, "L");
    buttonGlyph(c, x + w - 13, y + 21, "R");
    int sx = x + 36, sw = w - 72, used = 0, n = catTabs();
    c.roundRect(sx, y, sw, 42, 13, theme::fill);
    for (int t = catFirst(); t < catFirst() + n; t++) used += fonts.width(catalogueinfo::title((CatalogueType)t), 17, true);
    int tx = sx + 3, spare = sw - 6 - used;
    for (int k = 0; k < n; k++) {
        int t = catFirst() + k;
        std::string name = catalogueinfo::title((CatalogueType)t);
        int tw = fonts.width(name, 17, true) + spare * (k + 1) / n - spare * k / n;
        bool on = t == catType();
        if (on) {
            c.shadow(tx, y + 4, tw, 36, 10, 5, Color(0, 0, 0, 40));
            c.roundRect(tx, y + 3, tw, 36, 10, theme::thumb);
        }
        text(c, tx + tw / 2, y + 21, name, 17, theme::text, on, -1, Align::Center);
        tx += tw;
    }
    y += 54;
    auto& all = cat.entries(type);
    int done = cat.count(type);
    searchField(c, x, y, 300, catSearch_[catType()]);
    progressBar(c, x + 322, y + 17, w - 322 - 260, 8, all.empty() ? 0 : (float)done / all.size(), theme::fillGreen);
    text(c, x + w, y + 21, std::to_string(done) + " of " + std::to_string(all.size()) + " " + lower(catalogueinfo::status(type, 2)), 18, theme::dim, false,
         240, Align::Right);
    y += 54;
    if (catList_.empty()) {
        notice(c, x, y, w, "Nothing matches.");
        return;
    }
    ListNav& nav = catNav_[catType()];
    int rowH = 60, shown = std::min(7, (int)catList_.size());
    card(c, x, y, w, shown * rowH + 8);
    for (int i = 0; i < shown && nav.top + i < (int)catList_.size(); i++) {
        auto& e = catList_[nav.top + i];
        int ry = y + 4 + i * rowH, cy = ry + rowH / 2;
        bool hot = listRow(c, x, ry, w, rowH, i, nav.sel - nav.top, content_, 76);
        const ui::Image* icon = nullptr;
        if (type == CatalogueType::Outfits || type == CatalogueType::Hairstyles) icon = ui::wardrobeIcon(e.value);
        else if (int item = catalogueinfo::item(type, e.value)) icon = ui::itemIcon(item);
        else if (type == CatalogueType::Pokedex) icon = ui::villagerIcon(catalogueinfo::resident(e.value));
        drawIcon(c, icon, x + 16, cy - 22, 44, hot);
        int st = cat.state(type, e.value);
        text(c, x + 76, cy, e.text, 19, hot ? theme::onAccent : theme::text, hot, w - 400);
        text(c, x + w - 230, cy, "#" + pad4(e.value), 16, hot ? theme::onAccent : theme::dim, false, -1, Align::Right);
        text(c, x + w - 58, cy, catalogueinfo::status(type, st), 17, hot ? theme::onAccent : st == 1 ? theme::orange : theme::dim, false, 150, Align::Right);
        check(c, x + w - 32, cy, st == 2, hot);
    }
    scrollbar(c, x + w + 10, y + 12, shown * rowH - 16, nav.top, 7, (int)catList_.size());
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
    sectionTitle(*this, c, r, "Quests", "See where every quest stands, and finish one that is stuck");
    int x = r.x, w = r.w, y = r.y;
    if (!s.hasQuests()) {
        notice(c, x, y, w, "Quests need save version 2.0.1 or later.");
        return;
    }
    c.roundRect(x, y, w, 40, 14, theme::orange.alpha(34));
    text(c, x + 20, y + 20, "Proceed with caution: back up your save before proceeding. Only edit stuck quests.", 17, theme::orange, true, w - 40);
    y += 50;
    stepper(c, x, y, 330, questArea_ ? questinfo::areaName(questArea_ - 1) : "All areas");
    c.roundRect(x + 346, y, 190, 42, 21, theme::fill);
    buttonGlyph(c, x + 368, y + 21, "X");
    text(c, x + 392, y + 21, kQuestFilters[questFilter_].name, 18, theme::text, true, 130);
    searchField(c, x + 550, y, 230, questSearch_);
    text(c, x + w, y + 21, std::to_string(questList_.size()) + " quests", 18, theme::dim, false, -1, Align::Right);
    y += 52;
    if (questList_.empty()) {
        notice(c, x, y, w, "No quests match.");
        return;
    }
    int rowH = 71, shown = std::min(6, (int)questList_.size());
    card(c, x, y, w, shown * rowH + 8);
    for (int i = 0; i < shown && questNav_.top + i < (int)questList_.size(); i++) {
        int id = questList_[questNav_.top + i];
        int ry = y + 4 + i * rowH, cy = ry + rowH / 2;
        auto& q = *questinfo::find(id);
        bool hot = listRow(c, x, ry, w, rowH, i, questNav_.sel - questNav_.top, content_, 76);
        Color sub = hot ? theme::onAccent : theme::dim;
        text(c, x + 20, cy, pad4(id), 16, sub);
        text(c, x + 76, cy - 12, questinfo::title(id), 19, hot ? theme::onAccent : q.title.empty() ? theme::dim : theme::text, true, w - 270);
        std::string gives = questSummary(q);
        text(c, x + 76, cy + 14, questinfo::areaName(questinfo::area(id)) + (gives.empty() ? "" : "  ·  " + gives), 15, sub, false, w - 270);
        int st = s.questState(id);
        Color col = st == (int)QuestState::Done ? theme::green : st == (int)QuestState::InProgress || st == (int)QuestState::Unlocked ? theme::orange : theme::dim;
        chevron(c, x + w - 20, cy, hot);
        badge(c, x + w - 44, cy, questinfo::stateName(st), col, hot);
    }
    scrollbar(c, x + w + 10, y + 12, shown * rowH - 16, questNav_.top, 6, (int)questList_.size());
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
    int x = r.x, w = r.w, y = r.y;
    if (!s.hasFlags()) {
        notice(c, x, y, w, "Flags need save version 2.0.1 or later.");
        return;
    }
    searchField(c, x, y, 300, flagSearch_);
    c.roundRect(x + 314, y, 190, 42, 21, theme::fill);
    buttonGlyph(c, x + 336, y + 21, "X");
    text(c, x + 360, y + 21, flagKnown_ ? "Known flags" : "All 249 flags", 18, theme::text, true, 136);
    text(c, x + w, y + 21, std::to_string(flagList_.size()) + " shown", 18, theme::dim, false, -1, Align::Right);
    y += 54;
    if (flagList_.empty()) {
        notice(c, x, y, w, "No flags match.");
        return;
    }
    auto f = s.flags();
    int rowH = 62, shown = std::min(7, (int)flagList_.size());
    card(c, x, y, w, shown * rowH + 8);
    for (int i = 0; i < shown && flagNav_.top + i < (int)flagList_.size(); i++) {
        int id = flagList_[flagNav_.top + i];
        int ry = y + 4 + i * rowH, cy = ry + rowH / 2;
        bool hot = listRow(c, x, ry, w, rowH, i, flagNav_.sel - flagNav_.top, content_, 72);
        text(c, x + 20, cy, pad4(id).substr(1), 17, hot ? theme::onAccent : theme::dim);
        text(c, x + 72, cy, FunctionFlags::name(id), 19, hot ? theme::onAccent : FunctionFlags::isKnown(id) ? theme::text : theme::dim, hot, w - 180);
        toggle(c, x + w - 20, cy, f.get(id), hot);
    }
    scrollbar(c, x + w + 10, y + 12, shown * rowH - 16, flagNav_.top, 7, (int)flagList_.size());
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
    sectionTitle(*this, c, r, "Save & Backups", "Nothing reaches the save until you write. A backup is always made first.");
    int x = r.x, w = r.w, y = r.y, rowH = 60;
    bool edited = session_->isEdited();
    struct Act {
        std::string title, sub;
        bool enabled;
    };
    Act acts[3] = {
        {current_.kind == SaveSource::Console ? "Write to console" : current_.kind == SaveSource::Zip ? "Write to zip" : "Write to folder",
         edited ? "Backs up first, then replaces G00/CMNDAT.BIN" : "No unsaved changes", edited},
        {"Back up now", "Copies the whole save to the SD card", true},
        {"Revert all changes", edited ? "Go back to the save as loaded" : "Nothing to revert", edited},
    };
    int focus = content_ ? saveNav_.sel : -2;
    card(c, x, y, w, 3 * rowH + 8);
    for (int i = 0; i < 3; i++) {
        int ry = y + 4 + i * rowH, cy = ry + rowH / 2;
        bool hot = listRow(c, x, ry, w, rowH, i, focus, true, 20);
        Color col = hot ? theme::onAccent : !acts[i].enabled ? theme::dim : i == 2 ? theme::red : theme::blue;
        text(c, x + 20, cy, acts[i].title, 19, col, hot);
        text(c, x + w - 20, cy, acts[i].sub, 17, hot ? theme::onAccent : theme::dim, false, w - 280, Align::Right);
    }
    y += 3 * rowH + 8 + 34;
    text(c, x + 4, y, "Backups for this save", 22, theme::text, true);
    text(c, x + w - 4, y, fsutil::join(platform.backupBase(), current_.key), 15, theme::dim, false, w - 280, Align::Right);
    y += 26;
    if (backups_.empty()) {
        notice(c, x, y, w, "No backups yet. One is made automatically the first time you write.");
        return;
    }
    int rows = std::min(5, (int)backups_.size());
    rowH = 54;
    int sel = focus - 3;
    int top = sel >= rows ? sel - rows + 1 : 0;
    card(c, x, y, w, rows * rowH + 8);
    for (int i = 0; i < rows && top + i < (int)backups_.size(); i++) {
        auto& b = backups_[top + i];
        int ry = y + 4 + i * rowH, cy = ry + rowH / 2;
        bool hot = listRow(c, x, ry, w, rowH, i, sel >= 0 ? sel - top : -2, true, 20);
        std::string kind = "Before write";
        if (b.name.find("_before-restore") != std::string::npos) kind = "Before restore";
        else if (b.name.find("_manual") != std::string::npos) kind = "Manual";
        text(c, x + 20, cy, b.name.substr(0, 19), 19, hot ? theme::onAccent : theme::text, hot);
        text(c, x + 300, cy, kind, 17, hot ? theme::onAccent : theme::dim);
        chevron(c, x + w - 20, cy, hot);
        text(c, x + w - 42, cy, fmtSize(b.size), 17, hot ? theme::onAccent : theme::dim, false, -1, Align::Right);
    }
    scrollbar(c, x + w + 10, y + 12, rows * rowH - 16, top, rows, (int)backups_.size());
}

}  // namespace app
