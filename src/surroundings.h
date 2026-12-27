// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "pieces.h"
#include "reach.h"

namespace rsmo {

// The files that did not change. They are the same on both sides, so each question comes once.
struct UnchangedFiles {
    bool partial = false;  // git would have to download them, so nobody asks
    std::function<std::vector<std::string>()> paths;
    std::function<std::vector<FileLines>()> lines;
    // The C and C++ files that have a #pragma with a state in them, and other files with one of these names that have one.
    std::function<std::vector<std::string>(const std::unordered_set<std::string>& names)> withPragmas;
    std::function<std::map<std::string, std::string>(const std::vector<std::string>& paths)> texts;
};

// Reads the changed files again when a #pragma pack or something like it in another file holds for them: when a header leaves it
// open, or includes one that does, or when a file has such a line in front of its #include of a changed header.
class HeaderPragmas {
public:
    using Files = std::vector<SourceFile>;

    HeaderPragmas(UnchangedFiles unchanged, const Files& before, const Files& after, PragmaMacros macros);
    void apply(Files& files);

private:
    void load(const std::vector<std::string>& paths);

    UnchangedFiles unchanged_;
    PragmaMacros macros_;
    std::set<std::string> changed_, speaking_;  // speaking_: unchanged files with such a #pragma
    std::set<std::string> moving_;              // changed headers that code went to or came from, by its names
    std::map<std::string, std::string> texts_;  // of unchanged files
    std::map<std::string, bool> open_;          // whether an unchanged header leaves something itself
    std::optional<std::vector<FileLines>> lines_;
    std::vector<std::string> paths_;
};

}  // namespace rsmo
