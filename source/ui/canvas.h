// Software 2D renderer on an RGBA8888 buffer (libnx framebuffer or host image).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ui {

struct Color {
    uint8_t r, g, b, a;
    constexpr Color(uint8_t r_ = 0, uint8_t g_ = 0, uint8_t b_ = 0, uint8_t a_ = 255) : r(r_), g(g_), b(b_), a(a_) {}
    constexpr Color alpha(uint8_t na) const { return Color(r, g, b, (uint8_t)(a * na / 255)); }
};
constexpr Color rgb(uint32_t hex, uint8_t a = 255) {
    return Color((uint8_t)(hex >> 16), (uint8_t)(hex >> 8), (uint8_t)hex, a);
}

struct Rect {
    int x, y, w, h;
};

struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // RGBA (R in low byte), premultiplied = false
};

class Canvas {
   public:
    Canvas() = default;
    void attach(uint32_t* pixels, int w, int h, int stride);
    int width() const { return w_; }
    int height() const { return h_; }

    void pushClip(Rect r);
    void popClip();

    void clear(Color c);
    void fill(int x, int y, int w, int h, Color c);
    void roundRect(int x, int y, int w, int h, float r, Color c);
    void roundRectStroke(int x, int y, int w, int h, float r, float t, Color c);
    // Soft shadow around a rounded rectangle; fades out over `blur` pixels.
    void shadow(int x, int y, int w, int h, float r, int blur, Color c);
    void circle(float cx, float cy, float r, Color c);
    // Slice of a ring between two angles (radians, less than half a turn apart), `gap` pixels away from its neighbours.
    void slice(float cx, float cy, float inner, float outer, float from, float to, float gap, Color c);
    void hgradient(int x, int y, int w, int h, Color a, Color b);
    void vgradient(int x, int y, int w, int h, Color a, Color b);
    // Draw `img` scaled into the box (bilinear), multiplied by `tint` alpha.
    void image(const Image& img, int x, int y, int w, int h, uint8_t opacity = 255);
    // 8-bit coverage mask (glyphs).
    void mask(const uint8_t* m, int mw, int mh, int pitch, int x, int y, Color c);

    uint32_t* pixels() { return px_; }
    int stride() const { return stride_; }

   private:
    inline void blend(int x, int y, Color c, int cov);
    uint32_t* px_ = nullptr;
    int w_ = 0, h_ = 0, stride_ = 0;
    std::vector<Rect> clips_;
    Rect clip_{0, 0, 0, 0};
};

}  // namespace ui
