#include "images.h"

#include <cstdio>
#include <memory>
#include <unordered_map>

#include "../core/resources.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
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

}  // namespace ui
