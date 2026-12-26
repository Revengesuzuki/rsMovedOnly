// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "build.h"

#include <algorithm>
#include <sstream>

namespace rsmo {

namespace {

enum class Kind { Other, CMake, Make, Meson };

std::string nameOf(const std::string& path) { return path.substr(path.rfind('/') + 1); }

Kind kindOf(const std::string& path) {
    const std::string name = nameOf(path);
    if (name == "CMakeLists.txt" || name.ends_with(".cmake")) return Kind::CMake;
    if (name == "meson.build") return Kind::Meson;
    if (name.starts_with("Makefile") || name.starts_with("makefile") || name == "GNUmakefile" || name == "Kbuild" || name.ends_with(".mk") || name.ends_with(".mk.inc") || name.ends_with(".am")) return Kind::Make;
    return Kind::Other;
}

bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

std::string trimmed(const std::string& line) {
    const size_t from = line.find_first_not_of(" \t\r");
    return from == std::string::npos ? std::string() : line.substr(from, line.find_last_not_of(" \t\r") - from + 1);
}

std::string withoutComment(const std::string& line) {
    char quote = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        if (quote) quote = line[i] == quote ? '\0' : quote;
        else if (line[i] == '"' || line[i] == '\'') quote = line[i];
        else if (line[i] == '#' && (i == 0 || blank(line[i - 1]))) return line.substr(0, i);
    }
    return line;
}

// The first word of a line in small letters, with the dot of BSD make. Nothing when more than blanks or a bracket is behind it.
std::string firstWord(const std::string& line, Kind kind) {
    size_t i = 0;
    std::string word;
    while (i < line.size() && blank(line[i])) ++i;
    if (kind == Kind::Make && i < line.size() && line[i] == '.') {
        word = ".";
        for (++i; i < line.size() && blank(line[i]);) ++i;
    }
    for (; i < line.size() && ((line[i] >= 'a' && line[i] <= 'z') || (kind == Kind::CMake && line[i] >= 'A' && line[i] <= 'Z')); ++i) word += static_cast<char>(line[i] | 32);
    if (kind == Kind::CMake) {
        while (i < line.size() && blank(line[i])) ++i;
        return i < line.size() && line[i] == '(' ? word : std::string();
    }
    return i == line.size() || blank(line[i]) || line[i] == '(' ? word : std::string();
}

int openBrackets(const std::string& text) { return static_cast<int>(std::count(text.begin(), text.end(), '(') - std::count(text.begin(), text.end(), ')')); }

}  // namespace

bool isBuildFile(const std::string& path) {
    if (kindOf(path) != Kind::Other) return true;
    const std::string name = nameOf(path);
    const auto ends = [&](const char* end) { return name.ends_with(end); };
    return name.starts_with("BUILD") || name == "SConscript" || name.starts_with("files") || ends(".gn") || ends(".gni") || ends(".bzl") || ends(".pro") || ends(".pri");
}

std::vector<Line> linesWith(const std::string& text, const std::string& word) {
    std::vector<Line> found;
    std::istringstream lines(text);
    std::string line;
    const auto part = [](char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    for (int number = 1; std::getline(lines, line); ++number)
        for (size_t at = line.find(word); at != std::string::npos; at = line.find(word, at + 1)) {
            const size_t end = at + word.size();
            if ((at > 0 && part(line[at - 1])) || (end < line.size() && part(line[end]))) continue;
            found.push_back({number, trimmed(line)});
            break;
        }
    return found;
}

BuildConditions::BuildConditions(const std::string& path, const std::string& text) {
    const Kind kind = kindOf(path);
    if (kind == Kind::Other) return;
    std::istringstream lines(text);
    std::vector<size_t> open;
    bool goesOn = false;  // the line before ended in a backslash
    std::string line;
    for (int number = 1; std::getline(lines, line); ++number) {
        const bool inside = goesOn;
        const std::string whole = trimmed(line);
        goesOn = kind == Kind::Make && whole.ends_with("\\");
        if (kind == Kind::Make && (inside || line[0] == '\t')) continue;  // a tab stands before shell code
        const std::string word = firstWord(line, kind);
        const std::string plain = word.starts_with('.') ? word.substr(1) : word;
        const bool starts = plain == "if" ? kind != Kind::Make || word[0] == '.' || line[0] == 'i'  // automake has it at the start of a line
                                          : kind == Kind::Make && plain.starts_with("if") && (plain == "ifdef" || plain == "ifndef" || (word[0] == '.' ? plain == "ifmake" || plain == "ifnmake" : plain == "ifeq" || plain == "ifneq"));
        const bool ends = plain == "endif";
        const bool branches = plain == "else" || (kind == Kind::CMake ? plain == "elseif" : (kind == Kind::Meson || word[0] == '.') && plain.starts_with("elif"));
        if (!starts && !ends && !branches) continue;
        Line shown{number, trimmed(withoutComment(line))};
        while (kind == Kind::CMake && openBrackets(shown.text) > 0) {
            if (!std::getline(lines, line)) return;
            ++number;
            const std::string more = trimmed(withoutComment(line));
            shown.text += (more.empty() || more[0] == ')' ? "" : " ") + more;
        }
        if (starts) {
            open.push_back(blocks_.size());
            blocks_.push_back({{std::move(shown)}, 0});
            continue;
        }
        if (open.empty()) return;
        Block& block = blocks_[open.back()];
        if (branches) {
            block.branches.push_back(std::move(shown));
        } else {
            block.end = number;
            open.pop_back();
        }
    }
    known_ = open.empty();
}

std::vector<Line> BuildConditions::around(int line) const {
    std::vector<Line> found;
    for (const Block& block : blocks_)
        for (const Line& branch : block.branches)
            if (branch.number < line && line < block.end) found.push_back(branch);
    return found;
}

bool BuildConditions::isCondition(int line) const {
    return std::any_of(blocks_.begin(), blocks_.end(), [&](const Block& block) { return std::any_of(block.branches.begin(), block.branches.end(), [&](const Line& branch) { return branch.number == line; }); });
}

}  // namespace rsmo
