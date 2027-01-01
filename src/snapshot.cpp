// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "snapshot.h"

#include <set>
#include <sstream>
#include <utility>

#include "build.h"
#include "reach.h"
#include "workshop.h"

namespace rsmo {

namespace {

// git may bring its index up to date when somebody asks, and would run core.fsmonitor for it.
std::string look(const std::string& repo, const std::vector<std::string>& noFilters, std::vector<std::string> args) {
    const std::string what = args[0];
    std::vector<std::string> start = {"git", "--no-optional-locks", "-C", repo, "-c", "core.fsmonitor=false", "-c", "core.hooksPath=/dev/null"};
    start.insert(start.end(), noFilters.begin(), noFilters.end());
    args.insert(args.begin(), start.begin(), start.end());
    ProcessResult r = runProcess(args);
    if (r.status != 0) throw GitError("git " + what + " failed");
    return std::move(r.out);
}

// When git is not sure whether a file is another one, it reads it through filter.NAME.clean, and that is a program that the settings name.
std::vector<std::string> withoutFilters(const std::string& repo) {
    const std::string all = runProcess({"git", "-C", repo, "config", "-z", "--name-only", "--get-regexp", "^filter\\..*\\.(clean|process|required)$"}, {}, true).out;
    std::vector<std::string> settings;
    for (size_t at = 0; at < all.size();) {
        const size_t end = std::min(all.find('\0', at), all.size());
        const std::string name = all.substr(at, end - at);
        if (name.find('=') != std::string::npos) throw GitError("the setting " + name + " has a name that cannot be switched off for this question");
        settings.insert(settings.end(), {"-c", name + (name.ends_with("required") ? "=false" : "=")});
        at = end + 1;
    }
    return settings;
}

// Behind what out has already, because a file can be big.
void addBytes(const fs::path& path, std::string& out) {
    std::ifstream file(path, std::ios::binary);
    std::error_code unknown;
    if (const auto size = fs::file_size(path, unknown); file && !unknown) out.reserve(out.size() + static_cast<size_t>(size) + 2);
    char buffer[65536];
    while (file.read(buffer, sizeof buffer) || file.gcount() > 0) out.append(buffer, static_cast<size_t>(file.gcount()));
    if (!file.eof()) throw GitError(toUtf8(path) + " could not be read");
}

std::string bytesOf(const fs::path& path) {
    std::string text;
    addBytes(path, text);
    return text;
}

// The files that have a carriage return at the end of each line here, and lose it when git takes them.
std::set<std::string> withWindowsLines(const std::string& repo, const std::string& top, const std::vector<std::string>& noFilters) {
    const std::string setting = ask(repo, {"config", "--get", "core.autocrlf"});
    const bool automatic = setting == "input" || ask(repo, {"config", "--bool", "--get", "core.autocrlf"}) == "true";
    const std::string all = look(top, noFilters, {"ls-files", "--eol", "-z", "--cached", "--others", "--exclude-standard"});
    std::set<std::string> found;
    for (size_t at = 0; at < all.size();) {  // i/lf w/crlf attr/text=auto eol=lf<tab>PATH
        const size_t end = std::min(all.find('\0', at), all.size()), tab = all.find('\t', at);
        if (tab < end) {
            std::istringstream words(all.substr(at, tab - at));
            std::string known, here, attribute;
            words >> known >> here >> attribute;
            const bool guess = attribute == "attr/text=auto" || (attribute == "attr/" && automatic);
            const bool text = attribute == "attr/text" || attribute.starts_with("attr/eol=") || (guess && known != "i/crlf" && known != "i/mixed");
            if (text && (here == "w/crlf" || here == "w/mixed")) found.insert(all.substr(tab + 1, end - tab - 1));
        }
        at = end + 1;
    }
    return found;
}

std::string withoutReturns(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] != '\r' || i + 1 == text.size() || text[i + 1] != '\n') out += text[i];
    return out;
}

// All files of a folder with their paths in it. Links are not followed.
void collect(const fs::path& folder, const std::string& prefix, std::vector<std::pair<std::string, fs::path>>& files) {
    for (const fs::directory_entry& entry : fs::directory_iterator(folder)) {
        const std::string name = toUtf8(entry.path().filename());
        if (name.size() == 4 && name[0] == '.' && (name[1] | 32) == 'g' && (name[2] | 32) == 'i' && (name[3] | 32) == 't') continue;  // the repository of a checkout, no part of the code
        const fs::file_status about = fs::symlink_status(entry.path());
        if (fs::is_directory(about)) collect(entry.path(), prefix + name + "/", files);
        else if (fs::is_regular_file(about) || fs::is_symlink(about)) files.push_back({prefix + name, entry.path()});
    }
}

