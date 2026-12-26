// FreeType text rendering with per-codepoint fallback across several faces.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "canvas.h"

namespace ui {

enum class Align { Left, Center, Right };

class Fonts {
   public:
    Fonts();
    ~Fonts();
    // Data must outlive Fonts (Switch shared font memory or owned buffers).
    bool addFace(const uint8_t* data, size_t size, int faceIndex = 0);
    bool addFaceFile(const std::string& path, int faceIndex = 0);
    // Real semibold for the first face; the other faces are thickened instead.
    bool setBoldFile(const std::string& path);
    bool ready() const { return !faces_.empty(); }

    int width(const std::string& s, int size, bool bold = false);
    int ascent(int size);
    int lineHeight(int size);
    // Draws text with its top at y. Returns drawn width. maxW>0 ellipsizes.
    int draw(Canvas& c, int x, int y, const std::string& s, int size, Color col, bool bold = false, int maxW = -1,
             Align align = Align::Left);
    std::string ellipsize(const std::string& s, int size, bool bold, int maxW);
    // Word-wrap into lines no wider than maxW.
    std::vector<std::string> wrap(const std::string& s, int size, int maxW, bool bold = false);

   private:
    struct Glyph {
        int w, h, left, top, pitch;
        int advance;  // 26.6 fixed point
        std::vector<uint8_t> bmp;
    };
    // sub: quarter-pixel shift to the right, 0..3
    const Glyph& glyph(uint32_t cp, int size, bool bold, int sub = 0);
    int widthFx(const std::string& s, int size, bool bold);
    bool readFile(const std::string& path);
    int faceFor(uint32_t cp);
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::vector<void*> faces_;  // FT_Face
    void* bold_ = nullptr;      // FT_Face
    std::vector<std::vector<uint8_t>> owned_;
    std::unordered_map<uint64_t, Glyph> cache_;
    std::unordered_map<uint32_t, int> faceForCp_;
    std::unordered_map<int, int> ascent_, line_;
};

// Decode one UTF-8 codepoint; advances i.
uint32_t utf8Next(const std::string& s, size_t& i);

}  // namespace ui
