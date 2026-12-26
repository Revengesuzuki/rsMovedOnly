// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "pieces.h"

namespace rsmo {

// a/b/../c.h   is   a/c.h
std::string plainPath(const std::string& path);

// The lines of a file that say which other files it reads and which macros it asks for.
struct FileLines {
    std::string path;
    std::vector<std::string> includes;  // names, without the brackets
    struct Ask {
        int line = 0;
        std::vector<std::string> names;  // of an #if, #ifdef, #ifndef or #elif line
    };
    std::vector<Ask> asks;
};

// Adds what one line of a file says, if it says something.
void addLine(FileLines& to, int number, const std::string& line);
FileLines linesOf(const std::string& path, const std::string& text);

// config.h.in and config.h.cmake are what a build step writes config.h from. Empty for other files.
std::string templateOf(const std::string& path);
inline constexpr const char* kTemplates[] = {".cmake.in", ".in", ".cmake", ".meson"};

// One line that defines a macro, or #undef. In a template #undef X and #cmakedefine X stand for a #define that the build may write.
struct Definition {
    std::string path;
    int line = 0;
    std::string name;
    std::string value;  // without comments
    bool undefines = false;
};
std::optional<Definition> definitionIn(const std::string& path, int number, const std::string& line);
std::vector<Definition> definitionsOf(const std::string& path, const std::string& text);

std::string includeName(const std::string& directive);

// Which #include lines leave a pragma open. A header can do that itself, or include another one that does.
class OpenPragmas {
public:
    // paths: all files that an #include can mean. texts: the ones that may leave something, the others leave nothing.
    OpenPragmas(const std::vector<std::string>& paths, std::map<std::string, std::string> texts, PragmaMacros macros);
    // A line that can mean two files which do not leave the same is left out.
    LeavingIncludes of(const SourceFile& file);

private:
    const Leaves& leftBy(const std::string& path);

    std::unordered_map<std::string, std::vector<std::string>> named_;  // last part -> paths
    std::map<std::string, std::string> texts_;
    PragmaMacros macros_;
    std::map<std::string, Leaves> known_;
};

// Who includes whom. Nothing knows the include paths of the build, so a name can mean every file with this end, unless
// there is one next to the file that asks. Conditions around an #include do not count.
class IncludeGraph {
public:
    explicit IncludeGraph(const std::vector<const FileLines*>& files);
    // The files that read one of these, directly or through others, and these themselves. A name with more than one meaning
    // counts only when sure is false.
    std::vector<char> reading(const std::set<std::string>& paths, bool sure) const;
    std::vector<char> readBy(const std::set<std::string>& paths) const;  // the other way round: all that these can read, and they themselves
    bool isRoot(size_t file) const;  // a compiler starts with it, or nobody includes it
    std::optional<size_t> find(const std::string& path) const;
    const FileLines& file(size_t i) const { return *files_[i]; }
    size_t size() const { return files_.size(); }

private:
    std::vector<const FileLines*> files_;
    std::unordered_map<std::string, size_t> index_;  // path -> file
    struct Reader {
        size_t file;
        bool sure;
    };
    std::vector<std::vector<Reader>> readers_;       // file -> the files with an #include of it
};

}  // namespace rsmo
