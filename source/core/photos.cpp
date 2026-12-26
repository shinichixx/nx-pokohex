// The layout of the photo file follows Pokopia-Editor by cycalo (https://github.com/cycalo/Pokopia-Editor, GPLv3).
#include "photos.h"

#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <memory>

#include "save.h"

namespace poko {
namespace {

constexpr size_t Header = 0x40, SlotSize = 0x3E800;

// Length of the JPEG at the start of `d`, 0 if it isn't a whole one.
size_t jpegLength(const Jpeg& d) {
    size_t i = 2;
    while (i + 4 <= d.size() && d[i] == 0xFF) {
        uint8_t marker = d[i + 1];
        size_t len = ((size_t)d[i + 2] << 8) | d[i + 3];
        if (len < 2) return 0;
        i += 2 + len;
        if (marker != 0xDA) continue;
        // Picture data: FF is followed by 00 or a restart mark, until the next real marker.
        for (; i + 1 < d.size(); i++) {
            if (d[i] != 0xFF || d[i + 1] == 0 || (d[i + 1] >= 0xD0 && d[i + 1] <= 0xD7)) continue;
            if (d[i + 1] == 0xD9) return i + 2;
            break;  // another segment follows, as in progressive JPEGs
        }
    }
    return 0;
}

// Collects the photos from a stream of bytes. Each has a slot of a fixed size and starts with FF D8 FF.
class Scanner {
   public:
    std::vector<Jpeg> photos;
    void feed(const uint8_t* p, size_t n) {
        for (size_t i = 0; i < n; i++) {
            seen_ = (seen_ << 8 | p[i]) & 0xFFFFFF;
            if (!open_) {
                if (seen_ != 0xFFD8FF) continue;
                open_ = true;
                slot_ = {0xFF, 0xD8, 0xFF};
                continue;
            }
            size_t take = std::min(n - i, SlotSize - slot_.size());
            slot_.insert(slot_.end(), p + i, p + i + take);
            i += take - 1;
            if (slot_.size() == SlotSize) finish();
        }
    }
    void finish() {
        if (!open_) return;
        slot_.resize(jpegLength(slot_));
        if (!slot_.empty()) photos.push_back(std::move(slot_));
        slot_ = {};
        open_ = false;
        seen_ = 0;
    }

   private:
    Jpeg slot_;
    uint32_t seen_ = 0;
    bool open_ = false;
};

struct Closer {
    void operator()(FILE* f) const { fclose(f); }
};

struct Inflater {
    z_stream zs{};
    bool ok = inflateInit(&zs) == Z_OK;
    ~Inflater() {
        if (ok) inflateEnd(&zs);
    }
};

}  // namespace

std::vector<Jpeg> readPhotos(const std::string& path) {
    std::unique_ptr<FILE, Closer> f(fopen(path.c_str(), "rb"));
    if (!f) throw SaveError("This save has no photo file.");
    uint8_t head[Header];
    if (fread(head, 1, Header, f.get()) != Header || rd32(head) != SaveFile::Magic) throw SaveError("The photo file is not supported.");
    size_t length = rd32(head + 0x10);
    if (length <= Header) throw SaveError("The photo file is damaged.");
    size_t left = length - Header;

    Inflater z;
    if (!z.ok) throw SaveError("Decompression failed.");
    std::vector<uint8_t> in(64 * 1024), out(256 * 1024);
    Scanner scan;
    int rc = Z_OK;
    while (rc != Z_STREAM_END) {
        if (z.zs.avail_in == 0) {
            size_t got = fread(in.data(), 1, std::min(left, in.size()), f.get());
            if (got == 0) throw SaveError("The photo file is damaged.");
            left -= got;
            z.zs.next_in = in.data();
            z.zs.avail_in = (uInt)got;
        }
        z.zs.next_out = out.data();
        z.zs.avail_out = (uInt)out.size();
        rc = inflate(&z.zs, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END) throw SaveError("The photo file is damaged.");
        scan.feed(out.data(), out.size() - z.zs.avail_out);
    }
    scan.finish();
    return std::move(scan.photos);
}

std::string photoFileName(const Jpeg& photo) {
    char b[32];
    snprintf(b, sizeof b, "photo_%08lx.jpg", (unsigned long)crc32(0, photo.data(), (uInt)photo.size()));
    return b;
}

}  // namespace poko
