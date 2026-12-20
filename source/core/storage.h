// File-tree helpers shared by Switch (fsdev mounts) and host builds.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "save.h"

namespace poko {

namespace fsutil {
bool exists(const std::string& path);
bool isDir(const std::string& path);
bool mkdirs(const std::string& path);
bool readFile(const std::string& path, std::vector<uint8_t>& out);
bool writeFile(const std::string& path, const std::vector<uint8_t>& data);
// Relative paths ("G00/CMNDAT.BIN") of all regular files under root, sorted.
std::vector<std::string> listFiles(const std::string& root);
std::vector<std::string> listDirs(const std::string& root);  // immediate sub-directories (names)
uint64_t treeSize(const std::string& root);
bool removeTree(const std::string& root, bool keepRoot);
std::string join(const std::string& a, const std::string& b);
}  // namespace fsutil

// Commit hook: called after each file written into a journaled save (no-op elsewhere).
using CommitFn = std::function<bool()>;
using ProgressFn = std::function<void(const std::string& what, int done, int total)>;

// True when `root` holds a Pokopia save (G00/CMNDAT.BIN + S00/).
bool looksLikePokopiaSave(const std::string& root);

class SaveSession {
   public:
    // Loads G00/CMNDAT.BIN from `root` (e.g. "save:/" or "sdmc:/JKSV/Pokopia/backup1/").
    static SaveSession open(const std::string& root);  // throws SaveError

    SaveFile& common() { return *common_; }
    const std::string& root() const { return root_; }
    const std::vector<std::string>& files() const { return files_; }
    bool isEdited() const { return common_->isEdited(); }

    // Copy every file of the save to `dest` (created). Returns false + message on failure.
    bool backupTo(const std::string& dest, std::string& err, const ProgressFn& progress = nullptr) const;
    // Write edited CMNDAT back into root, then re-read and verify it. Throws SaveError.
    void writeBack(const CommitFn& commit);

   private:
    std::string root_;
    std::vector<std::string> files_;
    std::unique_ptr<SaveFile> common_;
};

// Replace the contents of `root` with the files in `backupDir`.
bool restoreBackup(const std::string& backupDir, const std::string& root, const CommitFn& commit, std::string& err,
                   const ProgressFn& progress = nullptr);

}  // namespace poko
