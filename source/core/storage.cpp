#include "storage.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <memory>

namespace poko {

namespace fsutil {

std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (a.back() == '/') return a + b;
    return a + "/" + b;
}

bool exists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

bool isDir(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool mkdirs(const std::string& path) {
    if (path.empty()) return false;
    std::string cur;
    size_t i = 0;
    // Keep device prefixes like "sdmc:/" intact.
    size_t colon = path.find(":/");
    if (colon != std::string::npos) {
        cur = path.substr(0, colon + 2);
        i = colon + 2;
    } else if (path[0] == '/') {
        cur = "/";
        i = 1;
    }
    while (i <= path.size()) {
        size_t next = path.find('/', i);
        if (next == std::string::npos) next = path.size();
        std::string part = path.substr(i, next - i);
        if (!part.empty()) {
            cur += part;
            if (!isDir(cur) && mkdir(cur.c_str(), 0777) != 0 && errno != EEXIST) return false;
            cur += "/";
        }
        i = next + 1;
    }
    return isDir(path);
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return false;
    }
    out.resize((size_t)n);
    size_t got = n ? fread(out.data(), 1, out.size(), f) : 0;
    fclose(f);
    return got == out.size();
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& data) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    size_t put = data.empty() ? 0 : fwrite(data.data(), 1, data.size(), f);
    bool ok = put == data.size();
    if (fflush(f) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    return ok;
}

static void walk(const std::string& root, const std::string& rel, std::vector<std::string>& out) {
    DIR* d = opendir(join(root, rel).c_str());
    if (!d) return;
    while (struct dirent* e = readdir(d)) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        std::string r = rel.empty() ? name : rel + "/" + name;
        if (isDir(join(root, r)))
            walk(root, r, out);
        else
            out.push_back(r);
    }
    closedir(d);
}

std::vector<std::string> listFiles(const std::string& root) {
    std::vector<std::string> out;
    walk(root, "", out);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> listDirs(const std::string& root) {
    std::vector<std::string> out;
    DIR* d = opendir(root.c_str());
    if (!d) return out;
    while (struct dirent* e = readdir(d)) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        if (isDir(join(root, name))) out.push_back(name);
    }
    closedir(d);
    std::sort(out.begin(), out.end());
    return out;
}

uint64_t treeSize(const std::string& root) {
    uint64_t total = 0;
    for (auto& f : listFiles(root)) {
        struct stat st;
        if (stat(join(root, f).c_str(), &st) == 0) total += (uint64_t)st.st_size;
    }
    return total;
}

static bool removeRec(const std::string& path) {
    if (!isDir(path)) return remove(path.c_str()) == 0;
    DIR* d = opendir(path.c_str());
    if (!d) return false;
    std::vector<std::string> names;
    while (struct dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
    }
    closedir(d);
    bool ok = true;
    for (auto& n : names) ok = removeRec(join(path, n)) && ok;
    return rmdir(path.c_str()) == 0 && ok;
}

bool removeTree(const std::string& root, bool keepRoot) {
    if (!keepRoot) return removeRec(root);
    DIR* d = opendir(root.c_str());
    if (!d) return false;
    std::vector<std::string> names;
    while (struct dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
    }
    closedir(d);
    bool ok = true;
    for (auto& n : names) ok = removeRec(join(root, n)) && ok;
    return ok;
}

}  // namespace fsutil

