// Interface between the editor UI and the host system (Switch or desktop test harness).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace app {

enum Btn : uint32_t {
    BtnA = 1u << 0,
    BtnB = 1u << 1,
    BtnX = 1u << 2,
    BtnY = 1u << 3,
    BtnL = 1u << 4,
    BtnR = 1u << 5,
    BtnZL = 1u << 6,
    BtnZR = 1u << 7,
    BtnPlus = 1u << 8,
    BtnMinus = 1u << 9,
    BtnUp = 1u << 10,
    BtnDown = 1u << 11,
    BtnLeft = 1u << 12,
    BtnRight = 1u << 13,
    BtnLS = 1u << 14,  // stick clicks
    BtnRS = 1u << 15,
};

struct Input {
    uint32_t pressed = 0;  // edge + auto-repeat for directions/shoulders
    bool has(uint32_t b) const { return (pressed & b) != 0; }
};

struct SaveSource {
    enum Kind { Console, Folder, Zip } kind = Console;
    std::string title;   // account nickname or file name
    std::string detail;  // "Console save · 0100F4300BF2C000"
    std::string key;     // folder name for backups
    uint64_t appId = 0;
    uint64_t uid[2] = {0, 0};
    std::string path;  // folder or .zip file on the SD card
};

class Platform {
   public:
    virtual ~Platform() = default;
    virtual std::vector<SaveSource> scan() = 0;
    // Mount/open a source. Returns the root directory of the save on success.
    virtual bool mount(const SaveSource& src, std::string& root, std::string& err) = 0;
    virtual bool commit() = 0;  // flush journaled save (no-op for folders)
    // After a write/restore: for zip sources, repack the work folder into the original .zip.
    virtual bool finalize(std::string& err) { return true; }
    virtual void unmount() = 0;
    virtual bool keyboard(const std::string& header, const std::string& initial, bool numeric, int maxChars,
                          std::string& out) = 0;
    virtual std::string backupBase() = 0;  // e.g. sdmc:/switch/PoKoHeX/backups
    virtual std::string timestamp() = 0;   // YYYY-MM-DD_HH-MM-SS
    virtual void present() = 0;            // redraw + flip now (progress overlays)
    virtual bool darkTheme() { return false; }  // system theme setting
    virtual std::string about() = 0;       // short platform text for the About row
};

}  // namespace app
