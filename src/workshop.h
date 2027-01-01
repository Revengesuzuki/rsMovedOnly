// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "git.h"
#include "run_process.h"
#include "stop.h"

namespace rsmo {

namespace fs = std::filesystem;

inline fs::path fromUtf8(const std::string& path) { return fs::path(std::u8string(path.begin(), path.end())); }

inline std::string toUtf8(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

// Variables that a hook of git gets. They would send the questions for the temporary repository to the one of the user, and its index
// would be written then.
inline void forgetRepository() {
    for (const char* name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY", "GIT_COMMON_DIR", "GIT_NAMESPACE", "GIT_PREFIX", "GIT_SHALLOW_FILE", "GIT_GRAFT_FILE",
                             "GIT_QUARANTINE_PATH", "GIT_CONFIG", "GIT_CEILING_DIRECTORIES", "GIT_EXTERNAL_DIFF", "GIT_DIFF_OPTS", "GIT_ATTR_SOURCE", "GIT_DEFAULT_HASH", "GIT_DEFAULT_REF_FORMAT",
                             "GIT_TEMPLATE_DIR"}) {
#ifdef _WIN32
        _putenv_s(name, "");
#else
        unsetenv(name);
#endif
    }
}

inline std::string firstLine(const std::string& text) { return text.substr(0, text.find_first_of("\r\n")); }

// One line that git prints about a repository, or nothing.
inline std::string ask(const std::string& repo, std::vector<std::string> args) {
    args.insert(args.begin(), {"git", "-C", repo});
    const ProcessResult r = runProcess(args, {}, true);
    return r.status == 0 ? firstLine(r.out) : std::string();
}

// "a b.cpp" as fast-import wants it.
inline std::string quoted(const std::string& path) {
    std::string out = "\"";
    for (const char c : path) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') out += '\\', out += c;
        else if (u < 32 || u > 126) out += '\\', out += static_cast<char>('0' + (u >> 6)), out += static_cast<char>('0' + ((u >> 3) & 7)), out += static_cast<char>('0' + (u & 7));
        else out += c;
    }
    return out + "\"";
}

struct Entry {
    std::string oldMode, newMode, oldId, newId;
};
using Entries = std::map<std::string, Entry>;  // the changed files

using Texts = std::map<std::string, std::optional<std::string>>;

inline const char* const kNoFile = "000000";

// What git diff-tree -z and git diff-index -z print.
inline Entries readEntries(const std::string& raw) {
    Entries all;
    for (size_t at = 0; at < raw.size();) {
        const size_t middle = raw.find('\0', at), end = middle == std::string::npos ? middle : raw.find('\0', middle + 1);
        if (end == std::string::npos) throw GitError("git gave an answer about the changed files that this tool does not understand");
        std::istringstream meta(raw.substr(at + 1, middle - at - 1));
        Entry entry;
        std::string status;
        meta >> entry.oldMode >> entry.newMode >> entry.oldId >> entry.newId >> status;
        if (status.starts_with("U")) throw GitError("there are files with conflicts, solve them first");
        all[raw.substr(middle + 1, end - middle - 1)] = std::move(entry);
        at = end + 1;
    }
    return all;
}

// Asks the file system, because C:/Code and c:/code are one folder on Windows, and on most Macs too. path need not be there yet.
inline bool isInside(const fs::path& path, const fs::path& folder) {
    if (folder.empty()) return false;
    for (fs::path up = path;; up = up.parent_path()) {
        std::error_code missing;
        if (up == folder || fs::equivalent(up, folder, missing)) return true;
        if (up == up.parent_path()) return false;
    }
}

// top: the folder of the files, empty for a bare repository. own: the .git folder.
inline void refuseInside(const fs::path& path, const std::string& top, const fs::path& own, const std::string& what) {
    for (const fs::path& no : {top.empty() ? fs::path() : fs::weakly_canonical(fromUtf8(top)), fs::weakly_canonical(own)})
        if (isInside(path, no)) throw GitError(what + " is inside of the repository, and nothing may be written there");
}

// A repository of its own in the folder for temporary files. It can borrow the objects of the user's one. Then no command may run in
// it that writes loose objects, so fast-import keeps its packs: when git finds that the borrowed ones have such an object already, it gives that one a new time.
class Workshop {
public:
    // stop removes it, also when it could not be finished.
    Workshop(CleanStop& stop, const std::string& objects, bool sha256) {
        std::random_device random;
        fs::path path = fs::temp_directory_path() / ("rsmovedonly-" + std::to_string(random()) + std::to_string(random()));
        stop.making(path, true, [&] {
            if (!fs::create_directory(path)) throw GitError("no temporary folder could be made");
        });
        fs::permissions(path, fs::perms::owner_all);
        name_ = toUtf8(path);
        // Not a bare one, because safe.bareRepository can forbid those. No file is ever checked out.
        std::vector<std::string> init = {"init", "-q", "--template="};
        if (sha256) init.push_back("--object-format=sha256");
        run(init);
        if (objects.empty()) return;
        std::ofstream borrowed(path / ".git" / "objects" / "info" / "alternates", std::ios::binary);
        borrowed << objects << "\n";
        borrowed.close();
        if (!borrowed) throw GitError("the temporary repository could not be written");
    }
    Workshop(const Workshop&) = delete;
    Workshop& operator=(const Workshop&) = delete;