// Not all in one go, because two folders can be bigger than the memory.
std::string takeFolder(const Workshop& shop, const fs::path& folder, const std::string& branch) {
    constexpr size_t kMost = 64 << 20;
    std::vector<std::pair<std::string, fs::path>> files;
    collect(folder, {}, files);
    const std::string start = "commit refs/heads/" + branch + "\ncommitter rsmovedonly <rsmovedonly> 0 +0000\ndata 0\n";
    std::string input = start, text;
    const auto send = [&] {
        input += "\n";
        shop.run({"-c", "core.compression=1", "fast-import", "--quiet", "--depth=0"}, input);
    };
    for (const auto& [path, file] : files) {
        const bool link = fs::is_symlink(fs::symlink_status(file));
        text.clear();
        if (link) text = toUtf8(fs::read_symlink(file));
        else addBytes(file, text);
        if (text.size() > 1 << 20) input.reserve(input.size() + text.size() + 2 * path.size() + 100);
        input += std::string("M ") + (link ? "120000" : "100644") + " inline " + quoted(path) + "\ndata " + std::to_string(text.size()) + "\n";
        input += text;
        input += "\n";
        if (input.size() < kMost) continue;
        send();
        input = start + "from refs/heads/" + branch + "^0\n";
    }
    send();
    return firstLine(shop.run({"rev-parse", "--verify", "refs/heads/" + branch + "^{commit}"}));
}

}  // namespace

int withFolders(const std::string& before, const std::string& after, const UseChange& use) {
    needGit();
    for (const std::string& name : {before, after})
        if (!fs::is_directory(fromUtf8(name))) throw GitError(name + " is not a folder");
    const fs::path a = fs::canonical(fromUtf8(before)), b = fs::canonical(fromUtf8(after));
    if (isInside(a, b) || isInside(b, a)) throw GitError("one of the two folders is the other one or is inside of it");
    const fs::path temporary = fs::canonical(fs::temp_directory_path());
    if (isInside(temporary, a) || isInside(temporary, b)) throw GitError("the folder for temporary files is inside of a folder to compare, and nothing may be written there");

    forgetRepository();
    CleanStop stop;
    const Workshop shop(stop, {}, false);
    const std::string from = takeFolder(shop, a, "old"), to = takeFolder(shop, b, "new");
    Change change = readChange(shop.name(), from, to, true);
    change.baseName = before;
    change.headName = after;
    return use(stop, shop, change);
}

int withSnapshot(const std::string& repo, const std::string& base, Now now, bool direct, const UseChange& use) {
    needRepository(repo);
    if (isPartial(repo)) throw GitError("this needs all files, and the repository is a partial clone (git clone --filter)");
    const std::string head = ask(repo, {"rev-parse", "--verify", "--quiet", "HEAD^{commit}"});
    if (head.empty()) throw GitError("there is no commit yet to compare with");
    // Asked here and not in the temporary repository, because that one does not know where a shallow clone ends.
    const Change known = readChange(repo, base, "HEAD", direct);
    const std::string top = ask(repo, {"rev-parse", "--show-toplevel"}), objects = ask(repo, {"rev-parse", "--git-path", "objects"}), own = ask(repo, {"rev-parse", "--git-common-dir"});
    if (now == Now::Worktree && top.empty()) throw GitError("a bare repository has no files to look at");
    const fs::path here = fs::absolute(fromUtf8(repo));
    const std::string borrowed = toUtf8(fs::canonical(here / fromUtf8(objects)));
    if (borrowed.find('\n') != std::string::npos) throw GitError("a repository in a folder with a line break in its name does not work here");
    refuseInside(fs::canonical(fs::temp_directory_path()), top, here / fromUtf8(own), "the folder for temporary files");

    std::vector<std::string> question = {"diff-index", "-z", "--raw", "--no-abbrev", "--no-renames", "--ignore-submodules=dirty", head, "--"};
    if (now == Now::Staged) question.insert(question.begin() + 1, "--cached");
    const std::vector<std::string> noFilters = withoutFilters(repo);
    Entries entries = readEntries(look(repo, noFilters, question));
    Texts texts;
    std::vector<std::string> stored;  // git has their content
    std::set<std::string> windows;
    if (now == Now::Worktree) {
        const std::string fresh = look(top, noFilters, {"ls-files", "-z", "--others", "--exclude-standard"});
        for (size_t at = 0; at < fresh.size();) {
            const size_t end = std::min(fresh.find('\0', at), fresh.size());
            const std::string path = fresh.substr(at, end - at);
            if (isSourcePath(path) || isBuildFile(path) || !templateOf(path).empty()) entries[path] = {kNoFile, "100644", {}, {}};
            at = end + 1;
        }
        if (!entries.empty()) windows = withWindowsLines(repo, top, noFilters);
    }
    for (auto& [path, entry] : entries) {
        if (entry.newMode == kNoFile || now == Now::Staged) {
            stored.push_back(path);
            continue;
        }
        if (entry.newMode == "160000") continue;  // the commit of a submodule is its own business
        const fs::path file = fromUtf8(top) / fromUtf8(path);
        const fs::file_status about = fs::symlink_status(file);
        if (fs::is_symlink(about)) {
            entry.oldMode = entry.newMode = "120000";
            texts[path] = toUtf8(fs::read_symlink(file));
        } else if (fs::is_regular_file(about)) {
            if (!entry.newMode.starts_with("100")) entry.newMode = "100644";
            entry.oldMode = entry.newMode;  // commit takes the old one when there is one
            texts[path] = windows.count(path) ? withoutReturns(bytesOf(file)) : bytesOf(file);
        }
    }

    forgetRepository();
    CleanStop stop;
    const Workshop shop(stop, borrowed, head.size() == 64);
    const std::string made = shop.commit(head, texts, entries, stored);
    Change change = readChange(shop.name(), known.base, made, true);
    change.commonAncestors = known.commonAncestors;
    change.headName = now == Now::Staged ? "what is staged" : "the files as they are";
    return use(stop, shop, change);
}

}  // namespace rsmo
