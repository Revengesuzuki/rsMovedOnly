// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "object.h"

namespace rsmo {

// One instruction, as far as the comparison needs it: where its numbers are, and where it goes.
struct Instruction {
    int size = 0;
    int opcodeAt = 0;  // behind the prefixes
    // Numbers in it, size 0 when there is none. On ARM they are not whole bytes, and both are 0.
    int offsetAt = 0, offsetSize = 0;        // the one that is added to an address
    int immediateAt = 0, immediateSize = 0;  // the one that is used as it is
    bool nothing = false;                    // it only fills space
    bool call = false;
    bool jump = false;                       // goes to a place that is written in it, or names one in its own neighbourhood
    // The place that it names, counted from its own start. For a jump, a call and an address relative to the instruction.
    std::optional<int64_t> target;
    bool loadsNumber = false;                // puts a number that is written in it into a register, and does nothing else
    uint32_t number = 0;
};

// The instruction at the start of these bytes, or nothing when there is none.
std::optional<Instruction> decode(Machine machine, std::string_view bytes);

// The same instruction without the place that it goes to, and a short and a long jump look the same.
std::string withoutTarget(Machine machine, std::string_view bytes, const Instruction& i);

}  // namespace rsmo
