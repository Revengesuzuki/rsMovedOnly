// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace rsmo {

struct ObjectFinding {
    std::string title;
    std::string oldFile, newFile;  // empty when that side does not have it
    std::vector<std::string> details;
};

struct ObjectReport {
    int functions = 0, variables = 0;  // of the old side
    int moved = 0;                     // functions and variables that are the same in another object file
    int followers = 0;                 // the same, but they use something that is not
    std::vector<ObjectFinding> differences;
    std::vector<ObjectFinding> places;  // only the number of a line or the name of a source file is another one
    std::vector<ObjectFinding> notes;   // inline functions that only one side has
    std::vector<std::string> compilers;  // of both sides, when they are not the same ones
};

// Two builds, one object file after the other. Nothing of a file is kept but what the comparison needs.
class Builds {
public:
    Builds();
    ~Builds();
    Builds(const Builds&) = delete;
    Builds& operator=(const Builds&) = delete;

    enum Side { Old, New };
    // name: for people, and to see what went to another file. Throws ObjectError, and then nothing of the file counts.
    void add(Side side, const std::string& name, std::string_view bytes);
    ObjectReport compare() const;

private:
    struct Inside;
    std::unique_ptr<Inside> inside_;
};

// The name without what a compiler adds to it: numbers behind a dot, and the mark that says that something is static.
std::string plainName(const std::string& name);

// Whether this text is the path of a C or C++ source file, maybe with the number of a line behind it.
bool namesSource(const std::string& text);

}  // namespace rsmo
