// Lazy PNG icon loading from romfs with a bounded cache.
#pragma once
#include <string>

#include "canvas.h"

namespace ui {

// Returns nullptr when the image doesn't exist.
const Image* loadImage(const std::string& path);
void clearImageCache();

const Image* itemIcon(int itemId);       // uses item_menuicon.bin mapping like PokoHex
const Image* villagerIcon(int index);    // uses villager_portrait.bin
const Image* skillIcon(int index);
const Image* reactionIcon(int index);
const Image* wardrobeIcon(int itemId);
const Image* uiIcon(const std::string& name);  // section and save-source icons
const Image* paintSwatch(int color);     // 1..18

// Decodes a JPEG and scales it into w x h: filling it and cutting off the rest (`cover`), or whole with a black border.
// `radius` rounds the corners. The result has no pixels when the data can't be read.
Image jpegImage(const std::vector<uint8_t>& data, int w, int h, bool cover, float radius, int* fullW = nullptr, int* fullH = nullptr);

}  // namespace ui
