// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "reach.h"

namespace rsmo {

struct GitError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct ChangedFile {
    std::string path;
    bool hasOld = false, hasNew = false;
    std::string oldText, newText;
};

struct Change {
    std::string base, head;            // full commit ids
    std::string baseName, headName;    // for people, when these are commits that only this program has
    std::vector<ChangedFile> sources;  // C and C++ files
    std::vector<std::string> others;   // changed files this tool does not read
    int commonAncestors = 1;           // more than one when the two sides were merged into each other
};

// Throws with a reason when git is not there, or when this is no repository.
void needGit();
void needRepository(const std::string& repo);

// BASE -> HEAD for the report.
std::string rangeOf(const Change& change, const std::function<std::string(const std::string& text)>& plain);

bool isSourcePath(const std::string& path);

// direct: compare the two commits as they are, without going back to their common ancestor.
Change readChange(const std::string& repo, const std::string& base, const std::string& head, bool direct);

// Nothing when the file is not there.
std::string readFile(const std::string& repo, const std::string& commit, const std::string& path);

// Whether git would have to download files that somebody asks for.
bool isPartial(const std::string& repo);

// Every path of a commit.
std::vector<std::string> listFiles(const std::string& repo, const std::string& commit);

// Path -> the id of its text, for a link nothing.
std::unordered_map<std::string, std::string> textIds(const std::string& repo, const std::string& commit);

struct TextFile {
    std::string path, text;
};

// The files of a commit that have one of these words. Nothing in a partial clone, because git would download all files for it.
std::optional<std::vector<TextFile>> filesWithWords(const std::string& repo, const std::string& commit, const std::vector<std::string>& words);

// The headers of a commit with _Pragma or __pragma in them. Nothing in a partial clone.
std::vector<TextFile> headersWithPragmas(const std::string& repo, const std::string& commit);

// The C and C++ files of a commit that have a #pragma with a state in them, like pack, and other files with one of these names
// that do. Nothing in a partial clone.
std::vector<std::string> withStatePragmas(const std::string& repo, const std::string& commit, const std::unordered_set<std::string>& names);

// These files of a commit, read in one go.
std::vector<TextFile> readFiles(const std::string& repo, const std::string& commit, const std::vector<std::string>& paths);

// The #include and #if lines of all C and C++ files of a commit. Nothing in a partial clone.
std::optional<std::vector<FileLines>> directivesOf(const std::string& repo, const std::string& commit);

// The lines of a commit that define or undefine one of these macros, in C and C++ files and in templates like config.h.in. Nothing in a partial clone.
std::vector<Definition> definitionsIn(const std::string& repo, const std::string& commit, const std::vector<std::string>& names);

// Whether a C or C++ file of a commit has an #include or @import line.
class Includes {
public:
    // near: changed files. In a partial clone only the files next to them are read, because git would download all others.
    Includes(std::string repo, std::string commit, std::vector<std::string> near);
    std::optional<bool> has(const std::string& directive);  // nothing when a partial clone has it in none of the files it could read
    std::vector<std::string> ofLibrary(const std::string& library);  // the names that start with it, see libraryBefore in compare.h
    int filesRead() const { return static_cast<int>(read_); }

private:
    void readAll();
    void sortFiles();
    bool readMore(size_t most);

    std::string repo_, commit_;
    std::vector<std::string> near_;
    std::string remote_;              // where a partial clone gets its files from, empty for a full clone
    std::vector<std::string> ids_;    // all C and C++ files, the ones next to the changed ones first
    std::vector<std::string> texts_;  // the first read_ of them, each text once
    size_t read_ = 0;
    std::optional<std::unordered_set<std::string>> all_;  // of a full clone: each name that some file includes, with its brackets, and @NAME; for modules
    bool ready_ = false;
    bool stuck_ = false;  // there was nothing more, or no way to get it, so nobody has to ask again
};

}  // namespace rsmo
