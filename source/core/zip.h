// Minimal ZIP reader/writer (stored + deflate, no ZIP64), enough for JKSV save archives.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace poko {

struct ZipEntry {
    std::string name;           // "G00/CMNDAT.BIN", directories end with '/'
    std::vector<uint8_t> data;  // uncompressed
    uint16_t modTime = 0, modDate = 0;
    bool isDir() const { return !name.empty() && name.back() == '/'; }
};

bool zipRead(const std::string& path, std::vector<ZipEntry>& out, std::string& err);
// Names only (reads the central directory, no decompression).
bool zipList(const std::string& path, std::vector<std::string>& names, std::string& err);
// Writes to path + ".tmp", then replaces `path`.
bool zipWrite(const std::string& path, const std::vector<ZipEntry>& entries, std::string& err);

// Prefix inside the archive that holds G00/ and S00/ ("" or "something/"); false if not a Pokopia save.
bool zipFindSaveRoot(const std::vector<std::string>& names, std::string& prefix);

// Unpack a JKSV zip into `dir` (emptied first). `root` receives the folder holding G00/S00.
bool zipExtractSave(const std::string& zipPath, const std::string& dir, std::string& root, std::string& err);
// Rebuild `zipPath` from the files in `dir`, keeping the original entry order and timestamps.
bool zipRepackSave(const std::string& zipPath, const std::string& dir, std::string& err);

}  // namespace poko
