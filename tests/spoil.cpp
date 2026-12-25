// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Takes a clean move, spoils it in one spot at a time, and expects that no spoiled version gets a yes.
#include <iostream>

#include "test.h"

namespace {

const Files kBefore = {
    {"store.h", R"src(#ifndef STORE_H
#define STORE_H

#include <map>
#include <string>
#include "money.h"

namespace shop {

class Clerk;
extern int open_counters;

class Store {
public:
    explicit Store(std::string name);
    virtual ~Store() = default;
    int count(const std::string& item) const { return find(item) ? stock_.at(item) : 0; }
    bool sell(const std::string& item, int amount = 1);

private:
    bool find(const std::string& item) const;
    std::map<std::string, int> stock_;
    std::string name_{"unnamed"};
    static constexpr int kLimit = 0x20;
};

enum class Mood { calm, busy = 4 };

template <typename T>
T clamp(T v, T lo, T hi) {
    return v < lo ? lo : hi < v ? hi : v;
}

}  // namespace shop

#endif  // STORE_H
)src"},
    {"store.cpp", R"src(#include "store.h"

#include <cstdio>
#include <vendor/audit.h>

#define TRACE(x) std::printf("%s\n", x)

namespace shop {

using std::string;

int open_counters = 3;

namespace {
const char* const kRule = R"(no
refunds)";
}  // namespace

static bool is_open(int hour) {
    if (hour < 9 || hour >= 18) return false;
#ifdef HOLIDAY
    return hour != 13;
#else
    return !(hour == 12) && open_counters > 0;
#endif
}

Store::Store(std::string name) : name_(std::move(name)) {}

bool Store::find(const std::string& item) const { return stock_.count(item) != 0; }

bool Store::sell(const std::string& item, int amount) {
    TRACE("selling now");
    if (!find(item) || amount <= 0) return false;
    int& left = stock_[item];
    left -= amount;
    while (left < 0) left += kLimit;
    return is_open(10);
}

}  // namespace shop
)src"}};

const Files kAfter = {
    {"store.h", R"src(#ifndef STORE_H
#define STORE_H

#include <map>
#include <string>

namespace shop {

class Store {
public:
    bool sell(const std::string& item, int amount = 1);
    int count(const std::string& item) const;
    explicit Store(std::string name);
    virtual ~Store() = default;

private:
    std::map<std::string, int> stock_;
    std::string name_{"unnamed"};
    static constexpr int kLimit = 0x20;
    bool find(const std::string& item) const;
};

}  // namespace shop

#endif  // STORE_H
)src"},
    {"mood.h", R"src(#pragma once

#include "money.h"

namespace shop {

class Clerk;
enum class Mood { calm, busy = 4 };

template <typename T>
T clamp(T v, T lo, T hi) {
    return v < lo ? lo : hi < v ? hi : v;
}

}  // namespace shop
)src"},
    {"hours.h", R"src(#pragma once

namespace shop {

extern int open_counters;
bool is_open(int hour);

}  // namespace shop
)src"},
    {"hours.cpp", R"src(#include "hours.h"

namespace shop {

int open_counters = 3;

bool is_open(int hour) {
    if (hour < 9 || hour >= 18) return false;
#ifdef HOLIDAY
    return hour != 13;
#else
    return !(hour == 12) && open_counters > 0;
#endif
}

}  // namespace shop
)src"},
    {"store.cpp", R"src(#include "store.h"

#include <cstdio>
#include <vendor/audit.h>

#include "hours.h"

#define TRACE(x) std::printf("%s\n", x)

namespace shop {

using std::string;

namespace {
const char* const kRule = R"(no
refunds)";
}  // namespace

bool Store::find(const std::string& item) const { return stock_.count(item) != 0; }

int Store::count(const std::string& item) const { return find(item) ? stock_.at(item) : 0; }

bool Store::sell(const std::string& item, int amount) {
    TRACE("selling now");
    if (!find(item) || amount <= 0) return false;
    int& left = stock_[item];
    left -= amount;
    while (left < 0) left += kLimit;
    return is_open(10);
}

Store::Store(std::string name) : name_(std::move(name)) {}

}  // namespace shop
)src"}};

struct Spoiled {
    std::string text;
    std::string what;
};

// Spoilings that change nothing a compiler would see, or that are what a move looks like.
bool harmless(bool newSide, const std::string& what, const std::string& line) {
    if (what.rfind("doubled:", 0) == 0 && (line == "public:" || line == "private:" || line == "#pragma once")) return true;
    // Lines that only make names known. Without them the code is the same, or it does not compile.
    const bool names = line.rfind("#include", 0) == 0 || line == "#pragma once" || line == "class Clerk;" || line.rfind("extern int", 0) == 0 || line == "bool is_open(int hour);";
    if (names && what.rfind("removed:", 0) == 0) return true;
    // An old include may leave together with the code. The answer lists it.
    return !newSide && line.rfind("#include", 0) == 0;
}

bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool number(char c) { return c >= '0' && c <= '9'; }

std::vector<Spoiled> spoilings(const std::string& s, bool newSide) {
    std::vector<Spoiled> all;
    auto put = [&](size_t from, size_t to, const std::string& with, const std::string& what) {
        int line = 1;
        size_t start = 0;
        for (size_t i = 0; i < from; ++i)
            if (s[i] == '\n') ++line, start = i + 1;
        if (harmless(newSide, what, s.substr(start, s.find('\n', start) - start))) return;
        all.push_back({s.substr(0, from) + with + s.substr(to), "line " + std::to_string(line) + ": " + what});
    };
    const std::map<std::string, std::string> swaps = {{"<", ">"}, {">", "<"}, {"<=", "<"}, {">=", ">"}, {"==", "!="}, {"!=", "=="}, {"&&", "||"},
                                                      {"||", "&&"}, {"+=", "-="}, {"-=", "+="}, {"!", ""}, {"&", ""}, {"*", ""}, {"=", "+="}, {"~", ""}};
    for (size_t i = 0; i < s.size();) {
        if (s.compare(i, 2, "//") == 0) {
            while (i < s.size() && s[i] != '\n') ++i;
        } else if (letter(s[i])) {
            size_t j = i;
            while (j < s.size() && (letter(s[j]) || number(s[j]))) ++j;
            put(j, j, "x", "word " + s.substr(i, j - i));
            i = j;
        } else if (number(s[i])) {
            put(i, i, "1", "number");
            while (i < s.size() && (letter(s[i]) || number(s[i]))) ++i;
        } else if (s[i] == '"') {
            const size_t j = s.find('"', i + 1);
            put(i + 1, i + 1, " ", "space after quote");
            put(j, j, " ", "space before quote");
            i = j + 1;
        } else {
            for (size_t n : {size_t{2}, size_t{1}}) {
                auto it = swaps.find(s.substr(i, n));
                if (it == swaps.end()) {
                    if (n == 1) ++i;
                    continue;
                }
                if (s.compare(i, 2, "->") != 0) put(i, i + n, it->second, "operator " + it->first);
                i += n;
                break;
            }
        }
    }
    // every line: gone, twice, and with a statement before it
    for (size_t i = 0; i < s.size();) {
        size_t end = s.find('\n', i);
        if (end == std::string::npos) end = s.size();
        const std::string line = s.substr(i, end - i);
        if (!line.empty() && line.rfind("//", 0) != 0 && line.rfind("}  //", 0) != 0) {
            put(i, end, "", "removed: " + line);
            put(i, i, line + "\n", "doubled: " + line);
            put(i, i, "count_me();\n", "added before: " + line);
        }
        i = end + 1;
    }
    return all;
}

}  // namespace

TEST(the_clean_move_is_a_yes) {
    const rsmo::Report r = check(kBefore, kAfter);
    for (const rsmo::Finding& x : r.differences) std::cout << "  unexpected: " << x.title << "\n";
    for (const rsmo::Finding& x : r.unreadable) std::cout << "  unreadable: " << x.title << "\n";
    EXPECT(r.verdict == rsmo::Verdict::Yes);
    EXPECT(r.unreadable.empty());
}

TEST(no_spoiled_move_is_a_yes) {
    int tried = 0;
    for (const bool newSide : {true, false}) {
        const Files& target = newSide ? kAfter : kBefore;
        for (const auto& [path, text] : target) {
            for (const Spoiled& s : spoilings(text, newSide)) {
                Files changed = target;
                changed[path] = s.text;
                const rsmo::Report r = newSide ? check(kBefore, changed) : check(changed, kAfter);
                ++tried;
                const bool caught = r.verdict != rsmo::Verdict::Yes;
                if (!caught) std::cout << (newSide ? "new " : "old ") << path << " " << s.what << "\n";
                EXPECT(caught);
            }
        }
    }
    std::cout << tried << " spoiled versions tried\n";
}
