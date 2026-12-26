// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace rsmo {

// Every distinct token text gets one number, so pieces compare as integers.
int intern(std::string_view text);
const std::string& textOf(int id);

struct Token {
    int id = 0;
    int line = 0;
    bool gap = false;  // white space or a comment before it
    const std::string& text() const { return textOf(id); }
};

struct LexResult {
    std::vector<Token> tokens;  // a preprocessor line is one token that starts with '#'
    std::vector<std::string> comments;
    std::string error;  // empty when the whole file was read
    int errorLine = 0;
};

LexResult lex(std::string_view source);

// The words of the preprocessor line at the start of this text. '#' is a word like others here.
LexResult lexDirective(std::string_view source);

bool isWord(std::string_view text);       // identifier or keyword
bool isDirective(std::string_view text);  // '#' followed by something other than '#'
bool isShouting(std::string_view text);   // looks like a macro: FOO_BAR2

}  // namespace rsmo
