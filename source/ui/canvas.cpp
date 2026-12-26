#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ui {

void Canvas::attach(uint32_t* pixels, int w, int h, int stride) {
    px_ = pixels;
    w_ = w;
    h_ = h;
    stride_ = stride;
    clips_.clear();
    clip_ = {0, 0, w, h};
}

static Rect intersect(Rect a, Rect b) {
    int x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
    int x1 = std::min(a.x + a.w, b.x + b.w), y1 = std::min(a.y + a.h, b.y + b.h);
    return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

void Canvas::pushClip(Rect r) {
    clips_.push_back(clip_);
    clip_ = intersect(clip_, r);
}

void Canvas::popClip() {
    if (clips_.empty()) return;
    clip_ = clips_.back();
    clips_.pop_back();
}

static inline uint32_t pack(int r, int g, int b) { return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | 0xFF000000u; }

inline void Canvas::blend(int x, int y, Color c, int cov) {
    // cov 0..255, combined with color alpha
    int a = c.a * cov / 255;
    if (a <= 0) return;
    uint32_t& d = px_[y * stride_ + x];
    if (a >= 255) {
        d = pack(c.r, c.g, c.b);
        return;
    }
    int dr = d & 0xFF, dg = (d >> 8) & 0xFF, db = (d >> 16) & 0xFF;
    int ia = 255 - a;
    d = pack((c.r * a + dr * ia + 127) / 255, (c.g * a + dg * ia + 127) / 255, (c.b * a + db * ia + 127) / 255);
}

void Canvas::clear(Color c) {
    uint32_t v = pack(c.r, c.g, c.b);
    for (int y = 0; y < h_; y++) std::fill(px_ + y * stride_, px_ + y * stride_ + w_, v);
}

void Canvas::fill(int x, int y, int w, int h, Color c) {
    Rect r = intersect({x, y, w, h}, clip_);
    if (r.w <= 0 || r.h <= 0 || c.a == 0) return;
    if (c.a == 255) {
        uint32_t v = pack(c.r, c.g, c.b);
        for (int yy = r.y; yy < r.y + r.h; yy++) std::fill(px_ + yy * stride_ + r.x, px_ + yy * stride_ + r.x + r.w, v);
        return;
    }
    for (int yy = r.y; yy < r.y + r.h; yy++)
        for (int xx = r.x; xx < r.x + r.w; xx++) blend(xx, yy, c, 255);
}

// Coverage of a pixel against a rounded rectangle via signed distance (1px AA).
static inline float rrDist(float px, float py, float x, float y, float w, float h, float r) {
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    float qx = std::fabs(px - cx) - (w * 0.5f - r);
    float qy = std::fabs(py - cy) - (h * 0.5f - r);
    float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

void Canvas::roundRect(int x, int y, int w, int h, float r, Color c) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w, h) * 0.5f);
    int ri = (int)std::ceil(r) + 1;
    // Body without corners: fast fills
    fill(x + ri, y, w - 2 * ri, h, c);
    // On small shapes (pills, progress bars) the corners meet; they must not overlap or see-through colors draw twice.
    int left = std::min(ri, (w + 1) / 2), right = std::min(ri, w - left);
    int top = std::min(ri, (h + 1) / 2), bottom = std::min(ri, h - top);
    fill(x, y + top, left, h - top - bottom, c);
    fill(x + w - right, y + top, right, h - top - bottom, c);
    // Corner strips with AA
    Rect strips[4] = {{x, y, left, top},
                      {x + w - right, y, right, top},
                      {x, y + h - bottom, left, bottom},
                      {x + w - right, y + h - bottom, right, bottom}};
    for (auto s : strips) {
        Rect rr = intersect(s, clip_);
        for (int yy = rr.y; yy < rr.y + rr.h; yy++)
            for (int xx = rr.x; xx < rr.x + rr.w; xx++) {
                float d = rrDist(xx + 0.5f, yy + 0.5f, (float)x, (float)y, (float)w, (float)h, r);
                float cov = std::clamp(0.5f - d, 0.0f, 1.0f);
                if (cov > 0) blend(xx, yy, c, (int)(cov * 255));
            }
    }
}

