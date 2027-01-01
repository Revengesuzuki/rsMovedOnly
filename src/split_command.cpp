// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _WIN32
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "split_command.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <system_error>

#include "snapshot.h"
#include "split.h"
#include "stop.h"
#include "workshop.h"

namespace rsmo {

namespace {

constexpr int kWritten = 0, kNotSplit = 1, kFailed = 2;
constexpr int kMostRounds = 24;
const char* const kFirst = "1-move.patch";
const char* const kSecond = "2-rest.patch";

const char* const kUsage =
    "usage: rsmovedonly split [options] -o DIR BASE [HEAD]\n"
    "       rsmovedonly split --staged [options] -o DIR [BASE]\n"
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
    "  --staged          take apart what the next commit would have. BASE is HEAD then\n"
    "  --direct          compare BASE and HEAD themselves, not their common ancestor\n"
    "  --with-move PATH  put a changed file that is not C or C++ into the first patch,\n"
    "                    a CMakeLists.txt for example. Nobody checks what is in it\n"
    "  --all             print every finding, default: the first 20 of each list\n"
    "\n"
    "exit code: 0 both patches are written, 1 the change cannot be split, 2 cannot tell or an error\n";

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
bool fitsTogether(const Texts& middle, const Entries& entries, const std::set<std::string>& withMove) {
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

// shop has both sides of the change and gets the state between them. target: the folder for the patches.
int takeApart(CleanStop& stop, const Workshop& shop, const Change& asked, const fs::path& target, const std::vector<std::string>& withMove, bool all, const SplitTools& tools) {
    const Entries entries = shop.entries(asked.base, asked.head);
    for (const std::string& path : withMove)
        if (std::find(asked.others.begin(), asked.others.end(), path) == asked.others.end()) throw GitError("--with-move " + path + ": no changed file with this path, or it is C or C++");
    const std::set<std::string> alsoMoved(withMove.begin(), withMove.end());

    const std::string range = rangeOf(asked, tools.plain);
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
        Texts files = split.middle();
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
              << "Applied one after the other they give " << (asked.headName.empty() ? "the same files as " + asked.head.substr(0, 12) : asked.headName) << ". The state between them was not built.\n";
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

}  // namespace

int splitCommand(const std::vector<std::string>& args, const SplitTools& tools) {
    std::string repo = ".", folder;
    std::vector<std::string> names, withMove;
    bool direct = false, all = false, staged = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return kWritten;
        }
        if (a == "--direct") {
            direct = true;
        } else if (a == "--staged") {
            staged = true;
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
    if ((names.empty() && !staged) || names.size() > (staged ? 1 : 2) || folder.empty()) {
        std::cerr << kUsage;
        return kFailed;
    }

    needRepository(repo);
    if (isPartial(repo)) throw GitError("split needs all files, and this is a partial clone (git clone --filter)");
    const std::string objects = ask(repo, {"rev-parse", "--git-path", "objects"});
    const std::string top = ask(repo, {"rev-parse", "--show-toplevel"}), own = ask(repo, {"rev-parse", "--git-common-dir"});
    if (objects.empty() || own.empty()) throw GitError("git does not say where the repository has its objects");
    const fs::path here = fs::absolute(fromUtf8(repo));
    const std::string borrowed = toUtf8(fs::canonical(here / fromUtf8(objects)));
    if (borrowed.find('\n') != std::string::npos) throw GitError("a repository in a folder with a line break in its name cannot be split");

    const fs::path target = fs::weakly_canonical(fs::absolute(fromUtf8(folder)));
    const fs::path temporary = fs::canonical(fs::temp_directory_path());
    refuseInside(target, top, here / fromUtf8(own), "the folder for the patches");
    refuseInside(temporary, top, here / fromUtf8(own), "the folder for temporary files");
    for (const char* name : {kFirst, kSecond})
        if (fs::exists(fs::symlink_status(target / name))) throw GitError(toUtf8(target / name) + " is already there");

    const UseChange use = [&](CleanStop& stop, const Workshop& shop, const Change& asked) { return takeApart(stop, shop, asked, target, withMove, all, tools); };
    if (staged) return withSnapshot(repo, names.empty() ? "HEAD" : names[0], Now::Staged, direct, use);
    const Change asked = readChange(repo, names[0], names.size() > 1 ? names[1] : "HEAD", direct);
    forgetRepository();
    CleanStop stop;
    const Workshop shop(stop, borrowed, asked.base.size() == 64);
    return use(stop, shop, asked);
}

}  // namespace rsmo
