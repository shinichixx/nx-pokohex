// The photos taken in the game (G00/SCSHDAT.BIN): JPEG files inside a zlib stream. Read only.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace poko {

using Jpeg = std::vector<uint8_t>;

// Reads the file in pieces: unpacked it is over 80 MB, the photos in it are about 1 MB. Throws SaveError.
std::vector<Jpeg> readPhotos(const std::string& path);
// The same photo always gets the same file name, so exporting twice makes no copies.
std::string photoFileName(const Jpeg& photo);

}  // namespace poko