    const std::string& name() const { return name_; }

    std::string run(std::vector<std::string> args, const std::string& input = {}) const {
        const std::string what = args[args[0] == "-c" ? 2 : 0];
        // Names that Windows or macOS cannot have are fine, because no file is ever written with them.
        args.insert(args.begin(), {"git", "-C", name_, "-c", "core.hooksPath=/dev/null", "-c", "gc.auto=0", "-c", "maintenance.auto=false", "-c", "fastimport.unpackLimit=1", "-c", "core.autocrlf=false", "-c", "core.safecrlf=false", "-c", "apply.whitespace=nowarn", "-c", "apply.ignoreWhitespace=no", "-c", "core.protectNTFS=false", "-c", "core.protectHFS=false"});
        ProcessResult r = runProcess(args, input);
        if (r.status != 0) throw GitError("git " + what + " failed in the temporary repository");
        return std::move(r.out);
    }

    // The commit between the two patches.
    std::string commit(const std::string& base, const Texts& middle, const Entries& entries, const std::vector<std::string>& withMove) const {
        std::string removed, written;
        const auto take = [&](const std::string& path) { removed += "D " + quoted(path) + "\n"; };
        for (const auto& [path, text] : middle) {
            const Entry& entry = entries.at(path);
            if (!text) {
                if (plainFile(entry.oldMode)) take(path);
                continue;
            }
            written += "M " + (plainFile(entry.oldMode) ? entry.oldMode : entry.newMode) + " inline " + quoted(path) + "\ndata " + std::to_string(text->size()) + "\n" + *text + "\n";
        }
        for (const std::string& path : withMove) {
            const Entry& entry = entries.at(path);
            if (entry.newMode == kNoFile) take(path);
            else written += "M " + entry.newMode + " " + entry.newId + " " + quoted(path) + "\n";
        }
        run({"fast-import", "--quiet", "--force"}, "commit refs/heads/middle\ncommitter rsmovedonly <rsmovedonly> 0 +0000\ndata 0\nfrom " + base + "\n" + removed + written + "\n");
        return firstLine(run({"rev-parse", "--verify", "refs/heads/middle^{commit}"}));
    }

    std::string patch(const std::string& from, const std::string& to) const {
        return run({"diff-tree", "-r", "-p", "--binary", "--full-index", "-M", "-U3", "--inter-hunk-context=0", "--no-color", "--no-ext-diff", "--no-textconv", "--ignore-submodules=none", "--submodule=short",
                    "--src-prefix=a/", "--dst-prefix=b/", from, to});
    }

    // The changed files between two commits.
    Entries entries(const std::string& from, const std::string& to) const { return readEntries(run({"diff-tree", "-r", "-z", "--no-renames", from, to})); }

    // Puts the old side of the changed files into the index of an empty workshop.
    void takeOldFiles(const Workshop& from, const Entries& entries) const {
        std::string ids;
        for (const auto& [path, entry] : entries)
            if (entry.oldMode != kNoFile && entry.oldMode != kModule) ids += entry.oldId + "\n";
        const std::string all = from.run({"cat-file", "--batch"}, ids);
        std::string input = "commit refs/heads/old\ncommitter rsmovedonly <rsmovedonly> 0 +0000\ndata 0\n";
        size_t at = 0;
        for (const auto& [path, entry] : entries) {
            if (entry.oldMode == kNoFile) continue;
            input += "M " + entry.oldMode + " " + (entry.oldMode == kModule ? entry.oldId : "inline") + " " + quoted(path) + "\n";
            if (entry.oldMode == kModule) continue;
            const size_t end = all.find('\n', at);  // ID blob SIZE
            std::istringstream header(end == std::string::npos ? std::string() : all.substr(at, end - at));
            std::string id, type;
            size_t size = 0;
            if (!(header >> id >> type >> size) || type != "blob" || end + 1 + size > all.size()) throw GitError("git has no content for " + entry.oldId);
            input += "data " + std::to_string(size) + "\n";
            input.append(all, end + 1, size);
            input += "\n";
            at = end + 1 + size + 1;
        }
        run({"fast-import", "--quiet"}, input + "\n");
        run({"read-tree", "refs/heads/old"});
    }

    // Applies a patch like a user would. Path -> mode and id.
    std::map<std::string, std::string> apply(const std::string& patch) const {
        run({"apply", "--cached", "--whitespace=nowarn", "-"}, patch);
        const std::string raw = run({"ls-files", "-s", "-z"});  // MODE ID 0<tab>PATH
        std::map<std::string, std::string> files;
        for (size_t at = 0; at < raw.size();) {
            const size_t end = std::min(raw.find('\0', at), raw.size()), tab = raw.find('\t', at);
            if (tab < end && tab >= at + 2) files[raw.substr(tab + 1, end - tab - 1)] = raw.substr(at, tab - 2 - at);
            at = end + 1;
        }
        return files;
    }

    static bool plainFile(const std::string& mode) { return mode.starts_with("100"); }

private:
    static constexpr const char* kModule = "160000";
    std::string name_;
};

}  // namespace rsmo