static bool copyFile(const std::string& from, const std::string& to) {
    FILE* in = fopen(from.c_str(), "rb");
    if (!in) return false;
    FILE* out = fopen(to.c_str(), "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    std::vector<uint8_t> buf(512 * 1024);
    bool ok = true;
    for (;;) {
        size_t n = fread(buf.data(), 1, buf.size(), in);
        if (n == 0) {
            if (ferror(in)) ok = false;
            break;
        }
        if (fwrite(buf.data(), 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

static std::string parentDir(const std::string& p) {
    size_t s = p.find_last_of('/');
    return s == std::string::npos ? "" : p.substr(0, s);
}

bool looksLikePokopiaSave(const std::string& root) {
    return fsutil::exists(fsutil::join(root, "G00/CMNDAT.BIN")) && fsutil::isDir(fsutil::join(root, "S00"));
}

SaveSession SaveSession::open(const std::string& root) {
    if (!looksLikePokopiaSave(root)) throw SaveError("This doesn't look like a Pokopia save (needs G00/CMNDAT.BIN and S00).");
    std::vector<uint8_t> data;
    if (!fsutil::readFile(fsutil::join(root, "G00/CMNDAT.BIN"), data)) throw SaveError("Couldn't read G00/CMNDAT.BIN.");
    SaveSession s;
    s.root_ = root;
    s.files_ = fsutil::listFiles(root);
    s.common_.reset(new SaveFile(SaveFile::read(data)));
    return s;
}

bool SaveSession::backupTo(const std::string& dest, std::string& err, const ProgressFn& progress) const {
    if (!fsutil::mkdirs(dest)) {
        err = "Couldn't create backup folder " + dest;
        return false;
    }
    int i = 0;
    for (auto& rel : files_) {
        if (progress) progress(rel, i, (int)files_.size());
        std::string to = fsutil::join(dest, rel);
        fsutil::mkdirs(parentDir(to));
        if (!copyFile(fsutil::join(root_, rel), to)) {
            err = "Backup failed while copying " + rel;
            return false;
        }
        i++;
    }
    // Check the backup matches the save byte-for-byte in size.
    if (fsutil::listFiles(dest).size() != files_.size()) {
        err = "Backup is incomplete.";
        return false;
    }
    if (progress) progress("", i, (int)files_.size());
    return true;
}

void SaveSession::writeBack(const CommitFn& commit) {
    if (!common_->isEdited()) return;
    std::vector<uint8_t> out = common_->write();
    // Verify before touching the console save.
    SaveFile check = SaveFile::read(out);
    if (check.data() != common_->data()) throw SaveError("The edited save could not be verified. Nothing was written.");

    std::string path = fsutil::join(root_, "G00/CMNDAT.BIN");
    if (!fsutil::writeFile(path, out)) throw SaveError("Writing G00/CMNDAT.BIN failed.");
    if (commit && !commit()) throw SaveError("Committing the save failed.");

    // Read back from storage and compare.
    std::vector<uint8_t> back;
    if (!fsutil::readFile(path, back) || back != out) throw SaveError("Read-back check failed. Restore a backup.");
    common_.reset(new SaveFile(SaveFile::read(back)));
}

bool restoreBackup(const std::string& backupDir, const std::string& root, const CommitFn& commit, std::string& err,
                   const ProgressFn& progress) {
    if (!looksLikePokopiaSave(backupDir)) {
        err = "That backup doesn't contain a Pokopia save.";
        return false;
    }
    // Validate the backup's common file before wiping anything.
    std::vector<uint8_t> common;
    if (!fsutil::readFile(fsutil::join(backupDir, "G00/CMNDAT.BIN"), common)) {
        err = "Couldn't read the backup.";
        return false;
    }
    try {
        (void)SaveFile::read(common);
    } catch (const SaveError& e) {
        err = std::string("Backup is not usable: ") + e.what();
        return false;
    }
    auto files = fsutil::listFiles(backupDir);
    if (!fsutil::removeTree(root, true)) {
        err = "Couldn't clear the current save.";
        return false;
    }
    if (commit && !commit()) {
        err = "Commit failed while clearing the save.";
        return false;
    }
    int i = 0;
    for (auto& rel : files) {
        if (progress) progress(rel, i, (int)files.size());
        std::string to = fsutil::join(root, rel);
        fsutil::mkdirs(parentDir(to));
        if (!copyFile(fsutil::join(backupDir, rel), to)) {
            err = "Restore failed while copying " + rel + ". Try again; the backup is untouched.";
            return false;
        }
        if (commit && !commit()) {
            err = "Commit failed after " + rel;
            return false;
        }
        i++;
    }
    if (progress) progress("", i, (int)files.size());
    return true;
}

}  // namespace poko
