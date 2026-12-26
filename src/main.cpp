// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <exception>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "build.h"
#include "compare.h"
#include "git.h"
#include "reach.h"

#ifndef RSMOVEDONLY_VERSION
#define RSMOVEDONLY_VERSION "unknown"
#endif

namespace {

constexpr int kYes = 0, kNo = 1, kCannotTell = 2;

const char* const kUsage =
    "rsMovedOnly " RSMOVEDONLY_VERSION "\n"
    "Checks whether a C or C++ change only moved code.\n"
    "\n"
    "usage: rsmovedonly [options] BASE [HEAD]\n"
    "\n"
    "Compares HEAD (default: HEAD) with the point where it left BASE.\n"
    "\n"
    "  -C DIR      the git repository, default: the current directory\n"
    "  --direct    compare BASE and HEAD themselves, not their common ancestor\n"
    "  --all       print every finding, default: the first 20 of each list\n"
    "  --version   print the version\n"
    "\n"
    "exit code: 0 yes, 1 no, 2 cannot tell or an error\n";

std::string show(const rsmo::Place& p) { return p.file + ":" + std::to_string(p.line); }

void print(const char* heading, const std::vector<rsmo::Finding>& list, bool all) {
    if (list.empty()) return;
    std::cout << "\n" << heading << " (" << list.size() << ")\n";
    const size_t limit = all ? list.size() : 20;
    for (size_t i = 0; i < list.size() && i < limit; ++i) {
        const rsmo::Finding& x = list[i];
        std::cout << "  " << x.title << "\n";
        const bool oldSide = x.oldAt.line > 0, newSide = x.newAt.line > 0;
        std::cout << "    ";
        if (oldSide) std::cout << show(x.oldAt);
        if (oldSide && newSide) std::cout << " -> ";
        if (newSide) std::cout << show(x.newAt);
        std::cout << "\n";
        const size_t edits = all ? x.edits.size() : 5;
        for (size_t k = 0; k < x.edits.size() && k < edits; ++k) {
            const rsmo::Edit& e = x.edits[k];
            std::cout << "      - " << e.oldAt.line << ": " << e.oldLine << "\n";
            std::cout << "      + " << e.newAt.line << ": " << e.newLine << "\n";
            std::cout << "        [" << e.oldCode << "] -> [" << e.newCode << "]\n";
        }
        if (x.edits.size() > edits) std::cout << "      " << x.edits.size() - edits << " more edits, see --all\n";
    }
    if (list.size() > limit) std::cout << "  " << list.size() - limit << " more, see --all\n";
}

// Differences that a reader can judge at once.
std::string countOf(int n, const rsmo::Report& r) {
    const int all = static_cast<int>(r.differences.size());
    if (n == all) return n == 1 ? "The only difference is" : "All differences are";
    return std::to_string(n) + " of " + std::to_string(all) + (n == 1 ? " differences is" : " differences are");
}

void explain(const rsmo::Report& r, int filesRead) {
    const auto count = [&](int n) { return countOf(n, r); };
    if (r.prefixOnly > 0) std::cout << count(r.prefixOnly) << " a prefix like std:: in front of names. The names may still mean the same.\n";
    if (r.namesOnly > 0) std::cout << count(r.namesOnly) << " the name of a parameter in a declaration. A compiler does not read it.\n";
    if (r.notLookedUp > 0)
        std::cout << count(r.notLookedUp) << (r.notLookedUp == 1 ? " an include" : " includes") << " that a partial clone cannot look up.\n"
                  << "This repository was cloned with --filter, so most old files are not here. "
                  << (filesRead > 0 ? "None of the " + std::to_string(filesRead) + " next to the changed\nfiles has the same line. " : "Those next to the changed files could not\nbe downloaded. ")
                  << "In a full clone the tool looks in all of them, and accepts the include when it finds one.\n";
}

// A name that only C++ files have. A .h file can be either.
bool isCpp(const std::string& path) {
    const std::string name = path.substr(path.rfind('/') + 1);
    const size_t dot = name.rfind('.');
    const std::string end = dot == std::string::npos ? std::string() : name.substr(dot);
    for (const char* known : {".cpp", ".cc", ".cxx", ".c++", ".C", ".hpp", ".hh", ".hxx", ".h++", ".ipp", ".tcc", ".cppm", ".ixx", ".cu", ".mm", ".ino"})
        if (end == known) return true;
    return false;
}

// Whether a line of a build file names x.c, as x.c, x.o, x.lo, x.cpp or as x alone between spaces.
bool namesFile(const std::string& line, const std::string& stem, const std::string& file) {
    for (size_t at = line.find(stem); at != std::string::npos; at = line.find(stem, at + 1)) {
        const size_t end = at + stem.size();
        const char before = at == 0 ? ' ' : line[at - 1], after = end == line.size() ? ' ' : line[end];
        if (line.compare(at, file.size(), file) == 0 || line.compare(end, 2, ".o") == 0 || line.compare(end, 3, ".lo") == 0) return true;
        if ((before == ' ' || before == '\t' || before == '/') && (after == ' ' || after == '\t' || after == ')')) return true;
    }
    return false;
}

// The words of an #if line that can be macros.
std::vector<std::string> macrosIn(const std::string& condition) {
    std::vector<std::string> words;
    std::string word;
    for (const char c : condition + " ") {
        if (c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            word += c;
            continue;
        }
        const bool plain = word == "if" || word == "ifdef" || word == "ifndef" || word == "elif" || word == "else" || word == "defined" || word.empty() || (word[0] >= '0' && word[0] <= '9');
        if (!plain && std::find(words.begin(), words.end(), word) == words.end()) words.push_back(word);
        word.clear();
    }
    return words;
}

// Code that lost its #if on the way. Lines of changed build files that have the same name show where the condition may be now.
void explainConditions(const rsmo::Report& r, const std::string& repo, const rsmo::Change& change) {
    if (r.leftConditions.empty()) return;
    int pieces = 0;
    for (const auto& left : r.leftConditions) pieces += left.pieces;
    std::cout << countOf(pieces, r) << " code that went to another file and left an #if behind.\n";
    for (const auto& left : r.leftConditions) {
        std::cout << "  " << left.file << " is without '" << left.condition << "'\n";
        for (size_t i = 0; i < left.included.size() && i < 3; ++i) std::cout << "    " << show(left.included[i]) << " includes it under that #if\n";
        const std::string file = left.file.substr(left.file.rfind('/') + 1);
        const std::string stem = file.substr(0, file.find('.'));
        const auto where = [&](const std::string& path, const rsmo::Line& line) { return "    " + path + ":" + std::to_string(line.number) + ": " + line.text + "\n"; };
        std::vector<std::string> both, macroOnly, fileOnly;
        for (const std::string& path : change.others) {
            if (!rsmo::isBuildFile(path)) continue;
            const std::string text = rsmo::readFile(repo, change.head, path);
            const rsmo::BuildConditions conditions(path, text);
            std::map<int, rsmo::Line> withMacro, withFile;
            for (const std::string& macro : macrosIn(left.condition))
                for (const rsmo::Line& line : rsmo::linesWith(text, macro)) withMacro[line.number] = line;
            for (const rsmo::Line& line : rsmo::linesWith(text, stem))
                if (namesFile(line.text, stem, file)) withFile[line.number] = line;
            for (const auto& [number, line] : withMacro) (withFile.count(number) ? both : macroOnly).push_back(where(path, line));
            for (const auto& [number, line] : withFile) {
                if (withMacro.count(number)) continue;
                std::map<int, rsmo::Line> shown = {{number, line}};
                for (rsmo::Line& around : conditions.around(number)) shown[around.number] = std::move(around);
                // The last line with the macro above  x.c  may be the one that decides, but not an if that has ended.
                auto next = withMacro.lower_bound(number);
                while (next != withMacro.begin() && conditions.known() && conditions.isCondition(std::prev(next)->first) && !shown.count(std::prev(next)->first)) --next;
                if (next != withMacro.begin()) shown.insert(*std::prev(next));
                std::string all;
                for (const auto& [at, one] : shown) all += where(path, one);
                fileOnly.push_back(std::move(all));
            }
        }
        const auto& lines = !both.empty() ? both : !fileOnly.empty() ? fileOnly : macroOnly;
        for (size_t i = 0; i < lines.size() && i < 3; ++i) std::cout << lines[i];
        for (size_t i = 0; i < left.includedElse.size() && i < 3; ++i) {
            const auto& [place, condition] = left.includedElse[i];
            std::cout << "    " << show(place) << " includes it under " << (condition.empty() ? "no #if" : "'" + condition + "'") << "\n";
        }
        if (lines.empty() && left.included.empty() && left.includedElse.empty()) std::cout << "    no changed file includes it, and no changed build file has its name or the condition\n";
    }
}

// PACK_BEGIN for #pragma pack(push, 1). The headers that define such macros need not be in the change.
rsmo::PragmaMacros pragmaMacros(const std::string& repo, const rsmo::Change& change, const std::vector<rsmo::SourceFile>& before, const std::vector<rsmo::SourceFile>& after) {
    std::set<std::string> words;
    for (const auto* files : {&before, &after})
        for (const rsmo::SourceFile& f : *files) rsmo::maybePragmas(f, words);
    rsmo::PragmaMacros macros;
    if (words.empty()) return macros;
    std::set<std::string> known;
    for (const auto* files : {&after, &before})
        for (const rsmo::SourceFile& f : *files) {
            known.insert(f.path);
            if (f.text.find("ragma") != std::string::npos) rsmo::readPragmaMacros(f.text, words, macros);
        }
    std::erase_if(words, [&](const std::string& word) { return macros.count(word) > 0; });
    if (words.empty()) return macros;
    for (const rsmo::TextFile& f : rsmo::headersWithPragmas(repo, change.head))
        if (!known.count(f.path) && std::any_of(words.begin(), words.end(), [&](const std::string& word) { return f.text.find(word) != std::string::npos; })) rsmo::readPragmaMacros(f.text, words, macros);
    return macros;
}

// Reads the files of both sides again when a header leaves a #pragma pack or something like it open, or includes one that does.
// Unchanged files are the same on both sides, so git reads them once. In a partial clone it would download them one by one, so there
// only the changed ones count.
class HeaderPragmas {
public:
    using Files = std::vector<rsmo::SourceFile>;

