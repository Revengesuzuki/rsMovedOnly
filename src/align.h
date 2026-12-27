// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "pieces.h"

namespace rsmo {

// Tokens [a0, a1) of one list stand where tokens [b0, b1) of the other one are.
struct Run {
    size_t a0 = 0, a1 = 0, b0 = 0, b1 = 0;
};

// Adds to work how long it took, in cells of its table.
std::vector<Run> differences(const Ids& a, const Ids& b, size_t* work = nullptr);

// For reading: joins runs that have only one or two equal tokens between them.
std::vector<Run> tidy(std::vector<Run> runs);

size_t runTokens(const std::vector<Run>& runs);  // how many tokens the runs cover, both sides

// Where a smaller piece of code came from inside a bigger one.
struct Part {
    bool found = false;
    size_t from = 0, to = 0;  // tokens [from, to) of the big list
    std::vector<Run> runs;    // what differs between that range and the small list
};

Part findPart(const Ids& big, const Ids& small, size_t* work = nullptr);

// Says for which of many small pieces findPart has a chance, in one go over the big one.
class PartIndex {
public:
    void add(int name, const Ids& small);
    std::vector<int> candidates(const Ids& big) const;  // in the order they came in

private:
    struct Small {
        int name;
        size_t wanted;
    };
    std::vector<Small> smalls_;
    std::unordered_map<std::uint64_t, std::vector<size_t>> grams_;  // -> smalls_, each once
};

}  // namespace rsmo
