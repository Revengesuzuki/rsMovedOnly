// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "objects_command.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "object.h"
#include "objects.h"
#include "workshop.h"

namespace rsmo {

namespace {

constexpr int kSame = 0, kDifferent = 1, kCannotTell = 2;

const char* const kUsage =
    "usage: rsmovedonly objects [--all] OLD NEW\n"
    "\n"
    "Compares the machine code of two builds. OLD and NEW are folders with the object files\n"
    "(.o or .obj) of both sides, built by the same compiler with the same options, or one\n"
    "object file each. Every function and variable of OLD is looked for in all files of NEW.\n"
    "\n"
    "Reads ELF and Mach-O files for x86-64 and 64 bit ARM, and COFF files for x86-64.\n"
    "Nothing is built, started or written.\n"
    "\n"
    "  --all  print every finding, default: the first 20 of each list\n"
    "\n"
    "exit code: 0 the same, 1 different, 2 cannot tell or an error\n";

std::string startOf(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string start(kObjectStart, '\0');
    in.read(start.data(), static_cast<std::streamsize>(start.size()));
    if (in.bad() || (!in && !in.eof())) throw std::runtime_error(toUtf8(path) + " could not be read");
    start.resize(static_cast<size_t>(in.gcount()));
    return start;
}

std::string contentOf(const fs::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = in ? static_cast<std::streamoff>(in.tellg()) : -1;
    if (size < 0) throw std::runtime_error(toUtf8(path) + " could not be read");
    std::string text(static_cast<size_t>(size), '\0');
    in.seekg(0);
    in.read(text.data(), size);
    if (in.gcount() != size) throw std::runtime_error(toUtf8(path) + " could not be read");
    return text;
}

// An empty file, or half of one, that a build left behind has to be in the report. Files of 3D models are called .obj too, and those are text.
bool isCalledObject(const std::string& name, const std::string& start) {
    if (name.ends_with(".o")) return true;
    return name.ends_with(".obj") && (start.empty() || start.find('\0') != std::string::npos);
}

struct Files {
    std::vector<std::pair<std::string, fs::path>> objects;  // the name for people, and where it is
    std::vector<std::string> libraries;
};

// Links are not followed, they can lead anywhere.
Files filesIn(const std::string& name) {
    const fs::path top = fromUtf8(name);
    Files files;
    if (fs::is_regular_file(top)) {
        files.objects.emplace_back(toUtf8(top.filename()), top);
        return files;
    }
    if (!fs::is_directory(top)) throw std::runtime_error(name + " is not a folder and not a file");
    try {
        for (const fs::directory_entry& entry : fs::recursive_directory_iterator(top)) {
            if (entry.is_symlink() || !entry.is_regular_file()) continue;
            const std::string start = startOf(entry.path());
            if (looksLikeObject(start) || isCalledObject(toUtf8(entry.path().filename()), start)) files.objects.emplace_back(toUtf8(entry.path().lexically_relative(top)), entry.path());
            else if (start.compare(0, 7, "!<arch>") == 0 || start.compare(0, 7, "!<thin>") == 0) files.libraries.push_back(toUtf8(entry.path().lexically_relative(top)));
        }
    } catch (const fs::filesystem_error& e) {
        throw std::runtime_error("a folder in " + name + " could not be read: " + e.code().message());
    }
    std::sort(files.objects.begin(), files.objects.end());
    return files;
}

std::string count(int n, const char* one) { return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); }

}  // namespace

