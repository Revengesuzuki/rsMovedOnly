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

// Whether a C or C++ file of a commit has this #include line. A partial clone would download every file, so it gets no answer.
std::optional<bool> hasInclude(const std::string& repo, const std::string& commit, const std::string& directive);

}  // namespace rsmo
