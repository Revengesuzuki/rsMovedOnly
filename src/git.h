// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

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
    std::vector<ChangedFile> sources;  // C and C++ files
    std::vector<std::string> others;   // changed files this tool does not read
    int commonAncestors = 1;           // more than one when the two sides were merged into each other
};

bool isSourcePath(const std::string& path);

// direct: compare the two commits as they are, without going back to their common ancestor.
Change readChange(const std::string& repo, const std::string& base, const std::string& head, bool direct);

// The lines of a file that contain a word. Nothing when the file is not there.
struct Line {
    int number = 0;
    std::string text;
};
std::vector<Line> linesWith(const std::string& repo, const std::string& commit, const std::string& path, const std::string& word);

// Every path of a commit.
std::vector<std::string> listFiles(const std::string& repo, const std::string& commit);

// Whether a C or C++ file of a commit has an #include line.
class Includes {
public:
    // near: changed files. In a partial clone only the files next to them are read, because git would download all others.
    Includes(std::string repo, std::string commit, std::vector<std::string> near);
    std::optional<bool> has(const std::string& directive);  // nothing when a partial clone has it in none of the files it could read
    int filesRead() const { return static_cast<int>(read_); }

private:
    void sortFiles();
    bool readMore(size_t most);

    std::string repo_, commit_;
    std::vector<std::string> near_;
    std::string remote_;              // where a partial clone gets its files from, empty for a full clone
    std::vector<std::string> ids_;    // all C and C++ files, the ones next to the changed ones first
    std::vector<std::string> texts_;  // the first read_ of them, each text once
    size_t read_ = 0;
    bool ready_ = false;
};

}  // namespace rsmo
