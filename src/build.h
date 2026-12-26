// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <vector>

namespace rsmo {

struct Line {
    int number = 0;
    std::string text;
};

bool isBuildFile(const std::string& path);

// The lines of a text that contain a word.
std::vector<Line> linesWith(const std::string& text, const std::string& word);

// The if and else lines of a CMake file, a makefile or a meson.build, and which of them stand around a line.
class BuildConditions {
public:
    BuildConditions(const std::string& path, const std::string& text);
    bool known() const { return known_; }  // false for other files, and when the ifs do not add up
    // From the outer to the inner one. The else of an if comes after the if it belongs to.
    std::vector<Line> around(int line) const;
    bool isCondition(int line) const;

private:
    struct Block {
        std::vector<Line> branches;  // if, else if, else
        int end = 0;
    };
    std::vector<Block> blocks_;  // an outer one stands before the ones in it
    bool known_ = false;
};

}  // namespace rsmo
