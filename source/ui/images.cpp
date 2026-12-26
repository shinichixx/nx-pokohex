#include "images.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <unordered_map>

#include "../core/resources.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO_WRITE
#include "../../third_party/stb_image.h"

namespace ui {

static std::unordered_map<std::string, std::unique_ptr<Image>> g_cache;

const Image* loadImage(const std::string& path) {
    auto it = g_cache.find(path);
    if (it != g_cache.end()) return it->second.get();
    if (g_cache.size() > 450) g_cache.clear();
    int w, h, n;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!data) {
        g_cache[path] = nullptr;
        return nullptr;
    }
    std::unique_ptr<Image> img(new Image);
    img->w = w;
    img->h = h;
    img->px.resize((size_t)w * h);
    for (int i = 0; i < w * h; i++)
        img->px[i] = (uint32_t)data[i * 4] | ((uint32_t)data[i * 4 + 1] << 8) | ((uint32_t)data[i * 4 + 2] << 16) |
                     ((uint32_t)data[i * 4 + 3] << 24);
    stbi_image_free(data);
    const Image* out = img.get();
    g_cache[path] = std::move(img);
    return out;
}

void clearImageCache() { g_cache.clear(); }

static std::string num4(int v) {
    char b[16];
    snprintf(b, sizeof b, "%04d", v);
    return b;
}

const Image* itemIcon(int itemId) {
    static std::vector<uint16_t> map = poko::res::readU16("item_menuicon.bin");
    if (itemId <= 0) return nullptr;
    int icon = (size_t)itemId < map.size() ? map[itemId] : 0;
    if (icon == 0) icon = 565;
    return loadImage(poko::res::path("icon/item/item_" + num4(icon) + ".png"));
}

const Image* villagerIcon(int index) {
    static std::vector<uint16_t> map = poko::res::readU16("villager_portrait.bin");
    int p = (index >= 0 && (size_t)index < map.size()) ? map[index] : 0;
    if (p == 0) return nullptr;
    return loadImage(poko::res::path("icon/villager/villager_" + num4(p) + ".png"));
}

const Image* skillIcon(int index) { return loadImage(poko::res::path("icon/skill/skill_" + num4(index) + ".png")); }
const Image* reactionIcon(int index) {
    return loadImage(poko::res::path("icon/reaction/reaction_" + num4(index) + ".png"));
}
const Image* wardrobeIcon(int itemId) {
    return loadImage(poko::res::path("icon/wardrobe/wardrobe_" + num4(itemId) + ".png"));
}
const Image* uiIcon(const std::string& name) { return loadImage(poko::res::path("icon/ui/" + name + ".png")); }
const Image* paintSwatch(int color) {
    char b[16];
    snprintf(b, sizeof b, "%02d", color);
    return loadImage(poko::res::path(std::string("icon/paint/paint_") + b + ".png"));
}

Image jpegImage(const std::vector<uint8_t>& data, int w, int h, bool cover, float radius, int* fullW, int* fullH) {
    Image out;
    int iw = 0, ih = 0, n;
    unsigned char* src = stbi_load_from_memory(data.data(), (int)data.size(), &iw, &ih, &n, 3);
    if (fullW) *fullW = iw;
    if (fullH) *fullH = ih;
    if (!src) return out;
    out.w = w;
    out.h = h;
    out.px.assign((size_t)w * h, 0xFF000000u);
    float sx = (float)iw / w, sy = (float)ih / h, scale = cover ? std::min(sx, sy) : std::max(sx, sy);  // source pixels per pixel
    float left = (iw - w * scale) / 2, top = (ih - h * scale) / 2;
    for (int y = 0; y < h; y++) {
        int y0 = std::max(0, (int)std::floor(top + y * scale)), y1 = std::min(ih, std::max(y0 + 1, (int)(top + (y + 1) * scale)));
        for (int x = 0; x < w; x++) {
            int x0 = std::max(0, (int)std::floor(left + x * scale)), x1 = std::min(iw, std::max(x0 + 1, (int)(left + (x + 1) * scale)));
            unsigned r = 0, g = 0, b = 0, k = 0;
            for (int j = y0; j < y1; j++) {
                const unsigned char* p = src + ((size_t)j * iw + x0) * 3;
                for (int i = x0; i < x1; i++, p += 3, k++) r += p[0], g += p[1], b += p[2];
            }
            float dx = std::max({radius - x - 0.5f, x + 0.5f - (w - radius), 0.0f});
            float dy = std::max({radius - y - 0.5f, y + 0.5f - (h - radius), 0.0f});
            unsigned a = (unsigned)(255 * std::clamp(radius + 0.5f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f));
            if (radius <= 0) a = 255;
            out.px[(size_t)y * w + x] = k ? r / k | (g / k) << 8 | (b / k) << 16 | a << 24 : a << 24;
        }
    }
    stbi_image_free(src);
    return out;
}

}  // namespace ui
