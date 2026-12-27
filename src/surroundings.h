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
    // The C and C++ files that have one of these words.
    std::function<std::vector<std::string>(const std::vector<std::string>& words)> withWords;
};

// Reads the changed files again when a #pragma pack or something like it in another file holds for them: when a header leaves it
// open, or includes one that does, or when a file has such a line in front of its #include of a changed header.
class HeaderPragmas {
public:
    using Files = std::vector<SourceFile>;

    HeaderPragmas(UnchangedFiles unchanged, const Files& before, const Files& after, PragmaMacros macros);
    // The headers that did not change and that only changed files include, directly or through others like them, with what holds at their start.
    std::map<std::string, Entered> apply(Files& files);
    // A header with its pieces, when this holds at its start. Its own lines, macros and headers count too.
    SourceFile read(const std::string& path, const std::string& text, Entered entered) const;

private:
    void load(const std::vector<std::string>& paths);
    void learnMacros(const Files& before, const Files& after);
    // Whether an unchanged file has an #include line with such a #pragma in force.
    bool wraps(const std::string& path);

    UnchangedFiles unchanged_;
    PragmaMacros macros_;
    std::set<std::string> changed_, speaking_;  // speaking_: unchanged files with such a #pragma
    std::set<std::string> moving_;              // changed headers that code went to or came from, by its names
    std::map<std::string, std::string> texts_;  // of unchanged files
    std::map<std::string, bool> open_;          // whether an unchanged header leaves something itself
    std::map<std::string, bool> wraps_;
    std::map<std::string, LeavingIncludes> leaving_;  // of the headers that apply gave an answer for
    bool rearranged_ = false;                   // an #include or a #pragma came, went or changed its place
    bool either_ = false;                       // on one side at least such a #pragma holds somewhere, so both sides have to answer
    std::optional<std::vector<FileLines>> lines_;
    std::vector<std::string> paths_;
    std::unordered_set<std::string> there_;  // the same
};

}  // namespace rsmo
