#include "font.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <cstdio>

namespace ui {

struct Fonts::Impl {
    FT_Library lib = nullptr;
};

Fonts::Fonts() : impl_(new Impl) { FT_Init_FreeType(&impl_->lib); }

Fonts::~Fonts() {
    for (void* f : faces_) FT_Done_Face((FT_Face)f);
    if (bold_) FT_Done_Face((FT_Face)bold_);
    if (impl_->lib) FT_Done_FreeType(impl_->lib);
}

bool Fonts::addFace(const uint8_t* data, size_t size, int faceIndex) {
    FT_Face face;
    if (FT_New_Memory_Face(impl_->lib, data, (FT_Long)size, faceIndex, &face) != 0) return false;
    faces_.push_back(face);
    faceForCp_.clear();
    return true;
}

bool Fonts::readFile(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> buf((size_t)n);
    bool ok = fread(buf.data(), 1, buf.size(), f) == buf.size();
    fclose(f);
    if (!ok) return false;
    owned_.push_back(std::move(buf));
    return true;
}

bool Fonts::addFaceFile(const std::string& path, int faceIndex) {
    return readFile(path) && addFace(owned_.back().data(), owned_.back().size(), faceIndex);
}

bool Fonts::setBoldFile(const std::string& path) {
    if (!readFile(path)) return false;
    FT_Face face;
    if (FT_New_Memory_Face(impl_->lib, owned_.back().data(), (FT_Long)owned_.back().size(), 0, &face) != 0) return false;
    if (bold_) FT_Done_Face((FT_Face)bold_);
    bold_ = face;
    cache_.clear();
    return true;
}

uint32_t utf8Next(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i];
    uint32_t cp;
    int len;
    if (c < 0x80) { cp = c; len = 1; }
    else if ((c >> 5) == 6) { cp = c & 0x1F; len = 2; }
    else if ((c >> 4) == 14) { cp = c & 0x0F; len = 3; }
    else if ((c >> 3) == 30) { cp = c & 0x07; len = 4; }
    else { i++; return 0xFFFD; }
    if (i + len > s.size()) { i = s.size(); return 0xFFFD; }
    for (int k = 1; k < len; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
    i += len;
    return cp;
}

int Fonts::faceFor(uint32_t cp) {
    auto it = faceForCp_.find(cp);
    if (it != faceForCp_.end()) return it->second;
    int found = 0;
    for (size_t k = 0; k < faces_.size(); k++)
        if (FT_Get_Char_Index((FT_Face)faces_[k], cp) != 0) {
            found = (int)k;
            break;
        }
    faceForCp_[cp] = found;
    return found;
}

const Fonts::Glyph& Fonts::glyph(uint32_t cp, int size, bool bold, int sub) {
    uint64_t key = ((uint64_t)cp << 16) | ((uint64_t)size << 3) | ((uint64_t)sub << 1) | (bold ? 1 : 0);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    Glyph g{0, 0, 0, 0, 0, size * 64 / 3, {}};
    if (!faces_.empty()) {
        int which = faceFor(cp);
        bool real = bold && which == 0 && bold_ && FT_Get_Char_Index((FT_Face)bold_, cp) != 0;
        FT_Face face = (FT_Face)(real ? bold_ : faces_[which]);
        FT_Set_Pixel_Sizes(face, 0, (FT_UInt)size);
        if (FT_Load_Char(face, cp, FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP | FT_LOAD_TARGET_LIGHT) == 0) {
            FT_GlyphSlot slot = face->glyph;
            FT_Pos strength = 0;
            if (bold && !real && slot->format == FT_GLYPH_FORMAT_OUTLINE) {
                strength = FT_MulFix(face->units_per_EM, face->size->metrics.y_scale) / 28;
                FT_Outline_Embolden(&slot->outline, strength);
            }
            if (sub && slot->format == FT_GLYPH_FORMAT_OUTLINE) FT_Outline_Translate(&slot->outline, sub * 16, 0);
            FT_Pos advance = slot->linearHoriAdvance / 1024 + strength;  // 16.16 to 26.6, unrounded
            if (FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL) == 0) {
                FT_Bitmap& b = slot->bitmap;
                g.w = (int)b.width;
                g.h = (int)b.rows;
                g.pitch = (int)b.width;
                g.left = slot->bitmap_left;
                g.top = slot->bitmap_top;
                g.advance = (int)advance;
                g.bmp.resize((size_t)g.w * g.h);
                for (int y = 0; y < g.h; y++)
                    for (int x = 0; x < g.w; x++) g.bmp[y * g.w + x] = b.buffer[y * b.pitch + x];
            }
        }
    }
    if (cache_.size() > 6000) cache_.clear();
    return cache_[key] = std::move(g);
}

