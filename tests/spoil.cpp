// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Takes a clean move, spoils it in one spot at a time, and expects that no spoiled version gets a yes.
#include <algorithm>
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

// The same for lines that are easy to take for something else: objects that look like declarations, macros, members that only name things.
const Files kOddBefore = {
    {"panel.h", R"src(#pragma once

#include "base.h"

#pragma pack(push, 1)
struct Wire {
    char kind;
    int size;
};
#pragma pack(pop)

class Panel : public Base {
    Q_OBJECT
public:
    using Base::show;
    using Row = int;
    void draw();
};

class Dial : public Base {
    Q_OBJECT
public:
    void turn();
};
)src"},
    {"panel.cpp", R"src(#include "panel.h"

#ifdef WIDE
typedef long Cell;
#else
typedef short Cell;
#endif

static Registrar panel(&make_panel);
static Registrar dial(make_dial(), "dial");
static Watcher watch(loop.main);
EXPORT_PLUGIN(panel);

void Panel::draw() { paint(sizeof(Cell)); }

void Dial::turn() { paint(sizeof(Cell) + 1); }
)src"},
    {"dial.h", "#pragma once\n"}};

const Files kOddAfter = {
    {"panel.h", R"src(#pragma once

#include "base.h"

#pragma pack(push, 1)
struct Wire {
    char kind;
    int size;
};
#pragma pack(pop)

class Panel : public Base {
    Q_OBJECT
public:
    using Base::show;
    using Row = int;
    void draw();
};
)src"},
    {"dial.h", R"src(#pragma once

#include "base.h"

class Dial : public Base {
    Q_OBJECT
public:
    void turn();
};
)src"},
    {"panel.cpp", R"src(#include "panel.h"

#ifdef WIDE
typedef long Cell;
#else
typedef short Cell;
#endif

static Registrar panel(&make_panel);
static Watcher watch(loop.main);
EXPORT_PLUGIN(panel);

void Panel::draw() { paint(sizeof(Cell)); }
)src"},
    {"dial.cpp", R"src(#include "dial.h"

#ifdef WIDE
typedef long Cell;
#else
typedef short Cell;
#endif

static Registrar dial(make_dial(), "dial");

void Dial::turn() { paint(sizeof(Cell) + 1); }
)src"}};

struct Spoiled {
    std::string text;
    std::string what;
};

// Spoilings that change nothing a compiler would see, or that are what a move looks like.
bool harmless(bool newSide, const std::string& what, const std::string& line) {
    if (what.rfind("doubled:", 0) == 0 && line.rfind("#include <", 0) == 0 && line.find('/') == std::string::npos) return true;  // of the language
    if (what.rfind("doubled:", 0) == 0 && (line.rfind("typedef", 0) == 0 || line == "public:" || line == "private:" || line == "#pragma once" || line.rfind("#include \"", 0) == 0)) return true;
    // Lines that only make names known. Without them the code is the same, or it does not compile.
    const bool names = line.rfind("#include", 0) == 0 || line == "#pragma once" || line == "class Clerk;" || line.rfind("extern int", 0) == 0 || line == "bool is_open(int hour);" || line.rfind("typedef", 0) == 0;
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

// Every line once more, at the top and at the end of every file.
std::vector<std::pair<Files, std::string>> copies(const Files& all, bool newSide) {
    std::vector<std::pair<Files, std::string>> found;
    for (const auto& [from, text] : all)
        for (size_t i = 0; i < text.size();) {
            const size_t end = std::min(text.find('\n', i), text.size());
            const std::string line = text.substr(i, end - i);
            i = end + 1;
            // Lines that make a name known, or that stand for nothing outside of a class.
            const bool names = line.rfind("using std", 0) == 0 || line.rfind("#define TRACE", 0) == 0 || line == "public:" || line == "private:";
            if (line.empty() || line.rfind("//", 0) == 0 || names || (line.rfind("typedef", 0) != 0 && harmless(newSide, "removed:", line))) continue;
            for (const auto& [to, old] : all)
                for (const bool top : {true, false}) {
                    if (newSide && top && to == "dial.cpp" && line == "EXPORT_PLUGIN(panel);") continue;  // a yes that asks to look at it
                    if (!newSide && to == "panel.cpp" && line == "    using Base::show;") continue;            // nobody used it there
                    Files changed = all;
                    changed[to] = top ? line + "\n" + old : old + line + "\n";
                    found.push_back({std::move(changed), from + " to the " + (top ? "top" : "end") + " of " + to + ": " + line});
                }
        }
    return found;
}

int tried = 0;

void expectCaught(const Files& before, const Files& after, const std::string& what) {
    ++tried;
    const bool caught = check(before, after).verdict != rsmo::Verdict::Yes;
    if (!caught) std::cout << what << "\n";
    EXPECT(caught);
}

struct Move {
    const Files& before;
    const Files& after;
};
const Move kMoves[] = {{kBefore, kAfter}, {kOddBefore, kOddAfter}};

}  // namespace

TEST(the_clean_move_is_a_yes) {
    for (const auto& [before, after] : kMoves) {
        const rsmo::Report r = check(before, after);
        for (const rsmo::Finding& x : r.differences) std::cout << "  unexpected: " << x.title << "\n";
        for (const rsmo::Finding& x : r.unreadable) std::cout << "  unreadable: " << x.title << "\n";
        EXPECT(r.verdict == rsmo::Verdict::Yes);
        EXPECT(r.unreadable.empty());
    }
}

TEST(no_spoiled_move_is_a_yes) {
    tried = 0;
    for (const auto& [before, after] : kMoves)
        for (const bool newSide : {true, false}) {
            const Files& target = newSide ? after : before;
            for (const auto& [path, text] : target)
                for (const Spoiled& s : spoilings(text, newSide)) {
                    Files changed = target;
                    changed[path] = s.text;
                    expectCaught(newSide ? before : changed, newSide ? changed : after, (newSide ? "new " : "old ") + path + " " + s.what);
                }
        }
    std::cout << tried << " spoiled versions tried\n";
}

TEST(no_second_copy_of_a_line_is_a_yes) {
    tried = 0;
    for (const auto& [before, after] : kMoves) {
        for (const auto& [changed, what] : copies(after, true)) expectCaught(before, changed, "new " + what);
        for (const auto& [changed, what] : copies(before, false)) expectCaught(changed, after, "old " + what);
    }
    std::cout << tried << " second copies tried\n";
}

// The reader may stop at such a character, or read over it. The file is the same on both sides, apart from one spot behind it.
TEST(no_change_behind_an_odd_character_is_a_yes) {
    tried = 0;
    const std::string code = "int odd(int a) {\n    return a < 4 ? a : 5;\n}\nstatic Registrar r(\"odd\");\n";
    const std::vector<std::string> odd = {"`", "@", "@ x", "\\", "\\ x", "?", "'", "\"", "#", "$", "\x01", "\x1a", "\x7f", "\xff", "\xc2\xa0", "\xe2\x80\xa8", std::string(1, '\0'), "// a\r", "// a\r\r", "/* a\r*/", "R\"", "R\"(\")\"", "%:"};
    for (const std::string& c : odd)
        for (const std::string& start : {c + "\n", c, "int before = " + c + ";\n", "#define ODD " + c + "\n", "#error " + c + "\n", "#if 0\n" + c + "\n#endif\n", "#ifdef ODD\n" + c + "\n#endif\n", "void f() { " + c + " }\n"}) {
            const auto with = [&](const std::string& text) { return Files{{"odd.cpp", start + text}, {"a.cpp", "int a;\n"}}; };
            EXPECT(check(with(code), with(code)).verdict == rsmo::Verdict::Yes);
            for (const Spoiled& s : spoilings(code, true)) expectCaught(with(code), with(s.text), "behind " + start + ": " + s.what);
        }
    std::cout << tried << " changes tried\n";
}
