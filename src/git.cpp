// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "git.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <unordered_set>

#include "run_process.h"

namespace rsmo {

namespace {

[[noreturn]] void notStarted() {
    const std::string program = findProgram("git");
    if (!program.empty()) throw GitError(program + " could not be started");
    throw GitError("git was not found. This tool looks only in folders that PATH names with their full path, and not in the current one");
}

// All questions start here. The repository may be somebody else's, so git runs none of its hooks. A fetch must not clean it up either.
ProcessResult ask(const std::string& repo, std::vector<std::string> args, const std::string& input = {}, bool quiet = false) {
    const std::vector<std::string> start = {"git", "-C", repo, "-c", "core.hooksPath=/dev/null", "-c", "core.fsmonitor=false", "-c", "gc.auto=0", "-c", "maintenance.auto=false"};
    args.insert(args.begin(), start.begin(), start.end());
    return runProcess(args, input, quiet);
}

std::string git(const std::string& repo, const std::vector<std::string>& args, const std::string& input = {}) {
    ProcessResult r = ask(repo, args, input);
    if (r.status == -1) notStarted();
    if (r.status != 0) throw GitError("git " + args[0] + " failed");
    return std::move(r.out);
}

std::string commitId(const std::string& repo, const std::string& name) {
    const ProcessResult r = ask(repo, {"rev-parse", "--verify", "--quiet", "--end-of-options", name + "^{commit}"}, {}, true);
    if (r.status == -1) notStarted();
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

// Colors and columns can be switched on for all of git, and then they stand between the words that are read here.
ProcessResult grep(const std::string& repo, std::vector<std::string> args) {
    const std::vector<std::string> start = {"-c", "color.grep=false", "-c", "grep.column=false", "grep"};
    args.insert(args.begin(), start.begin(), start.end());
    ProcessResult r = ask(repo, args);
    if (r.status == -1) notStarted();
    if (r.status > 1) throw GitError("git grep failed");  // 1: no line has the words
    return r;
}

}  // namespace

void needGit() {
    if (runProcess({"git", "--version"}, {}, true).status != 0) notStarted();
}

void needRepository(const std::string& repo) {
    git(repo, {"rev-parse", "--git-dir"});  // git says itself what is wrong
}

std::string rangeOf(const Change& change, const std::function<std::string(const std::string& text)>& plain) {
    const auto name = [&](const std::string& id, const std::string& forPeople) { return forPeople.empty() ? id.substr(0, 12) : plain(forPeople); };
    return name(change.base, change.baseName) + " -> " + name(change.head, change.headName);
}

// The ends of names of C, C++ and Objective-C files.
const std::unordered_set<std::string>& sourceEnds() {
    static const std::unordered_set<std::string> all = {"c",  "cc",  "cpp", "cxx", "c++", "h",   "hh",  "hpp",  "hxx", "h++",
                                                        "inl", "ipp", "tpp", "tcc", "txx", "inc", "ixx", "cppm", "cu", "cuh", "m",   "mm",  "ino"};
    return all;
}

bool isSourcePath(const std::string& path) {
    const size_t slash = path.rfind('/');
    const size_t dot = path.rfind('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return false;
    std::string name = path.substr(slash == std::string::npos ? 0 : slash + 1);
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
    if (name.starts_with("doxyfile")) return false;  // Doxyfile.c++ has settings of Doxygen
    if (name == "makefile.inc" || name.ends_with(".mk.inc") || name.ends_with(".dsc.inc") || name.ends_with(".fdf.inc")) return false;  // files of make and of firmware builds
    return sourceEnds().count(name.substr(name.rfind('.') + 1)) > 0;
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

// Assembler projects use .inc too. Such a file has a line like  .byte 1,  Name::  or  %define X,  and none that ends like a line of C.
bool isAssembler(const std::string& text) {
    const auto name = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    bool found = false;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const bool indented = line.starts_with(' ') || line.starts_with('\t');
        line.erase(0, line.find_first_not_of(" \t"));
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) line.pop_back();
        if (line.empty()) continue;
        if (line.back() == ';' || line.back() == '{' || line.back() == '}') return false;
        const size_t word = static_cast<size_t>(std::find_if_not(line.begin() + 1, line.end(), name) - line.begin());
        if (line[0] == '.' || line[0] == '%') found = found || (word > 2 && (word == line.size() || line[word] == ' ' || line[word] == '\t'));
        else found = found || (!indented && name(line[0]) && line.compare(word, 2, "::") == 0 && (word + 2 == line.size() || line[word + 2] == ' ' || line[word + 2] == '\t'));
    }
    return found;
}

namespace {

// In a partial clone git fetches what is missing, and runs programs for that. The ones that somebody set up for all repositories are fine.
// The settings of the clone itself may come from somebody else, like the rest of it.
void refusePrograms(const std::string& repo) {
    const char* const programs =
        "^(core\\.(sshcommand|gitproxy|askpass|alternaterefscommand)|credential\\.(.*\\.)?helper|hook\\..*\\.command|http\\.(.*\\.)?(savecookies|cookiefile)|"
        "remote\\..*\\.(uploadpack|vcs)|protocol\\.(.*\\.)?allow)$";
    for (const char* where : {"--local", "--worktree"}) {
        const std::string found = ask(repo, {"config", where, "--includes", "--name-only", "--get-regexp", programs}, {}, true).out;
        if (!found.empty())
            throw GitError("this is a partial clone, and its own setting " + found.substr(0, found.find_first_of("\r\n")) + " can run a program or write to a file when git fetches the missing files. Try a full clone");
    }
}

}  // namespace

Change readChange(const std::string& repo, const std::string& base, const std::string& head, bool direct) {
    if (isPartial(repo)) refusePrograms(repo);
    Change change;
    change.base = commitId(repo, base);
    change.head = commitId(repo, head);
    if (!direct) {
        const ProcessResult r = ask(repo, {"merge-base", "--all", change.base, change.head}, {}, true);
        const std::string ancestor = r.out.substr(0, r.out.find_first_of("\r\n"));
        if (r.status != 0 || ancestor.empty()) throw GitError("the two commits have no common ancestor here (shallow clone? fetch more history, or use --direct)");
        change.base = ancestor;
        change.commonAncestors = static_cast<int>(std::count(r.out.begin(), r.out.end(), '\n'));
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
        // Links and submodules are not source text. A file that becomes a link takes its code away, so that side has no file.
        const bool oldPlain = oldMode.rfind(":100", 0) == 0, newPlain = newMode.rfind("100", 0) == 0;
        const bool source = (oldPlain || newPlain) && isSourcePath(row.path);
        if (!source || (!oldPlain && !absent(row.oldId)) || (!newPlain && !absent(row.newId))) change.others.push_back(row.path);
        if (!source) continue;
        if (!oldPlain) row.oldId = std::string(row.oldId.size(), '0');
        if (!newPlain) row.newId = std::string(row.newId.size(), '0');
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
        const bool assembler = f.path.ends_with(".inc") && (!f.hasOld || isAssembler(f.oldText)) && (!f.hasNew || isAssembler(f.newText));
        if (assembler || (f.path.ends_with(".m") && !isObjectiveC(f.oldText) && !isObjectiveC(f.newText))) {
            change.others.push_back(f.path);
            continue;
        }
        change.sources.push_back(std::move(f));
    }
    return change;
}

std::string readFile(const std::string& repo, const std::string& commit, const std::string& path) {
    ProcessResult r = ask(repo, {"cat-file", "blob", commit + ":" + path}, {}, true);
    return r.status == 0 ? std::move(r.out) : std::string();
}

namespace {

// Asks git grep only about C, C++ and Objective-C files. Otherwise it reads pictures and archives too.
std::vector<std::string> onlySources(std::vector<std::string> ask) {
    for (const std::string& end : sourceEnds()) ask.push_back(":(top,icase)*." + end);
    return ask;
}

// The program asks about two commits, and some answers more than once.
const std::string& treeOf(const std::string& repo, const std::string& commit) {
    static std::map<std::pair<std::string, std::string>, std::string> known;
    const auto [it, fresh] = known.try_emplace({repo, commit});
    if (fresh) it->second = git(repo, {"ls-tree", "-r", "-z", "--full-tree", commit});
    return it->second;
}

}  // namespace

std::vector<std::string> listFiles(const std::string& repo, const std::string& commit) {
    const std::string& raw = treeOf(repo, commit);
    std::vector<std::string> paths;
    for (size_t at = 0; at < raw.size();) {  // 100644 blob ID<tab>PATH
        const size_t end = std::min(raw.find('\0', at), raw.size()), tab = raw.find('\t', at);
        if (tab < end) paths.push_back(raw.substr(tab + 1, end - tab - 1));
        at = end + 1;
    }
    return paths;
}

std::unordered_map<std::string, std::string> textIds(const std::string& repo, const std::string& commit) {
    const std::string& raw = treeOf(repo, commit);
    std::unordered_map<std::string, std::string> ids;
    for (size_t at = 0; at < raw.size();) {  // 100644 blob ID<tab>PATH
        const size_t end = std::min(raw.find('\0', at), raw.size()), tab = raw.find('\t', at);
        if (tab < end) ids[raw.substr(tab + 1, end - tab - 1)] = raw.compare(at, 3, "100") == 0 ? raw.substr(at + 12, tab - at - 12) : std::string();
        at = end + 1;
    }
    return ids;
}

namespace {

// Where a partial clone gets its files from. Empty for a full clone. Git fetches missing files when one of these settings is there:
// remote.NAME.promisor true, remote.NAME.partialclonefilter blob:none, and in old versions extensions.partialclone NAME.
const std::string& promisor(const std::string& repo) {
    static std::map<std::string, std::string> known;
    const auto [it, fresh] = known.try_emplace(repo);
    if (!fresh) return it->second;
    const std::string found = ask(repo, {"config", "--get-regexp", "^(remote\\..*\\.(promisor|partialclonefilter)|extensions\\.partialclone)$"}, {}, true).out;
    const std::string setting = found.substr(0, found.find_first_of("\r\n"));
    if (setting.empty()) return it->second;
    const std::string old = "extensions.partialclone ";
    const size_t end = std::min(setting.find(".promisor"), setting.find(".partialclonefilter"));
    std::string name = setting.starts_with(old) ? setting.substr(old.size()) : end != std::string::npos && end > 7 ? setting.substr(7, end - 7) : std::string();
    if (name.empty()) name = "origin";
    return it->second = std::move(name);
}

std::string directoryOf(const std::string& path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

// "#  include <a.h> // why"  has the line  "#include <a.h>".  wanted is only  <a.h>,  or  A;  for  "@import A;"
bool hasLine(const std::string& text, const std::string& wanted) {
    for (size_t at = text.find(wanted); at != std::string::npos; at = text.find(wanted, at + 1)) {
        std::string before;
        for (size_t i = at; i > 0 && text[i - 1] != '\n'; --i)
            if (text[i - 1] != ' ' && text[i - 1] != '\t') before.insert(before.begin(), text[i - 1]);
        if (wanted.back() == ';' ? before == "@import" : before == "#include" || before == "#import") return true;
    }
    return false;
}

}  // namespace

namespace {

// What git grep -l -z found.
std::vector<std::string> pathsOf(const std::string& commit, const ProcessResult& r) {
    std::vector<std::string> paths;
    for (size_t at = 0; at < r.out.size();) {  // COMMIT:PATH
        const size_t end = std::min(r.out.find('\0', at), r.out.size());
        const std::string name = r.out.substr(at, end - at);
        at = end + 1;
        if (name.size() > commit.size()) paths.push_back(name.substr(commit.size() + 1));
    }
    return paths;
}

}  // namespace

std::vector<TextFile> readFiles(const std::string& repo, const std::string& commit, const std::vector<std::string>& paths) {
    std::vector<TextFile> files;
    std::vector<std::string> names;
    for (const std::string& path : paths) {
        if (path.find('\n') != std::string::npos) continue;
        names.push_back(commit + ":" + path);
        files.push_back({path, {}});
    }
    auto texts = readBlobs(repo, names);
    for (size_t i = 0; i < files.size(); ++i) files[i].text = std::move(texts[names[i]]);
    return files;
}

bool isPartial(const std::string& repo) { return !promisor(repo).empty(); }

std::optional<std::vector<TextFile>> filesWithWords(const std::string& repo, const std::string& commit, const std::vector<std::string>& words) {
    if (!promisor(repo).empty()) return std::nullopt;
    const auto pathsWith = [&](const std::string& binary) {
        std::vector<std::string> ask = {binary, "-w", "-F", "-l", "-z", "--full-name"};
        for (const std::string& word : words) ask.insert(ask.end(), {"-e", word});
        ask.insert(ask.end(), {commit, "--"});
        if (binary == "-a") ask = onlySources(std::move(ask));
        else ask.push_back(":/");
        return pathsOf(commit, grep(repo, ask));
    };
    // All source files, also those that .gitattributes calls binary to keep them out of diffs, and everything else that is text.
    std::vector<std::string> paths = pathsWith("-a");
    std::unordered_set<std::string> known(paths.begin(), paths.end());
    for (std::string& path : pathsWith("-I"))
        if (known.insert(path).second) paths.push_back(std::move(path));
    std::sort(paths.begin(), paths.end());
    return readFiles(repo, commit, paths);
}

std::vector<TextFile> headersWithPragmas(const std::string& repo, const std::string& commit) {
    if (!promisor(repo).empty()) return {};
    return readFiles(repo, commit, pathsOf(commit, grep(repo, {"-a", "-F", "-l", "-z", "--full-name", "-e", "_Pragma", "-e", "__pragma", commit, "--", ":/*.h", ":/*.hh", ":/*.hpp", ":/*.hxx", ":/*.inc", ":/*.inl"})));
}

std::vector<std::string> withStatePragmas(const std::string& repo, const std::string& commit, const std::unordered_set<std::string>& names) {
    if (isPartial(repo)) return {};
    const std::string words =
        "(ragma[ \t(]+\"?(pack|optimize|float_control|runtime_checks|managed|unmanaged|fenv_access|fp_contract|data_seg|bss_seg|const_seg|code_seg|init_seg|execution_character_set|options[ \t]+align|STDC|"
        "clang[ \t]+(attribute|fp|optimize|section)|GCC[ \t]+(visibility|optimize|target|p[a-z]+_options|reset_options)|omp[ \t]+[a-z \t]*declare[ \t]+target)|pshpack|poppack)";
    std::vector<std::string> ask = onlySources({"-a", "-E", "-l", "-z", "--full-name", "-e", words, commit, "--"});
    size_t others = 0;
    for (const std::string& name : names)  // pack.def, which somebody includes. A command line has a limit
        if (!name.empty() && !isSourcePath(name) && name.find_first_of("*?[\\\n") == std::string::npos && ++others <= 200) ask.insert(ask.end(), {":(top,glob)**/" + name});
    return pathsOf(commit, grep(repo, ask));
}

// -a here too, for headers that .gitattributes calls binary.
std::optional<std::vector<FileLines>> directivesOf(const std::string& repo, const std::string& commit) {
    if (isPartial(repo)) return std::nullopt;
    static std::map<std::pair<std::string, std::string>, std::vector<FileLines>> read;
    const auto [it, fresh] = read.try_emplace({repo, commit});
    if (!fresh) return it->second;
    const std::string out = grep(repo, onlySources({"-a", "-n", "-E", "-z", "--full-name", "-e", "^[ \t]*#[ \t]*(include|import|if|elif)", commit, "--"})).out;
    std::vector<FileLines> files;
    std::string last;
    bool source = false;
    for (size_t at = 0; at < out.size();) {  // COMMIT:PATH, a zero, the number, a zero, the line
        const size_t zero = std::min(out.find('\0', at), out.size()), second = std::min(out.find('\0', zero + 1), out.size()), end = std::min(out.find('\n', second), out.size());
        const std::string name = out.substr(at, zero - at);
        at = end + 1;
        if (second >= end || name.size() <= commit.size()) continue;
        if (name != last) {
            last = name;
            const std::string path = name.substr(commit.size() + 1);
            source = isSourcePath(path);
            if (source) files.push_back({path, {}, {}});
        }
        if (source) addLine(files.back(), std::atoi(out.c_str() + zero + 1), out.substr(second + 1, end - second - 1));
    }
    // A file without such a line can still be the one that others include.
    std::unordered_set<std::string> known;
    for (const FileLines& f : files) known.insert(f.path);
    for (std::string& path : listFiles(repo, commit)) {
        if (std::string written = templateOf(path); !written.empty()) path = std::move(written);  // the build writes it, and others include it
        if (isSourcePath(path) && known.insert(path).second) files.push_back({std::move(path), {}, {}});
    }
    return it->second = std::move(files);
}

std::vector<Definition> definitionsIn(const std::string& repo, const std::string& commit, const std::vector<std::string>& names) {
    std::vector<Definition> all;
    if (isPartial(repo)) return all;
    const std::unordered_set<std::string> wanted(names.begin(), names.end());
    constexpr size_t kAtOnce = 200;  // a command line has a limit
    for (size_t from = 0; from < names.size(); from += kAtOnce) {
        std::string any;
        for (size_t i = from; i < std::min(names.size(), from + kAtOnce); ++i) any += (any.empty() ? "" : "|") + names[i];
        const std::string line = "^[ \t]*#[ \t]*(define|undef|cmakedefine|cmakedefine01|mesondefine)[ \t]+(" + any + ")([^A-Za-z0-9_]|$)";
        std::vector<std::string> ask = onlySources({"-a", "-n", "-E", "-z", "--full-name", "-e", line, commit, "--"});
        for (const std::string end : kTemplates) ask.push_back(":(top)*" + end);
        const std::string out = grep(repo, ask).out;
        for (size_t at = 0; at < out.size();) {  // COMMIT:PATH, a zero, the number, a zero, the line
            const size_t zero = std::min(out.find('\0', at), out.size()), second = std::min(out.find('\0', zero + 1), out.size()), end = std::min(out.find('\n', second), out.size());
            const std::string name = out.substr(at, zero - at);
            at = end + 1;
            if (second >= end || name.size() <= commit.size()) continue;
            const std::string path = name.substr(commit.size() + 1);
            if (!isSourcePath(path) && templateOf(path).empty()) continue;
            auto found = definitionIn(path, std::atoi(out.c_str() + zero + 1), out.substr(second + 1, end - second - 1));
            if (found && wanted.count(found->name)) all.push_back(std::move(*found));
        }
    }
    return all;
}

Includes::Includes(std::string repo, std::string commit, std::vector<std::string> near) : repo_(std::move(repo)), commit_(std::move(commit)), near_(std::move(near)) {}

// Files in the same directory come first, then the ones that are one step away, and so on.
void Includes::sortFiles() {
    const auto parts = [](const std::string& directory) {
        std::vector<std::string> all;
        std::istringstream text(directory);
        for (std::string part; std::getline(text, part, '/');) all.push_back(part);
        return all;
    };
    std::set<std::string> changed;
    for (const std::string& path : near_) changed.insert(directoryOf(path));
    std::vector<std::vector<std::string>> homes;
    for (const std::string& directory : changed) homes.push_back(parts(directory));
    std::map<std::string, size_t> steps;  // from each directory to the nearest changed one
    const auto away = [&](const std::string& directory) {
        const auto [it, fresh] = steps.try_emplace(directory, SIZE_MAX);
        if (!fresh) return it->second;
        const std::vector<std::string> here = parts(directory);
        for (const auto& home : homes) {
            const size_t same = static_cast<size_t>(std::mismatch(here.begin(), here.end(), home.begin(), home.end()).first - here.begin());
            it->second = std::min(it->second, here.size() + home.size() - 2 * same);
        }
        return it->second;
    };
    std::vector<std::pair<size_t, std::string>> order;
    const std::string& listed = treeOf(repo_, commit_);
    for (size_t at = 0; at < listed.size();) {  // 100644 blob ID<tab>PATH
        const size_t end = std::min(listed.find('\0', at), listed.size());
        const std::string row = listed.substr(at, end - at);
        at = end + 1;
        const size_t tab = row.find('\t');
        if (tab == std::string::npos || row.rfind("100", 0) != 0 || !isSourcePath(row.substr(tab + 1))) continue;
        const size_t id = row.find(' ', 7) + 1;
        order.push_back({away(directoryOf(row.substr(tab + 1))), row.substr(id, tab - id)});
    }
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [distance, id] : order) ids_.push_back(std::move(id));
}

// The next files, up to "most" of all. What is missing is fetched in one go. False when there is nothing more, or no way to get it.
bool Includes::readMore(size_t most) {
    const std::vector<std::string> next(ids_.begin() + static_cast<std::ptrdiff_t>(read_), ids_.begin() + static_cast<std::ptrdiff_t>(std::max(read_, std::min(most, ids_.size()))));
    if (next.empty()) return false;
    // Prints ?ID for what is not here, and downloads nothing.
    const std::unordered_set<std::string> wanted(next.begin(), next.end());
    std::istringstream objects(ask(repo_, {"rev-list", "--objects", "--no-walk", "--missing=print", commit_ + "^{tree}"}, {}, true).out);
    std::string missing;
    for (std::string line; std::getline(objects, line);)
        if (line[0] == '?' && wanted.count(line.substr(1))) missing += line.substr(1) + "\n";
    if (!missing.empty()) {
        const ProcessResult fetched = ask(repo_, {"-c", "fetch.negotiationAlgorithm=noop", "fetch", "--quiet", "--no-tags", "--no-write-fetch-head", "--recurse-submodules=no",
                                                  "--filter=blob:none", "--stdin", remote_}, missing, true);
        if (fetched.status != 0) return false;  // no network, or a server that gives out no single files
    }
    for (auto& [id, text] : readBlobs(repo_, next)) texts_.push_back(std::move(text));
    read_ += next.size();
    return true;
}

// git grep reads all files for one line, so it reads them once for all lines. [[:space:]] would match the end of a line too,
// and then a file with many empty lines takes minutes.
void Includes::readAll() {
    if (all_) return;
    all_.emplace();
    const std::string out = grep(repo_, onlySources({"-a", "-E", "-z", "--full-name", "-e", "^[ \t]*(#[ \t]*(include|import)[ \t]*[<\"]|@import[ \t])", commit_, "--"})).out;
    for (size_t at = 0; at < out.size();) {  // COMMIT:PATH, a zero, the line
        const size_t zero = std::min(out.find('\0', at), out.size()), end = std::min(out.find('\n', zero), out.size());
        const std::string path = out.substr(at, zero - at), line = out.substr(std::min(zero + 1, end), end - std::min(zero + 1, end));
        at = end + 1;
        const size_t from = line.find_first_of("<\"@");
        if (from == std::string::npos || !isSourcePath(path)) continue;
        const bool isModule = line[from] == '@';
        const size_t name = isModule ? line.find_first_not_of(" \t", from + 7) : from;
        const size_t last = name == std::string::npos ? name : line.find(isModule ? ';' : line[from] == '<' ? '>' : '"', name + 1);
        if (last != std::string::npos) all_->insert((isModule ? "@" : "") + line.substr(name, last + 1 - name));
    }
}

std::vector<std::string> Includes::ofLibrary(const std::string& library) {
    std::vector<std::string> found;
    if (isPartial(repo_)) return found;
    readAll();
    for (const std::string& name : *all_) {  // with its brackets
        if (name.compare(1, library.size(), library) != 0) continue;
        const bool plain = name.size() > library.size() + 1 && std::isupper(static_cast<unsigned char>(name[library.size() + 1])) && name.find('/') == std::string::npos;
        if (library.back() == '/' || plain) found.push_back(name.substr(1, name.size() - 2));
    }
    return found;
}

std::optional<bool> Includes::has(const std::string& directive) {
    const bool module = directive.rfind("@import ", 0) == 0;
    const size_t start = module ? 8 : directive.find_first_of("<\"");
    if (start == std::string::npos) return false;
    if (!ready_) {
        ready_ = true;
        remote_ = promisor(repo_);
        if (!remote_.empty()) sortFiles();
    }
    if (!remote_.empty()) {
        size_t looked = 0;
        const auto found = [&] {
            for (; looked < texts_.size(); ++looked)
                if (hasLine(texts_[looked], directive.substr(start))) return true;
            return false;
        };
        for (const size_t most : {size_t{300}, size_t{1000}}) {
            if (found()) return true;
            if (read_ < most && !stuck_) stuck_ = !readMore(most);
        }
        if (found()) return true;
        if (read_ == ids_.size()) return false;  // that were all
        return std::nullopt;
    }
    readAll();
    return all_->count((module ? "@" : "") + directive.substr(start)) > 0;
}

}  // namespace rsmo