    HeaderPragmas(const std::string& repo, const rsmo::Change& change, const Files& before, const Files& after, const rsmo::PragmaMacros& macros) : repo_(repo), head_(change.head), macros_(macros), partial_(rsmo::isPartial(repo)) {
        for (const rsmo::ChangedFile& f : change.sources) changed_.insert(f.path);
        if (partial_) return;
        std::unordered_set<std::string> names;
        for (const Files* files : {&before, &after})
            for (const rsmo::SourceFile& f : *files)
                for (const std::string& line : rsmo::includeLines(f)) names.insert(lastPart(rsmo::includeName(line)));
        for (rsmo::TextFile& f : rsmo::withStatePragmas(repo, head_, names, changed_)) {
            if (!rsmo::readSource(f.path, f.text, macros).leaves.empty()) open_.insert(f.path);
            texts_[f.path] = std::move(f.text);
        }
    }

    void apply(Files& files) {
        std::vector<std::string> paths;
        std::map<std::string, std::string> texts;
        std::set<std::string> open = open_, own;
        for (const rsmo::SourceFile& f : files) {
            own.insert(f.path);
            texts[f.path] = f.text;
            if (!f.leaves.empty()) open.insert(f.path);
        }
        if (open.empty()) return;
        if (partial_) {
            paths.assign(own.begin(), own.end());
        } else {
            if (!lines_) lines_ = rsmo::directivesOf(repo_, head_).value_or(std::vector<rsmo::FileLines>());
            std::vector<rsmo::FileLines> changed;
            for (const rsmo::SourceFile& f : files) changed.push_back(rsmo::linesOf(f.path, f.text));
            std::vector<const rsmo::FileLines*> all;
            for (const rsmo::FileLines& f : changed) all.push_back(&f);
            for (const rsmo::FileLines& f : *lines_)
                if (!changed_.count(f.path)) all.push_back(&f);
            const rsmo::IncludeGraph graph(all);
            const std::vector<char> affected = graph.reading(open, false), read = graph.readBy(own);
            std::vector<std::string> between;  // the headers on the way
            for (const std::string& path : open)
                if (!graph.find(path)) texts[path] = texts_[path];  // no name of a header, like pack.def
            for (size_t i = 0; i < graph.size(); ++i) {
                const std::string& path = graph.file(i).path;
                if (!affected[i] || !read[i] || own.count(path)) continue;
                if (const auto text = texts_.find(path); text != texts_.end()) texts[path] = text->second;
                else between.push_back(path);
            }
            for (rsmo::TextFile& f : rsmo::readFiles(repo_, head_, between)) texts_[f.path] = texts[f.path] = std::move(f.text);
            if (tree_.empty()) tree_ = rsmo::listFiles(repo_, head_);
            std::copy_if(tree_.begin(), tree_.end(), std::back_inserter(paths), [&](const std::string& path) { return !changed_.count(path); });
            paths.insert(paths.end(), own.begin(), own.end());
        }
        rsmo::OpenPragmas pragmas(paths, std::move(texts), macros_);
        for (rsmo::SourceFile& f : files)
            if (const rsmo::LeavingIncludes includes = pragmas.of(f); !includes.empty()) f = rsmo::readSource(f.path, f.text, macros_, includes);
    }

private:
    static std::string lastPart(const std::string& path) { return path.substr(path.rfind('/') + 1); }