void Canvas::roundRectStroke(int x, int y, int w, int h, float r, float t, Color c) {
    Rect rr = intersect({x, y, w, h}, clip_);
    r = std::min(r, std::min(w, h) * 0.5f);
    float ri = std::max(0.0f, r - t);
    for (int yy = rr.y; yy < rr.y + rr.h; yy++) {
        bool edgeRow = (yy < y + t + r + 1) || (yy >= y + h - t - r - 1);
        for (int xx = rr.x; xx < rr.x + rr.w; xx++) {
            if (!edgeRow && xx >= x + t + 1 && xx < x + w - t - 1) {
                xx = x + w - (int)t - 2;
                continue;
            }
            float d = rrDist(xx + 0.5f, yy + 0.5f, (float)x, (float)y, (float)w, (float)h, r);
            float di = rrDist(xx + 0.5f, yy + 0.5f, x + t, y + t, w - 2 * t, h - 2 * t, ri);
            float cov = std::clamp(0.5f - d, 0.0f, 1.0f) - std::clamp(0.5f - di, 0.0f, 1.0f);
            if (cov > 0) blend(xx, yy, c, (int)(cov * 255));
        }
    }
}

void Canvas::shadow(int x, int y, int w, int h, float r, int blur, Color c) {
    Rect rr = intersect({x - blur, y - blur, w + 2 * blur, h + 2 * blur}, clip_);
    int in = (int)r;  // the middle is covered by whatever casts the shadow
    for (int yy = rr.y; yy < rr.y + rr.h; yy++)
        for (int xx = rr.x; xx < rr.x + rr.w; xx++) {
            if (yy >= y + in && yy < y + h - in && xx == x + in && w > 2 * in) xx = x + w - in;
            if (xx >= rr.x + rr.w) break;
            float d = rrDist(xx + 0.5f, yy + 0.5f, (float)x, (float)y, (float)w, (float)h, r);
            float t = std::clamp(1.0f - d / blur, 0.0f, 1.0f);
            blend(xx, yy, c, (int)(t * t * 255));
        }
}

