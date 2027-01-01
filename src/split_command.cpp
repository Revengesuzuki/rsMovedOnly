// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _WIN32
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "split_command.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <system_error>

#include "run_process.h"
#include "split.h"
#include "stop.h"

namespace rsmo {

namespace {

namespace fs = std::filesystem;

constexpr int kWritten = 0, kNotSplit = 1, kFailed = 2;
constexpr int kMostRounds = 24;
const char* const kFirst = "1-move.patch";
const char* const kSecond = "2-rest.patch";

const char* const kUsage =
    "usage: rsmovedonly split [options] -o DIR BASE [HEAD]\n"
    "\n"
    "Writes the change from BASE to HEAD (default: HEAD) as two patches for git apply:\n"
    "\n"
    "  1-move.patch  code that only goes to another file\n"
    "  2-rest.patch  everything else\n"
    "\n"
    "Both together are the whole change. The repository is only read. When rsmovedonly\n"
    "does not say YES to the state between the two patches, none is written.\n"
    "\n"
    "  -o DIR            where the patches go, a folder outside of the repository\n"
    "  -C DIR            the git repository, default: the current directory\n"
    "  --direct          compare BASE and HEAD themselves, not their common ancestor\n"
    "  --with-move PATH  put a changed file that is not C or C++ into the first patch,\n"
    "                    a CMakeLists.txt for example. Nobody checks what is in it\n"
    "  --all             print every finding, default: the first 20 of each list\n"
    "\n"
    "exit code: 0 both patches are written, 1 the change cannot be split, 2 cannot tell or an error\n";

fs::path fromUtf8(const std::string& path) { return fs::path(std::u8string(path.begin(), path.end())); }

std::string toUtf8(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

// Variables that a hook of git gets. They would send the questions for the temporary repository to the one of the user, and its index
// would be written then.
void forgetRepository() {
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

std::string firstLine(const std::string& text) { return text.substr(0, text.find_first_of("\r\n")); }

// One line that git prints about a repository, or nothing.
std::string ask(const std::string& repo, std::vector<std::string> args) {
    args.insert(args.begin(), {"git", "-C", repo});
    const ProcessResult r = runProcess(args, {}, true);
    return r.status == 0 ? firstLine(r.out) : std::string();
}

// "a b.cpp" as fast-import wants it.
std::string quoted(const std::string& path) {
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

using Middle = std::map<std::string, std::optional<std::string>>;

const char* const kNoFile = "000000";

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
        const std::string what = args[0];
        // Names that Windows or macOS cannot have are fine, because no file is ever written with them.
        args.insert(args.begin(), {"git", "-C", name_, "-c", "core.hooksPath=/dev/null", "-c", "gc.auto=0", "-c", "maintenance.auto=false", "-c", "fastimport.unpackLimit=1", "-c", "core.autocrlf=false", "-c", "core.safecrlf=false", "-c", "apply.whitespace=nowarn", "-c", "apply.ignoreWhitespace=no", "-c", "core.protectNTFS=false", "-c", "core.protectHFS=false"});
        ProcessResult r = runProcess(args, input);
        if (r.status != 0) throw GitError("git " + what + " failed in the temporary repository");
        return std::move(r.out);
    }

    // The commit between the two patches.
    std::string commit(const std::string& base, const Middle& middle, const Entries& entries, const std::vector<std::string>& withMove) const {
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
    Entries entries(const std::string& from, const std::string& to) const {
        const std::string raw = run({"diff-tree", "-r", "-z", "--no-renames", from, to});
        Entries all;
        for (size_t at = 0; at < raw.size();) {
            const size_t middle = raw.find('\0', at), end = middle == std::string::npos ? middle : raw.find('\0', middle + 1);
            if (end == std::string::npos) throw GitError("git diff-tree gave an answer this tool does not understand");
            std::istringstream meta(raw.substr(at + 1, middle - at - 1));
            Entry entry;
            meta >> entry.oldMode >> entry.newMode >> entry.oldId >> entry.newId;
            all[raw.substr(middle + 1, end - middle - 1)] = std::move(entry);
            at = end + 1;
        }
        return all;
    }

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

// Asks the file system, because C:/Code and c:/code are one folder on Windows, and on most Macs too. path need not be there yet.
bool isInside(const fs::path& path, const fs::path& folder) {
    if (folder.empty()) return false;
    for (fs::path up = path;; up = up.parent_path()) {
        std::error_code missing;
        if (up == folder || fs::equivalent(up, folder, missing)) return true;
        if (up == up.parent_path()) return false;
    }
}

// "wx" opens only a file that is not there yet, and follows no link.
void writeNew(CleanStop& stop, const fs::path& path, const std::string& text) {
    std::FILE* file = nullptr;
    stop.making(path, false, [&] {
#ifdef _WIN32
        file = _wfopen(path.c_str(), L"wbx");
#else
        file = std::fopen(path.c_str(), "wbx");
#endif
        if (!file) throw GitError(toUtf8(path) + " could not be made");
    });
    const bool written = std::fwrite(text.data(), 1, text.size(), file) == text.size();
    if (std::fclose(file) != 0 || !written) throw GitError(toUtf8(path) + " could not be written");
}

// a  and  a/b  cannot both be there, and the middle can need the old one with the new other one.
bool fitsTogether(const Middle& middle, const Entries& entries, const std::set<std::string>& withMove) {
    std::set<std::string> there;
    for (const auto& [path, entry] : entries) {
        const auto it = middle.find(path);
        const bool exists = it != middle.end() ? it->second.has_value() : (withMove.count(path) ? entry.newMode : entry.oldMode) != kNoFile;
        if (exists) there.insert(path);
    }
    return std::none_of(there.begin(), there.end(), [&](const std::string& path) {
        for (size_t slash = path.find('/'); slash != std::string::npos; slash = path.find('/', slash + 1))
            if (there.count(path.substr(0, slash))) return true;
        return false;
    });
}

}  // namespace

int splitCommand(const std::vector<std::string>& args, const SplitTools& tools) {
    std::string repo = ".", folder;
    std::vector<std::string> names, withMove;
    bool direct = false, all = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return kWritten;
        }
        if (a == "--direct") {
            direct = true;
        } else if (a == "--all") {
            all = true;
        } else if (a == "-C" && i + 1 < args.size()) {
            repo = args[++i];
        } else if (a == "-o" && i + 1 < args.size()) {
            folder = args[++i];
        } else if (a == "--with-move" && i + 1 < args.size()) {
            withMove.push_back(args[++i]);
        } else if (!a.empty() && a[0] == '-') {
            std::cerr << "unknown option " << tools.plain(a) << "\n\n" << kUsage;
            return kFailed;
        } else {
            names.push_back(a);
        }
    }
    if (names.empty() || names.size() > 2 || folder.empty()) {
        std::cerr << kUsage;
        return kFailed;
    }

    if (isPartial(repo)) throw GitError("split needs all files, and this is a partial clone (git clone --filter)");
    const Change asked = readChange(repo, names[0], names.size() > 1 ? names[1] : "HEAD", direct);
    const std::string objects = ask(repo, {"rev-parse", "--git-path", "objects"});
    const std::string top = ask(repo, {"rev-parse", "--show-toplevel"}), own = ask(repo, {"rev-parse", "--git-common-dir"});
    if (objects.empty() || own.empty()) throw GitError("git does not say where the repository has its objects");
    const fs::path here = fs::absolute(fromUtf8(repo));
    const std::string borrowed = toUtf8(fs::canonical(here / fromUtf8(objects)));
    if (borrowed.find('\n') != std::string::npos) throw GitError("a repository in a folder with a line break in its name cannot be split");

    const fs::path target = fs::weakly_canonical(fs::absolute(fromUtf8(folder)));
    const fs::path temporary = fs::canonical(fs::temp_directory_path());
    for (const fs::path& no : {top.empty() ? fs::path() : fs::weakly_canonical(fromUtf8(top)), fs::weakly_canonical(here / fromUtf8(own))}) {
        if (isInside(target, no)) throw GitError("the folder for the patches is inside of the repository, and split does not write there");
        if (isInside(temporary, no)) throw GitError("the folder for temporary files is inside of the repository, and split does not write there");
    }
    for (const char* name : {kFirst, kSecond})
        if (fs::exists(fs::symlink_status(target / name))) throw GitError(toUtf8(target / name) + " is already there");

    forgetRepository();
    CleanStop stop;
    const Workshop shop(stop, borrowed, asked.base.size() == 64);
    const Entries entries = shop.entries(asked.base, asked.head);
    for (const std::string& path : withMove)
        if (std::find(asked.others.begin(), asked.others.end(), path) == asked.others.end()) throw GitError("--with-move " + path + ": no changed file with this path, or it is C or C++");
    const std::set<std::string> alsoMoved(withMove.begin(), withMove.end());

    const std::string range = asked.base.substr(0, 12) + " -> " + asked.head.substr(0, 12);
    const auto notSplit = [&](const std::string& why) {
        std::cout << "NOT SPLIT  " << range << "\n" << why << " No patch was written.\n";
        return kNotSplit;
    };
    if (asked.sources.empty()) return notSplit("No C or C++ file changed.");
    const Report whole = tools.answer(shop.name(), asked);
    if (whole.verdict == Verdict::Yes && asked.others.empty()) return notSplit("This change already only moves code.");

    MoveSplit split(asked.sources, whole);
    std::string middle;
    Report answer;
    for (int round = 0;; ++round) {
        if (!split.moves() && round == 0 && !whole.unreadable.empty()) {
            notSplit("Some files could not be read as C or C++, and no code of the others goes to another file.");
            tools.print("Could not read", whole.unreadable, all);
            return kFailed;
        }
        if (!split.moves()) return notSplit(round == 0 ? "No code goes to another file." : "No move could be separated from the other changes.");
        Middle files = split.middle();
        if (round == 0 && whole.verdict == Verdict::Yes)  // only files in other languages keep this change from being a move
            for (const ChangedFile& f : asked.sources) files[f.path] = f.hasNew ? std::optional(f.newText) : std::nullopt;
        if (!fitsTogether(files, entries, alsoMoved)) return notSplit("A file has the name that a folder had before.");
        middle = shop.commit(asked.base, files, entries, {alsoMoved.begin(), alsoMoved.end()});
        const Change first = readChange(shop.name(), asked.base, middle, true);
        if (first.sources.empty()) return notSplit("No move could be separated from the other changes.");
        answer = tools.answer(shop.name(), first);
        if (answer.verdict == Verdict::Yes && answer.moved == 0) return notSplit("No move could be separated from the other changes.");
        if (answer.verdict == Verdict::Yes) break;
        if (round + 1 == kMostRounds || !split.repair(answer)) {
            const int code = notSplit("The move could not be separated from the other changes.");
            tools.print("What was left in the last try", answer.differences, all);
            tools.print("Could not read", answer.unreadable, all);
            return code;
        }
    }

    const std::string first = shop.patch(asked.base, middle), second = shop.patch(middle, asked.head);
    if (second.empty()) return notSplit("This change already only moves code.");
    std::map<std::string, std::string> wanted, wantedLast;
    for (const auto& [path, entry] : entries) {
        if (entry.oldMode != kNoFile) wanted[path] = entry.oldMode + " " + entry.oldId;
        if (entry.newMode != kNoFile) wantedLast[path] = entry.newMode + " " + entry.newId;
    }
    for (const auto& [path, entry] : shop.entries(asked.base, middle)) {
        if (entry.newMode == kNoFile) wanted.erase(path);
        else wanted[path] = entry.newMode + " " + entry.newId;
    }
    const Workshop trial(stop, {}, asked.base.size() == 64);
    trial.takeOldFiles(shop, entries);
    const bool worked = trial.apply(first) == wanted && trial.apply(second) == wantedLast;
    if (!worked) throw GitError("the two patches do not give the change again, so they were not written");

    stop.removeAll();  // the temporary repositories
    if (!fs::is_directory(target)) stop.making(target, false, [&] { fs::create_directory(target); });
    writeNew(stop, target / kFirst, first);
    writeNew(stop, target / kSecond, second);

    std::cout << "SPLIT  " << range << "\n"
              << kFirst << "  only moves code: " << answer.moved << " of " << answer.pieces << (answer.pieces == 1 ? " piece" : " pieces") << " went to another file. The answer for it is YES.\n"
              << kSecond << "  has the rest.\n"
              << "Applied one after the other they give the same files as " << asked.head.substr(0, 12) << ". The state between them was not built.\n";
    tools.print("Look at these yourself, in the first patch", answer.notes, all);
    tools.print("Accepted as part of the move", answer.adjusted, all);
    if (answer.comments > 0) std::cout << "\nComments differ in " << answer.comments << (answer.comments == 1 ? " place" : " places") << " of the first patch.\n";
    const auto list = [&](const std::string& heading, const std::vector<std::string>& paths) {
        if (paths.empty()) return;
        std::cout << "\n" << heading << " (" << paths.size() << ")\n";
        const size_t limit = all ? paths.size() : 20;
        for (size_t i = 0; i < paths.size() && i < limit; ++i) std::cout << "  " << tools.plain(paths[i]) << "\n";
        if (paths.size() > limit) std::cout << "  " << paths.size() - limit << " more, see --all\n";
    };
    std::vector<std::string> rest;
    std::copy_if(asked.others.begin(), asked.others.end(), std::back_inserter(rest), [&](const std::string& path) { return !alsoMoved.count(path); });
    list("In the first patch because you asked for it, not checked", {alsoMoved.begin(), alsoMoved.end()});
    list("Not C or C++, so in the second patch", rest);
    if (asked.commonAncestors > 1) std::cout << "\nThese two have " << asked.commonAncestors << " common ancestors. The patches start at the first, " << asked.base.substr(0, 12) << ".\n";
    std::cout.flush();
    if (!std::cout) throw GitError("the report could not be written, so there are no patches");
    stop.keepAll();
    return kWritten;
}

}  // namespace rsmo