    std::string repo_, head_;
    const rsmo::PragmaMacros& macros_;
    bool partial_;
    std::set<std::string> changed_, open_;      // open_: the unchanged headers that leave something themselves
    std::map<std::string, std::string> texts_;  // of unchanged headers
    std::optional<std::vector<rsmo::FileLines>> lines_;
    std::vector<std::string> tree_;
};

int run(int argc, char** argv) {
    std::string repo = ".";
    std::vector<std::string> names;
    bool direct = false, all = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return kYes;
        }
        if (a == "--version") {
            std::cout << "rsMovedOnly " RSMOVEDONLY_VERSION "\n";
            return kYes;
        }
        if (a == "--direct") {
            direct = true;
        } else if (a == "--all") {
            all = true;
        } else if (a == "-C" && i + 1 < argc) {
            repo = argv[++i];
        } else if (!a.empty() && a[0] == '-') {
            std::cerr << "unknown option " << a << "\n\n" << kUsage;
            return kCannotTell;
        } else {
            names.push_back(a);
        }
    }
    if (names.empty() || names.size() > 2) {
        std::cerr << kUsage;
        return kCannotTell;
    }

    const rsmo::Change change = rsmo::readChange(repo, names[0], names.size() > 1 ? names[1] : "HEAD", direct);
    std::vector<rsmo::SourceFile> before, after;
    for (const rsmo::ChangedFile& f : change.sources) {
        if (f.hasOld) before.push_back(rsmo::readSource(f.path, f.oldText));
        if (f.hasNew) after.push_back(rsmo::readSource(f.path, f.newText));
    }
    const rsmo::PragmaMacros macros = pragmaMacros(repo, change, before, after);
    if (!macros.empty())
        for (auto* files : {&before, &after})
            for (rsmo::SourceFile& f : *files) f = rsmo::readSource(f.path, f.text, macros);
    HeaderPragmas headers(repo, change, before, after, macros);
    headers.apply(before);
    headers.apply(after);

    const std::string range = change.base.substr(0, 12) + " -> " + change.head.substr(0, 12);
    int code = kCannotTell;
    if (change.sources.empty()) {
        std::cout << "CANNOT TELL  " << range << "\nNo C or C++ file changed, so there is nothing to compare.\n";
    } else {
        // Listing the whole tree costs a moment in a big repository, so only when an include asks for it.
        std::vector<std::string> tree;
        std::unordered_map<std::string, std::vector<std::string>> named;  // last part in small letters -> paths
        rsmo::Repository repository;
        repository.files = [&](const std::string& name) {
            if (tree.empty()) tree = rsmo::listFiles(repo, change.head);
            const auto low = [](std::string text) {
                std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
                return text;
            };
            if (named.empty())
                for (const std::string& path : tree) named[low(path.substr(path.rfind('/') + 1))].push_back(path);
            std::vector<std::string> found;
            const auto some = named.find(low(name.substr(name.rfind('/') + 1)));
            if (some == named.end()) return found;
            std::copy_if(some->second.begin(), some->second.end(), std::back_inserter(found), [&](const std::string& path) { return rsmo::canMean(name, path); });
            // Windows and macOS find "SubPic/x.h" as subpic/x.h.
            if (found.empty()) std::copy_if(some->second.begin(), some->second.end(), std::back_inserter(found), [&](const std::string& path) { return rsmo::canMean(low(name), low(path)); });
            return found;
        };
        for (const std::string& path : change.others) {
            if (rsmo::templateOf(path).empty()) continue;
            std::string text = rsmo::readFile(repo, change.base, path);
            repository.templates.push_back({path, text.empty() ? std::nullopt : std::optional(std::move(text))});
        }
        std::unordered_map<std::string, std::string> ids;
        repository.maybeSame = [&](const std::string& a, const std::string& b) {
            if (ids.empty()) ids = rsmo::textIds(repo, change.head);
            return ids[a].empty() || ids[b].empty() || ids[a] == ids[b];
        };
        repository.hasCpp = [&] {
            if (tree.empty()) tree = rsmo::listFiles(repo, change.head);
            return std::any_of(tree.begin(), tree.end(), isCpp) || std::any_of(before.begin(), before.end(), [](const rsmo::SourceFile& f) { return isCpp(f.path); });
        };
        std::vector<std::string> near;
        for (const rsmo::ChangedFile& f : change.sources) near.push_back(f.path);
        rsmo::Includes includes(repo, change.base, near);
        repository.includedBefore = [&](const std::string& directive) { return includes.has(directive); };
        repository.libraryBefore = [&](const std::string& library) {
            const std::vector<std::string> some = includes.ofLibrary(library);
            return std::any_of(some.begin(), some.end(), [&](const std::string& name) { return repository.files(name).empty(); });
        };
        repository.withWords = [&](const std::vector<std::string>& words) -> std::optional<std::vector<rsmo::UnchangedFile>> {
            auto files = rsmo::filesWithWords(repo, change.head, words);
            if (!files) return std::nullopt;
            std::vector<rsmo::UnchangedFile> unchanged;
            for (rsmo::TextFile& f : *files)
                if (std::find(near.begin(), near.end(), f.path) == near.end()) unchanged.push_back({f.path, std::move(f.text), rsmo::isSourcePath(f.path)});
            return unchanged;
        };
        repository.directives = [&] { return rsmo::directivesOf(repo, change.head); };
        repository.definitions = [&](const std::vector<std::string>& defined) { return rsmo::definitionsIn(repo, change.head, defined); };
        repository.text = [&](const std::string& path) { return rsmo::readFile(repo, change.head, path); };
        const rsmo::Report r = rsmo::compare(before, after, repository);
        switch (r.verdict) {
            case rsmo::Verdict::Yes:
                std::cout << "YES  " << range << "\nThe C and C++ code is the same. " << r.moved << " of " << r.pieces << " pieces went to another file.\n"
                          << "Same code can still behave differently in its new place.\n";
                code = kYes;
                break;
            case rsmo::Verdict::No:
                std::cout << "NO  " << range << "\nThis change does more than move code. " << r.moved << " of " << r.pieces << " pieces went to another file unchanged.\n";
                if (!r.unreadable.empty()) std::cout << "Some files could not be read, but the answer does not depend on them.\n";
                explain(r, includes.filesRead());
                explainConditions(r, repo, change);
                code = kNo;
                break;
            case rsmo::Verdict::CannotTell:
                std::cout << "CANNOT TELL  " << range << "\nSome files could not be read as C or C++." << (r.differences.empty() ? " All other code is the same." : "") << "\n";
                break;
        }
        print("Could not read", r.unreadable, all);
        if (r.unread > 0) std::cout << "  " << r.unread << (r.unread == 1 ? " piece" : " pieces") << " of the other files went there or came from there.\n";
        print("Differences", r.differences, all);
        print("Look at these yourself", r.notes, all);
        print("Accepted as part of the move", r.adjusted, all);
        if (r.comments > 0) std::cout << "\nComments differ in " << r.comments << (r.comments == 1 ? " place" : " places") << ". They do not change the answer.\n";
    }
    if (change.commonAncestors > 1) std::cout << "\nThese two have " << change.commonAncestors << " common ancestors. Compared with the first, " << change.base.substr(0, 12) << ".\n";
    if (!change.others.empty()) {
        std::cout << "\nChanged but not read, these are not C or C++ files (" << change.others.size() << ")\n";
        const size_t limit = all ? change.others.size() : 20;
        for (size_t i = 0; i < change.others.size() && i < limit; ++i) std::cout << "  " << change.others[i] << "\n";
        if (change.others.size() > limit) std::cout << "  " << change.others.size() - limit << " more, see --all\n";
    }
    std::cout.flush();
    return std::cout ? code : kCannotTell;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "rsmovedonly: " << e.what() << "\n";
        return kCannotTell;
    }
}
