// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "pieces.h"

namespace rsmo {

// Tokens [a0, a1) of one list stand where tokens [b0, b1) of the other one are.
struct Run {
    size_t a0 = 0, a1 = 0, b0 = 0, b1 = 0;
};

std::vector<Run> differences(const Ids& a, const Ids& b);

// For reading: joins runs that have only one or two equal tokens between them.
std::vector<Run> tidy(std::vector<Run> runs);

size_t runTokens(const std::vector<Run>& runs);  // how many tokens the runs cover, both sides

// Where a smaller piece of code came from inside a bigger one.
struct Part {
    bool found = false;
    size_t from = 0, to = 0;  // tokens [from, to) of the big list
    std::vector<Run> runs;    // what differs between that range and the small list
};

Part findPart(const Ids& big, const Ids& small);

}  // namespace rsmo
