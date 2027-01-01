// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "compare.h"
#include "git.h"

namespace rsmo {

// What the split needs from the command line program.
struct SplitTools {
    std::function<Report(const std::string& repo, const Change& change)> answer;  // the same answer that the program gives without split
    std::function<std::string(const std::string& text)> plain;                    // for names that come from the repository
    std::function<void(const char* heading, const std::vector<Finding>& list, bool all)> print;
};

// rsmovedonly split. Reads the repository and works in a temporary one of its own. Returns the exit code.
int splitCommand(const std::vector<std::string>& args, const SplitTools& tools);

}  // namespace rsmo
