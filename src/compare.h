// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "pieces.h"

namespace rsmo {

struct Place {
    std::string file;
    int line = 0;
};

// One spot where the old and the new code differ.
struct Edit {
    Place oldAt, newAt;
    std::string oldLine, newLine;  // the source lines
    std::string oldCode, newCode;  // only the tokens that differ
};

struct Finding {
    std::string title;
    Place oldAt, newAt;  // line 0 when that side does not exist
    std::vector<Edit> edits;
};

enum class Verdict { Yes, No, CannotTell };

struct Report {
    Verdict verdict = Verdict::CannotTell;
    std::vector<Finding> differences;  // each one makes the answer No
    std::vector<Finding> unreadable;   // each one makes the answer CannotTell
    std::vector<Finding> adjusted;     // static, inline, X::, includes, declarations: accepted, but listed
    std::vector<Finding> notes;        // the code is the same, its surroundings may not be
    int pieces = 0;
    int moved = 0;
    int comments = 0;  // comments that differ between the two sides
};

// Says whether the new side of the repository holds a file that an #include with this name could mean.
using FileExists = std::function<bool(const std::string& name)>;

Report compare(const std::vector<SourceFile>& before, const std::vector<SourceFile>& after, const FileExists& exists = {});

}  // namespace rsmo
