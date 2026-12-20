#include "zip.h"

#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "bytes.h"
#include "storage.h"

namespace poko {

static bool readAll(const std::string& path, std::vector<uint8_t>& data) { return fsutil::readFile(path, data); }

struct CentralEntry {
    std::string name;
    uint16_t method, modTime, modDate, flags;
    uint32_t crc, csize, usize, localOffset;
};

static bool parseCentral(const std::vector<uint8_t>& z, std::vector<CentralEntry>& out, std::string& err) {
    if (z.size() < 22) {
        err = "Not a zip file.";
        return false;
    }
    // Find End Of Central Directory (signature 0x06054b50) scanning back over a possible comment.
    size_t minPos = z.size() > 22 + 65535 ? z.size() - 22 - 65535 : 0;
    size_t eocd = SIZE_MAX;
    for (size_t p = z.size() - 22 + 1; p-- > minPos;)
        if (rd32(&z[p]) == 0x06054b50) {
            eocd = p;
            break;
        }
    if (eocd == SIZE_MAX) {
        err = "Not a zip file (no central directory).";
        return false;
    }
    uint16_t count = rd16(&z[eocd + 10]);
    uint32_t cdSize = rd32(&z[eocd + 12]), cdOff = rd32(&z[eocd + 16]);
    if (count == 0xFFFF || cdOff == 0xFFFFFFFF) {
        err = "ZIP64 archives aren't supported.";
        return false;
    }
    if ((uint64_t)cdOff + cdSize > z.size()) {
        err = "The zip's central directory is damaged.";
        return false;
    }
    size_t p = cdOff;
    for (int i = 0; i < count; i++) {
        if (p + 46 > z.size() || rd32(&z[p]) != 0x02014b50) {
            err = "The zip's central directory is damaged.";
            return false;
        }
        CentralEntry e;
        e.flags = rd16(&z[p + 8]);
        e.method = rd16(&z[p + 10]);
        e.modTime = rd16(&z[p + 12]);
        e.modDate = rd16(&z[p + 14]);
        e.crc = rd32(&z[p + 16]);
        e.csize = rd32(&z[p + 20]);
        e.usize = rd32(&z[p + 24]);
        uint16_t nlen = rd16(&z[p + 28]), xlen = rd16(&z[p + 30]), clen = rd16(&z[p + 32]);
        e.localOffset = rd32(&z[p + 42]);
        if (p + 46 + nlen > z.size()) {
            err = "The zip's central directory is damaged.";
            return false;
        }
        e.name.assign((const char*)&z[p + 46], nlen);
        for (auto& ch : e.name)
            if (ch == '\\') ch = '/';
        out.push_back(e);
        p += 46 + nlen + xlen + clen;
    }
    return true;
}

bool zipList(const std::string& path, std::vector<std::string>& names, std::string& err) {
    // Read only the end of the file (EOCD + central directory) so scanning big zips stays fast.
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        err = "Couldn't read " + path;
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    long tail = size < 65557 ? size : 65557;
    std::vector<uint8_t> t((size_t)(tail > 0 ? tail : 0));
    fseek(f, size - tail, SEEK_SET);
    bool ok = tail > 0 && fread(t.data(), 1, t.size(), f) == t.size();
    size_t eocd = SIZE_MAX;
    if (ok && t.size() >= 22)
        for (size_t p = t.size() - 22 + 1; p-- > 0;)
            if (rd32(&t[p]) == 0x06054b50) {
                eocd = p;
                break;
            }
    if (!ok || eocd == SIZE_MAX) {
        fclose(f);
        err = "Not a zip file.";
        return false;
    }
    uint16_t count = rd16(&t[eocd + 10]);
    uint32_t cdSize = rd32(&t[eocd + 12]), cdOff = rd32(&t[eocd + 16]);
    if (count == 0xFFFF || cdOff == 0xFFFFFFFF || (uint64_t)cdOff + cdSize > (uint64_t)size) {
        fclose(f);
        err = "Unsupported or damaged zip.";
        return false;
    }
    std::vector<uint8_t> cd(cdSize);
    fseek(f, cdOff, SEEK_SET);
    ok = cdSize == 0 || fread(cd.data(), 1, cd.size(), f) == cd.size();
    fclose(f);
    if (!ok) {
        err = "Couldn't read the zip directory.";
        return false;
    }
    size_t q = 0;
    for (int i = 0; i < count; i++) {
        if (q + 46 > cd.size() || rd32(&cd[q]) != 0x02014b50) {
            err = "The zip's central directory is damaged.";
            return false;
        }
        uint16_t nlen = rd16(&cd[q + 28]), xlen = rd16(&cd[q + 30]), clen = rd16(&cd[q + 32]);
        if (q + 46 + nlen > cd.size()) {
            err = "The zip's central directory is damaged.";
            return false;
        }
        std::string n((const char*)&cd[q + 46], nlen);
        for (auto& ch : n)
            if (ch == '\\') ch = '/';
        names.push_back(n);
        q += 46 + nlen + xlen + clen;
    }
    return true;
}

bool zipRead(const std::string& path, std::vector<ZipEntry>& out, std::string& err) {
    std::vector<uint8_t> z;
    if (!readAll(path, z)) {
        err = "Couldn't read " + path;
        return false;
    }
    std::vector<CentralEntry> cd;
    if (!parseCentral(z, cd, err)) return false;
    for (auto& c : cd) {
        if (c.flags & 1) {
            err = "Encrypted zips aren't supported.";
            return false;
        }
        size_t lp = c.localOffset;
        if (lp + 30 > z.size() || rd32(&z[lp]) != 0x04034b50) {
            err = "The zip is damaged (" + c.name + ").";
            return false;
        }
        size_t dataOff = lp + 30 + rd16(&z[lp + 26]) + rd16(&z[lp + 28]);
        if (dataOff + c.csize > z.size()) {
            err = "The zip is damaged (" + c.name + ").";
            return false;
        }
        ZipEntry e;
        e.name = c.name;
        e.modTime = c.modTime;
        e.modDate = c.modDate;
        e.data.resize(c.usize);
        if (c.method == 0) {
            if (c.csize != c.usize) {
                err = "The zip is damaged (" + c.name + ").";
                return false;
            }
            if (c.usize) memcpy(e.data.data(), &z[dataOff], c.usize);
        } else if (c.method == 8 && c.usize == 0) {
            // Empty file or folder entry stored with deflate: nothing to unpack.
        } else if (c.method == 8) {
            z_stream zs{};
            if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
                err = "Decompression failed.";
                return false;
            }
            zs.next_in = &z[dataOff];
            zs.avail_in = c.csize;
            zs.next_out = e.data.data();
            zs.avail_out = (uInt)e.data.size();
            int rc = inflate(&zs, Z_FINISH);
            size_t got = zs.total_out;
            inflateEnd(&zs);
            if ((rc != Z_STREAM_END && !(rc == Z_BUF_ERROR && c.usize == 0)) || got != c.usize) {
                err = "Couldn't unpack " + c.name + " from the zip.";
                return false;
            }
        } else {
            err = "Unsupported zip compression in " + c.name + ".";
            return false;
        }
        if ((uint32_t)crc32(0, e.data.data(), (uInt)e.data.size()) != c.crc) {
            err = "Checksum mismatch for " + c.name + ". The zip may be damaged.";
            return false;
        }
        out.push_back(std::move(e));
    }
    return true;
}

