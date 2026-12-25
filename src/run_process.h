// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <vector>

namespace rsmo {

struct ProcessResult {
    int status = -1;  // exit code, -1 when the program could not run
    std::string out;
};

// Runs a program directly, no shell in between. Its stderr goes to ours.
ProcessResult runProcess(const std::vector<std::string>& args, const std::string& input = {}, bool quiet = false);

}  // namespace rsmo