void Canvas::circle(float cx, float cy, float r, Color c) {
    int x0 = (int)std::floor(cx - r - 1), x1 = (int)std::ceil(cx + r + 1);
    int y0 = (int)std::floor(cy - r - 1), y1 = (int)std::ceil(cy + r + 1);
    Rect rr = intersect({x0, y0, x1 - x0, y1 - y0}, clip_);
    for (int yy = rr.y; yy < rr.y + rr.h; yy++)
        for (int xx = rr.x; xx < rr.x + rr.w; xx++) {
            float dx = xx + 0.5f - cx, dy = yy + 0.5f - cy;
            float cov = std::clamp(r + 0.5f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
            if (cov > 0) blend(xx, yy, c, (int)(cov * 255));
        }
}

void Canvas::slice(float cx, float cy, float inner, float outer, float from, float to, float gap, Color c) {
    int x0 = (int)std::floor(cx - outer - 1), y0 = (int)std::floor(cy - outer - 1), d = (int)std::ceil(2 * outer) + 3;
    Rect rr = intersect({x0, y0, d, d}, clip_);
    float fx = -std::sin(from), fy = std::cos(from), tx = std::sin(to), ty = -std::cos(to);  // normals pointing inwards
    for (int yy = rr.y; yy < rr.y + rr.h; yy++)
        for (int xx = rr.x; xx < rr.x + rr.w; xx++) {
            float dx = xx + 0.5f - cx, dy = yy + 0.5f - cy, r = std::sqrt(dx * dx + dy * dy);
            float side = std::min(dx * fx + dy * fy, dx * tx + dy * ty) - gap / 2;
            float cov = std::clamp(std::min({outer - r, r - inner, side}) + 0.5f, 0.0f, 1.0f);
            if (cov > 0) blend(xx, yy, c, (int)(cov * 255));
        }
}

void Canvas::hgradient(int x, int y, int w, int h, Color a, Color b) {
    for (int i = 0; i < w; i++) {
        float t = w > 1 ? (float)i / (w - 1) : 0;
        Color c((uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t),
                (uint8_t)(a.a + (b.a - a.a) * t));
        fill(x + i, y, 1, h, c);
    }
}

void Canvas::vgradient(int x, int y, int w, int h, Color a, Color b) {
    for (int i = 0; i < h; i++) {
        float t = h > 1 ? (float)i / (h - 1) : 0;
        Color c((uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t), (uint8_t)(a.b + (b.b - a.b) * t),
                (uint8_t)(a.a + (b.a - a.a) * t));
        fill(x, y + i, w, 1, c);
    }
}

void Canvas::image(const Image& img, int x, int y, int w, int h, uint8_t opacity) {
    if (img.w == 0 || img.h == 0 || w <= 0 || h <= 0) return;
    Rect rr = intersect({x, y, w, h}, clip_);
    if (img.w == w && img.h == h) {  // photos are prepared at the size they are shown
        for (int yy = rr.y; yy < rr.y + rr.h; yy++)
            for (int xx = rr.x; xx < rr.x + rr.w; xx++) {
                uint32_t p = img.px[(size_t)(yy - y) * w + (xx - x)];
                blend(xx, yy, Color((uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16), opacity), (int)(p >> 24));
            }
        return;
    }
    float sx = (float)img.w / w, sy = (float)img.h / h;
    for (int yy = rr.y; yy < rr.y + rr.h; yy++) {
        float fy = (yy - y + 0.5f) * sy - 0.5f;
        int y0 = std::clamp((int)std::floor(fy), 0, img.h - 1), y1 = std::min(y0 + 1, img.h - 1);
        float ty = std::clamp(fy - y0, 0.0f, 1.0f);
        for (int xx = rr.x; xx < rr.x + rr.w; xx++) {
            float fx = (xx - x + 0.5f) * sx - 0.5f;
            int x0 = std::clamp((int)std::floor(fx), 0, img.w - 1), x1 = std::min(x0 + 1, img.w - 1);
            float tx = std::clamp(fx - x0, 0.0f, 1.0f);
            uint32_t p00 = img.px[y0 * img.w + x0], p01 = img.px[y0 * img.w + x1];
            uint32_t p10 = img.px[y1 * img.w + x0], p11 = img.px[y1 * img.w + x1];
            // Premultiply during filtering to avoid dark fringes.
            float acc[4] = {0, 0, 0, 0};
            const uint32_t ps[4] = {p00, p01, p10, p11};
            const float ws[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty};
            for (int k = 0; k < 4; k++) {
                float a = (ps[k] >> 24) / 255.0f * ws[k];
                acc[0] += (ps[k] & 0xFF) * a;
                acc[1] += ((ps[k] >> 8) & 0xFF) * a;
                acc[2] += ((ps[k] >> 16) & 0xFF) * a;
                acc[3] += a;
            }
            if (acc[3] <= 0.002f) continue;
            Color c((uint8_t)std::min(255.0f, acc[0] / acc[3]), (uint8_t)std::min(255.0f, acc[1] / acc[3]),
                    (uint8_t)std::min(255.0f, acc[2] / acc[3]), opacity);
            blend(xx, yy, c, (int)(acc[3] * 255 + 0.5f));
        }
    }
}

void Canvas::mask(const uint8_t* m, int mw, int mh, int pitch, int x, int y, Color c) {
    Rect rr = intersect({x, y, mw, mh}, clip_);
    for (int yy = rr.y; yy < rr.y + rr.h; yy++) {
        const uint8_t* row = m + (yy - y) * pitch;
        for (int xx = rr.x; xx < rr.x + rr.w; xx++) {
            int cov = row[xx - x];
            if (cov) blend(xx, yy, c, cov);
        }
    }
}

}  // namespace ui