static void put16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back((uint8_t)x);
    v.push_back((uint8_t)(x >> 8));
}
static void put32(std::vector<uint8_t>& v, uint32_t x) {
    put16(v, (uint16_t)x);
    put16(v, (uint16_t)(x >> 16));
}

bool zipWrite(const std::string& path, const std::vector<ZipEntry>& entries, std::string& err) {
    std::vector<uint8_t> out, central;
    if (entries.size() >= 0xFFFF) {
        err = "Too many files for a zip.";
        return false;
    }
    for (auto& e : entries) {
        uint32_t crc = (uint32_t)crc32(0, e.data.data(), (uInt)e.data.size());
        std::vector<uint8_t> comp;
        uint16_t method = 0;
        if (!e.isDir() && !e.data.empty()) {
            uLong bound = compressBound((uLong)e.data.size()) + 16;
            comp.resize(bound);
            z_stream zs{};
            if (deflateInit2(&zs, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
                err = "Compression failed.";
                return false;
            }
            zs.next_in = const_cast<Bytef*>(e.data.data());
            zs.avail_in = (uInt)e.data.size();
            zs.next_out = comp.data();
            zs.avail_out = (uInt)comp.size();
            int rc = deflate(&zs, Z_FINISH);
            size_t n = zs.total_out;
            deflateEnd(&zs);
            if (rc != Z_STREAM_END) {
                err = "Compression failed.";
                return false;
            }
            comp.resize(n);
            method = 8;
            if (comp.size() >= e.data.size()) {  // incompressible: store
                comp = e.data;
                method = 0;
            }
        } else {
            comp = e.data;
        }
        if ((uint64_t)out.size() + comp.size() + 30 + e.name.size() > 0xFFFFFFF0ULL) {
            err = "The save is too large for a zip.";
            return false;
        }
        uint32_t offset = (uint32_t)out.size();
        // Local header
        put32(out, 0x04034b50);
        put16(out, 20);
        put16(out, 0x0800);  // UTF-8 names
        put16(out, method);
        put16(out, e.modTime);
        put16(out, e.modDate);
        put32(out, crc);
        put32(out, (uint32_t)comp.size());
        put32(out, (uint32_t)e.data.size());
        put16(out, (uint16_t)e.name.size());
        put16(out, 0);
        out.insert(out.end(), e.name.begin(), e.name.end());
        out.insert(out.end(), comp.begin(), comp.end());
        // Central directory record
        put32(central, 0x02014b50);
        put16(central, 20);
        put16(central, 20);
        put16(central, 0x0800);
        put16(central, method);
        put16(central, e.modTime);
        put16(central, e.modDate);
        put32(central, crc);
        put32(central, (uint32_t)comp.size());
        put32(central, (uint32_t)e.data.size());
        put16(central, (uint16_t)e.name.size());
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put32(central, e.isDir() ? 0x10 : 0);
        put32(central, offset);
        central.insert(central.end(), e.name.begin(), e.name.end());
    }
    uint32_t cdOff = (uint32_t)out.size();
    out.insert(out.end(), central.begin(), central.end());
    put32(out, 0x06054b50);
    put16(out, 0);
    put16(out, 0);
    put16(out, (uint16_t)entries.size());
    put16(out, (uint16_t)entries.size());
    put32(out, (uint32_t)central.size());
    put32(out, cdOff);
    put16(out, 0);

    std::string tmp = path + ".tmp";
    if (!fsutil::writeFile(tmp, out)) {
        err = "Couldn't write " + tmp;
        remove(tmp.c_str());
        return false;
    }
    // Check the new archive before replacing the old one.
    std::vector<ZipEntry> check;
    std::string cerr;
    if (!zipRead(tmp, check, cerr) || check.size() != entries.size()) {
        err = "The new zip failed its check: " + cerr;
        remove(tmp.c_str());
        return false;
    }
    for (size_t i = 0; i < check.size(); i++)
        if (check[i].name != entries[i].name || check[i].data != entries[i].data) {
            err = "The new zip failed its check.";
            remove(tmp.c_str());
            return false;
        }
    remove(path.c_str());
    if (rename(tmp.c_str(), path.c_str()) != 0) {
        err = "Couldn't replace " + path + ". The new zip is at " + tmp;
        return false;
    }
    return true;
}

bool zipFindSaveRoot(const std::vector<std::string>& names, std::string& prefix) {
    const std::string key = "G00/CMNDAT.BIN";
    for (auto& n : names) {
        if (n.size() < key.size()) continue;
        if (n.compare(n.size() - key.size(), key.size(), key) != 0) continue;
        std::string pre = n.substr(0, n.size() - key.size());
        if (!pre.empty() && pre.back() != '/') continue;
        for (auto& m : names)
            if (m.compare(0, pre.size() + 4, pre + "S00/") == 0) {
                prefix = pre;
                return true;
            }
    }
    return false;
}

static bool safeName(const std::string& n) {
    if (n.empty() || n[0] == '/' || n.find(':') != std::string::npos) return false;
    size_t s = 0;
    while (s <= n.size()) {
        size_t e = n.find('/', s);
        if (e == std::string::npos) e = n.size();
        std::string part = n.substr(s, e - s);
        if (part == "..") return false;
        s = e + 1;
    }
    return true;
}

static std::string parentOf(const std::string& p) {
    size_t s = p.find_last_of('/');
    return s == std::string::npos ? "" : p.substr(0, s);
}

bool zipExtractSave(const std::string& zipPath, const std::string& dir, std::string& root, std::string& err) {
    std::vector<ZipEntry> entries;
    if (!zipRead(zipPath, entries, err)) return false;
    std::vector<std::string> names;
    for (auto& e : entries) names.push_back(e.name);
    std::string prefix;
    if (!zipFindSaveRoot(names, prefix)) {
        err = "This zip doesn't contain a Pokopia save (G00/CMNDAT.BIN and S00/).";
        return false;
    }
    fsutil::removeTree(dir, false);
    if (!fsutil::mkdirs(dir)) {
        err = "Couldn't create " + dir;
        return false;
    }
    for (auto& e : entries) {
        if (!safeName(e.name)) {
            err = "The zip contains an unsafe path: " + e.name;
            return false;
        }
        std::string target = fsutil::join(dir, e.name);
        if (e.isDir()) {
            fsutil::mkdirs(target.substr(0, target.size() - 1));
            continue;
        }
        fsutil::mkdirs(parentOf(target));
        if (!fsutil::writeFile(target, e.data)) {
            err = "Couldn't unpack " + e.name;
            return false;
        }
    }
    root = prefix.empty() ? dir : fsutil::join(dir, prefix.substr(0, prefix.size() - 1));
    return true;
}

bool zipRepackSave(const std::string& zipPath, const std::string& dir, std::string& err) {
    std::vector<ZipEntry> original;
    if (!zipRead(zipPath, original, err)) return false;
    std::vector<ZipEntry> out;
    std::set<std::string> seen;
    for (auto& e : original) {
        ZipEntry n;
        n.name = e.name;
        n.modTime = e.modTime;
        n.modDate = e.modDate;
        seen.insert(e.name);
        if (e.isDir()) {
            out.push_back(n);
            continue;
        }
        std::string p = fsutil::join(dir, e.name);
        if (!fsutil::exists(p)) continue;  // file removed (e.g. by a restore)
        if (!fsutil::readFile(p, n.data)) {
            err = "Couldn't read " + p;
            return false;
        }
        out.push_back(std::move(n));
    }
    // Files that exist now but weren't in the original archive (e.g. restored from a backup).
    for (auto& rel : fsutil::listFiles(dir)) {
        if (seen.count(rel)) continue;
        ZipEntry n;
        n.name = rel;
        if (!fsutil::readFile(fsutil::join(dir, rel), n.data)) {
            err = "Couldn't read " + rel;
            return false;
        }
        if (!original.empty()) {
            n.modTime = original[0].modTime;
            n.modDate = original[0].modDate;
        }
        out.push_back(std::move(n));
    }
    return zipWrite(zipPath, out, err);
}

}  // namespace poko
