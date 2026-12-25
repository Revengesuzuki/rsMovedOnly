// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "git.h"

#include <algorithm>
#include <map>
#include <sstream>
#include <unordered_set>

#include "run_process.h"

namespace rsmo {

namespace {

std::string git(const std::string& repo, std::vector<std::string> args, const std::string& input = {}) {
    args.insert(args.begin(), {"git", "-C", repo});
    ProcessResult r = runProcess(args, input);
    if (r.status == -1) throw GitError("git could not be started");
    if (r.status != 0) throw GitError("git " + args[3] + " failed");
    return std::move(r.out);
}

std::string commitId(const std::string& repo, const std::string& name) {
    const ProcessResult r = runProcess({"git", "-C", repo, "rev-parse", "--verify", "--quiet", "--end-of-options", name + "^{commit}"}, {}, true);
    if (r.status == -1) throw GitError("git could not be started");
    std::string id = r.out.substr(0, r.out.find_first_of("\r\n"));
    if (r.status != 0 || id.empty()) throw GitError("'" + name + "' is not a commit in " + repo);
    return id;
}

bool absent(const std::string& id) { return id.find_first_not_of('0') == std::string::npos; }

// One git process for all blobs.
std::map<std::string, std::string> readBlobs(const std::string& repo, const std::vector<std::string>& ids) {
    std::map<std::string, std::string> blobs;
    if (ids.empty()) return blobs;
    std::string input;
    for (const std::string& id : ids) input += id + "\n";
    const std::string out = git(repo, {"cat-file", "--batch"}, input);
    size_t at = 0;
    for (const std::string& id : ids) {
        const size_t end = out.find('\n', at);
        if (end == std::string::npos) throw GitError("git cat-file stopped early");
        std::istringstream header(out.substr(at, end - at));
        std::string name, type;
        size_t size = 0;
        if (!(header >> name >> type >> size) || type != "blob" || end + 1 + size > out.size()) throw GitError("git has no content for " + id);
        blobs[id] = out.substr(end + 1, size);
        at = end + 1 + size + 1;
    }
    return blobs;
}

}  // namespace

bool isSourcePath(const std::string& path) {
    static const std::unordered_set<std::string> known = {"c",  "cc",  "cpp", "cxx", "c++", "h",   "hh",  "hpp",  "hxx", "h++",
                                                          "inl", "ipp", "tpp", "txx", "inc", "ixx", "cppm", "cu", "cuh", "m",   "mm"};
    const size_t slash = path.rfind('/');
    const size_t dot = path.rfind('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return false;
    std::string name = path.substr(slash == std::string::npos ? 0 : slash + 1);
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
    if (name == "makefile.inc" || name.ends_with(".mk.inc") || name.ends_with(".dsc.inc") || name.ends_with(".fdf.inc")) return false;  // files of make and of firmware builds
    return known.count(name.substr(name.rfind('.') + 1)) > 0;
}

// MATLAB and others use .m too. Objective-C code has at least one of these lines.
bool isObjectiveC(const std::string& text) {
    for (size_t at = 0; at < text.size(); at = std::min(text.find('\n', at), text.size() - 1) + 1) {
        const size_t from = text.find_first_not_of(" \t", at);
        for (const char* start : {"#import", "#include", "@import", "@interface", "@implementation", "@protocol", "@class"})
            if (from != std::string::npos && text.compare(from, std::char_traits<char>::length(start), start) == 0) return true;
    }
    return false;
}

Change readChange(const std::string& repo, const std::string& base, const std::string& head, bool direct) {
    Change change;
    change.base = commitId(repo, base);
    change.head = commitId(repo, head);
    if (!direct) {
        const ProcessResult r = runProcess({"git", "-C", repo, "merge-base", change.base, change.head}, {}, true);
        const std::string ancestor = r.out.substr(0, r.out.find_first_of("\r\n"));
        if (r.status != 0 || ancestor.empty()) throw GitError("the two commits have no common ancestor here (shallow clone? fetch more history, or use --direct)");
        change.base = ancestor;
    }

    const std::string raw = git(repo, {"diff-tree", "-r", "-z", "--no-renames", change.base, change.head});
    struct Row {
        std::string path, oldId, newId;
    };
    std::vector<Row> rows;
    std::vector<std::string> ids;
    size_t at = 0;
    while (at < raw.size()) {
        const size_t metaEnd = raw.find('\0', at);
        const size_t pathEnd = metaEnd == std::string::npos ? metaEnd : raw.find('\0', metaEnd + 1);
        if (pathEnd == std::string::npos) throw GitError("git diff-tree gave an answer this tool does not understand");
        std::istringstream meta(raw.substr(at, metaEnd - at));
        std::string oldMode, newMode;
        Row row;
        meta >> oldMode >> newMode >> row.oldId >> row.newId;
        row.path = raw.substr(metaEnd + 1, pathEnd - metaEnd - 1);
        at = pathEnd + 1;
        const bool plain = (oldMode.rfind(":100", 0) == 0 || absent(row.oldId)) && (newMode.rfind("100", 0) == 0 || absent(row.newId));
        if (!plain || !isSourcePath(row.path)) {  // links and submodules are not source text
            change.others.push_back(row.path);
            continue;
        }
        if (row.oldId == row.newId) continue;  // only the file mode changed
        if (!absent(row.oldId)) ids.push_back(row.oldId);
        if (!absent(row.newId)) ids.push_back(row.newId);
        rows.push_back(std::move(row));
    }
    const auto blobs = readBlobs(repo, ids);
    for (Row& row : rows) {
        ChangedFile f;
        f.path = std::move(row.path);
        f.hasOld = !absent(row.oldId);
        f.hasNew = !absent(row.newId);
        if (f.hasOld) f.oldText = blobs.at(row.oldId);
        if (f.hasNew) f.newText = blobs.at(row.newId);
        if (f.path.ends_with(".m") && !isObjectiveC(f.oldText) && !isObjectiveC(f.newText)) {
            change.others.push_back(f.path);
            continue;
        }
        change.sources.push_back(std::move(f));
    }
    return change;
}

std::vector<Line> linesWith(const std::string& repo, const std::string& commit, const std::string& path, const std::string& word) {
    const ProcessResult r = runProcess({"git", "-C", repo, "cat-file", "blob", commit + ":" + path}, {}, true);
    std::vector<Line> found;
    if (r.status != 0) return found;
    std::istringstream text(r.out);
    std::string line;
    const auto part = [](char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    for (int number = 1; std::getline(text, line); ++number)
        for (size_t at = line.find(word); at != std::string::npos; at = line.find(word, at + 1)) {
            const size_t end = at + word.size();
            if ((at > 0 && part(line[at - 1])) || (end < line.size() && part(line[end]))) continue;
            const size_t from = line.find_first_not_of(" \t"), to = line.find_last_not_of(" \t\r");
            found.push_back({number, line.substr(from, to - from + 1)});
            break;
        }
    return found;
}

std::vector<std::string> listFiles(const std::string& repo, const std::string& commit) {
    const std::string raw = git(repo, {"ls-tree", "-r", "-z", "--name-only", "--full-tree", commit});
    std::vector<std::string> paths;
    for (size_t at = 0; at < raw.size();) {
        const size_t end = std::min(raw.find('\0', at), raw.size());
        paths.push_back(raw.substr(at, end - at));
        at = end + 1;
    }
    return paths;
}

std::optional<bool> hasInclude(const std::string& repo, const std::string& commit, const std::string& directive) {
    const size_t start = directive.find_first_of("<\"");
    if (start == std::string::npos) return false;
    if (runProcess({"git", "-C", repo, "config", "--get-regexp", "^remote\\..*\\.promisor$"}, {}, true).status == 0) return std::nullopt;
    std::string pattern = "^[[:space:]]*#[[:space:]]*(include|import)[[:space:]]*";
    for (const char c : directive.substr(start)) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '<' || c == '>' || c == '"' || c == '/' || c == '_' || c == '-';
        if (plain) pattern += c;
        else pattern += std::string("[") + c + "]";
    }
    const ProcessResult r = runProcess({"git", "-C", repo, "grep", "-I", "-E", "-l", "-z", "--full-name", "-e", pattern, commit, "--", ":/"}, {}, true);
    if (r.status != 0) return false;
    for (size_t at = 0; at < r.out.size();) {  // COMMIT:PATH
        const size_t end = std::min(r.out.find('\0', at), r.out.size());
        if (isSourcePath(r.out.substr(at, end - at))) return true;
        at = end + 1;
    }
    return false;
}

}  // namespace rsmo