int objectsCommand(const std::vector<std::string>& args, const std::function<std::string(const std::string& text)>& plain) {
    bool all = false;
    std::vector<std::string> names;
    for (const std::string& a : args) {
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return kSame;
        }
        if (a == "--all") {
            all = true;
        } else if (!a.empty() && a[0] == '-') {
            std::cerr << "unknown option " << plain(a) << "\n\n" << kUsage;
            return kCannotTell;
        } else {
            names.push_back(a);
        }
    }
    if (names.size() != 2) {
        std::cerr << kUsage;
        return kCannotTell;
    }
    for (const std::string& name : names)
        if (!fs::exists(fromUtf8(name))) throw std::runtime_error(name + " is not there");
    const fs::path a = fs::canonical(fromUtf8(names[0])), b = fs::canonical(fromUtf8(names[1]));
    if (isInside(a, b) || isInside(b, a)) throw std::runtime_error("one of the two folders is the other one or is inside of it");

    Builds builds;
    std::array<int, 2> read{};
    std::vector<ObjectFinding> unreadable;
    size_t libraries = 0;
    for (const Builds::Side side : {Builds::Old, Builds::New}) {
        const Files files = filesIn(names[side]);
        libraries += files.libraries.size();
        for (const auto& [name, path] : files.objects) {
            try {
                builds.add(side, name, contentOf(path));
                ++read[side];
            } catch (const ObjectError& e) {
                unreadable.push_back({(side == Builds::Old ? "old " : "new ") + name, "", "", {e.what()}});
            }
        }
    }

    const std::string range = plain(names[0]) + " -> " + plain(names[1]);
    const auto print = [&](const char* heading, const std::vector<ObjectFinding>& list) {
        if (list.empty()) return;
        std::cout << "\n" << heading << " (" << list.size() << ")\n";
        const size_t limit = all ? list.size() : 20;
        for (size_t i = 0; i < list.size() && i < limit; ++i) {
            const ObjectFinding& f = list[i];
            std::cout << "  " << plain(f.title) << "\n";
            if (!f.oldFile.empty() || !f.newFile.empty())
                std::cout << "    " << plain(f.oldFile) << (!f.oldFile.empty() && !f.newFile.empty() && f.oldFile != f.newFile ? " -> " : "") << (f.oldFile != f.newFile ? plain(f.newFile) : "") << "\n";
            const size_t lines = all ? f.details.size() : 5;
            for (size_t k = 0; k < f.details.size() && k < lines; ++k) std::cout << "      " << plain(f.details[k]) << "\n";
            if (f.details.size() > lines) std::cout << "      " << f.details.size() - lines << " more, see --all\n";
        }
        if (list.size() > limit) std::cout << "  " << list.size() - limit << " more, see --all\n";
    };
    const auto end = [&](int code) {
        if (libraries > 0) std::cout << "\nNot read: " << count(static_cast<int>(libraries), "library file") << " (.a, .lib). Only object files count.\n";
        std::cout.flush();
        return std::cout ? code : kCannotTell;
    };
    if (read[Builds::Old] == 0 || read[Builds::New] == 0) {
        std::cout << "CANNOT TELL  " << range << "\n" << (unreadable.empty() ? "There are no object files in " : "No object file could be read in ") << plain(names[read[Builds::Old] == 0 ? 0 : 1]) << ".\n";
        print("Could not read", unreadable);
        return end(kCannotTell);
    }

    const ObjectReport r = builds.compare();
    const std::string pieces = count(r.functions, "function") + " and " + count(r.variables, "variable");
    int code = kSame;
    // What one side does not have can be in a file that could not be read.
    const bool certain = std::any_of(r.differences.begin(), r.differences.end(), [](const ObjectFinding& f) { return !f.oldFile.empty() && !f.newFile.empty(); });
    if (!unreadable.empty() && !certain) {
        std::cout << "CANNOT TELL  " << range << "\nSome object files could not be read." << (r.differences.empty() ? " The machine code in the others is the same.\n" : "\n");
        code = kCannotTell;
    } else if (r.differences.empty() && r.functions + r.variables == 0) {
        std::cout << "CANNOT TELL  " << range << "\nThere is no function and no variable in OLD.\n";
        code = kCannotTell;
    } else if (r.differences.empty()) {
        std::cout << "SAME  " << range << "\nThe machine code of " << pieces << " is the same. " << r.moved << " of them went to another object file.\n";
    } else {
        std::cout << "DIFFERENT  " << range << "\nOLD has " << pieces << ". " << r.moved << (r.moved == 1 ? " of them is" : " of them are") << " the same in another object file.\n"
                  << "This need not be a mistake. With optimization, a compiler can put a function into its\ncallers in one file and not in another. -O0 or /Od on both sides shows less of that.\n";
        code = kDifferent;
    }
    print("Could not read", unreadable);
    print("Differences", r.differences);
    if (r.followers > 0 && !r.differences.empty()) std::cout << "\n" << r.followers << " more " << (r.followers == 1 ? "is" : "are") << " the same, but " << (r.followers == 1 ? "uses" : "use") << " one of these.\n";
    print("The same but for line numbers, names of source files or the end of a variable", r.places);
    print("Inline functions that only one side has a copy of", r.notes);
    if (!r.compilers.empty()) {
        std::cout << "\nThe two sides come from different compilers\n";
        for (const std::string& c : r.compilers) std::cout << "  " << plain(c) << "\n";
    }
    return end(code);
}

}  // namespace rsmo