int Fonts::ascent(int size) {
    auto it = ascent_.find(size);
    if (it != ascent_.end()) return it->second;
    // Normalised ascent: cap height plus a fixed share of the size. Keeps layout identical
    // across fonts with very different ascender metrics (Switch shared font vs. desktop fonts).
    int cap = glyph('H', size, false).top;
    if (cap <= 0) cap = size * 7 / 10;
    int a = cap + (size + 2) / 5;
    return ascent_[size] = a;
}

int Fonts::lineHeight(int size) {
    auto it = line_.find(size);
    if (it != line_.end()) return it->second;
    int h = size * 5 / 4;
    if (!faces_.empty()) {
        FT_Face f = (FT_Face)faces_[0];
        FT_Set_Pixel_Sizes(f, 0, (FT_UInt)size);
        h = (int)((f->size->metrics.ascender - f->size->metrics.descender) >> 6);
    }
    return line_[size] = h;
}

int Fonts::width(const std::string& s, int size, bool bold) { return (widthFx(s, size, bold) + 63) >> 6; }

int Fonts::widthFx(const std::string& s, int size, bool bold) {
    int w = 0;
    for (size_t i = 0; i < s.size();) w += glyph(utf8Next(s, i), size, bold).advance;
    return w;
}

std::string Fonts::ellipsize(const std::string& s, int size, bool bold, int maxW) {
    if (maxW <= 0 || width(s, size, bold) <= maxW) return s;
    const std::string dots = "...";
    int dw = widthFx(dots, size, bold);
    int w = 0;
    size_t i = 0, cut = 0;
    while (i < s.size()) {
        size_t start = i;
        int a = glyph(utf8Next(s, i), size, bold).advance;
        if (w + a + dw > maxW * 64) break;
        w += a;
        cut = i;
        (void)start;
    }
    return s.substr(0, cut) + dots;
}

int Fonts::draw(Canvas& c, int x, int y, const std::string& text, int size, Color col, bool bold, int maxW, Align align) {
    std::string s = maxW > 0 ? ellipsize(text, size, bold, maxW) : text;
    int w = width(s, size, bold);
    if (align == Align::Center) x -= w / 2;
    else if (align == Align::Right) x -= w;
    int base = y + ascent(size);
    int pen = x * 64;  // 26.6
    for (size_t i = 0; i < s.size();) {
        int at = pen + 8;  // to the nearest quarter pixel
        const Glyph& g = glyph(utf8Next(s, i), size, bold, (at >> 4) & 3);
        if (g.w && g.h) c.mask(g.bmp.data(), g.w, g.h, g.pitch, (at >> 6) + g.left, base - g.top, col);
        pen += g.advance;
    }
    return w;
}

std::vector<std::string> Fonts::wrap(const std::string& s, int size, int maxW, bool bold) {
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t nl = s.find('\n', pos);
        std::string para = s.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        std::string line;
        size_t i = 0;
        while (i < para.size()) {
            size_t sp = para.find(' ', i);
            std::string word = para.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
            // Hard-break words that can't fit on a line by themselves (long paths).
            while (width(word, size, bold) > maxW) {
                if (!line.empty()) {
                    lines.push_back(line);
                    line.clear();
                }
                size_t k = 0, cut = 0;
                int w = 0;
                while (k < word.size()) {
                    size_t before = k;
                    int a = glyph(utf8Next(word, k), size, bold).advance;
                    if (w + a > maxW * 64 && cut > 0) {
                        k = before;
                        break;
                    }
                    w += a;
                    cut = k;
                }
                lines.push_back(word.substr(0, cut));
                word = word.substr(cut);
            }
            std::string trial = line.empty() ? word : line + " " + word;
            if (!line.empty() && width(trial, size, bold) > maxW) {
                lines.push_back(line);
                line = word;
            } else {
                line = trial;
            }
            if (sp == std::string::npos) break;
            i = sp + 1;
        }
        lines.push_back(line);
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return lines;
}

}  // namespace ui
