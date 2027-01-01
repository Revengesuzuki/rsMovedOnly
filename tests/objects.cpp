// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
//
// rsmovedonly objects, on object files that are written here byte by byte. So all three formats are tested on every system.
#include "objects.h"

#include <algorithm>
#include <cstdint>

#include "machine.h"
#include "object.h"
#include "test.h"

namespace {

void put(std::string& out, uint64_t n, int bytes) {
    for (int i = 0; i < bytes; ++i) out += i < 8 ? static_cast<char>(n >> (i * 8) & 255) : '\0';
}

std::string hex(const std::string& text) {
    std::string out;
    int digits = 0, value = 0;
    for (const char c : text) {
        if (c == ' ') continue;
        value = value * 16 + (c <= '9' ? c - '0' : c - 'a' + 10);
        if (++digits % 2 == 0) {
            out += static_cast<char>(value);
            value = 0;
        }
    }
    return out;
}

enum Format { Elf, Coff, Macho };
enum What { Call, Address, Absolute,  // e8 rel32, an address relative to the instruction, eight bytes in data
            Page = 275, Low = 277, TablePage = 311, TableLow = 312 };  // both halves of an address, and of a place in the table of the linker. ELF for ARM, the number is the one in the file

struct Fill {
    uint64_t at;
    What what;
    std::string symbol;
    int64_t add = 0;
};
struct Part {  // a function, a variable or a text
    std::string name;
    std::string bytes;
    std::vector<Fill> fills;
    bool local = false;
    enum { Function, Constant, Variable } kind = Function;
    bool weak = false;       // not for COFF, it needs a section for each one there
    bool perThread = false;  // ELF, and it counts for all variables of the file
};

std::string padded(std::string text, size_t size) {
    text.resize(size);
    return text;
}

// All functions in one section, constants in one and variables in one.
std::string make(Format format, const std::vector<Part>& parts) {
    struct Section {
        std::string bytes;
        std::vector<Fill> fills;
    } sections[3];
    struct Symbol {
        std::string name;
        int section = -1;
        uint64_t at = 0, size = 0;
        bool local = false, weak = false;
    };
    std::vector<Symbol> symbols;
    for (const bool local : {true, false})
        for (const Part& p : parts) {
            if (p.local != local) continue;
            Section& s = sections[p.kind];
            while (s.bytes.size() % 8 != 0) s.bytes += p.kind == Part::Function ? '\x90' : '\0';
            symbols.push_back({p.name, p.kind, s.bytes.size(), p.bytes.size(), local, p.weak});
            for (Fill f : p.fills) {
                f.at += s.bytes.size();
                s.fills.push_back(f);
            }
            s.bytes += p.bytes;
        }
    const auto numberOf = [&](const std::string& name) {
        for (size_t i = 0; i < symbols.size(); ++i)
            if (symbols[i].name == name) return i;
        symbols.push_back({name});
        return symbols.size() - 1;
    };
    for (Section& s : sections)
        for (const Fill& f : s.fills) numberOf(f.symbol);

    std::string out, names(1, '\0');
    const auto nameAt = [&](const std::string& name) {
        const size_t at = names.size();
        names += name + '\0';
        return at;
    };
    if (format == Elf) {
        // nothing, three sections, their addresses, symbols, names
        std::string body, headers(64, '\0');
        const auto section = [&](const std::string& name, uint32_t type, uint64_t flags, const std::string& bytes, uint32_t link, uint32_t info, uint64_t each) {
            put(headers, nameAt(name), 4);
            put(headers, type, 4);
            put(headers, flags, 8);
            put(headers, 0, 8);
            put(headers, 64 + body.size(), 8);
            put(headers, bytes.size(), 8);
            put(headers, link, 4);
            put(headers, info, 4);
            put(headers, 8, 8);
            put(headers, each, 8);
            body += bytes;
        };
        section(".text", 1, 6, sections[0].bytes, 0, 0, 0);
        section(".rodata", 1, 2, sections[1].bytes, 0, 0, 0);
        section(".data", 1, std::any_of(parts.begin(), parts.end(), [](const Part& p) { return p.perThread; }) ? 0x403 : 3, sections[2].bytes, 0, 0, 0);
        for (int k = 0; k < 3; ++k) {
            std::string fills;
            for (const Fill& f : sections[k].fills) {
                put(fills, f.at, 8);
                put(fills, f.what >= Page ? static_cast<uint32_t>(f.what) : f.what == Call ? 4 : f.what == Address ? 2 : 1, 4);
                put(fills, numberOf(f.symbol) + 1, 4);
                put(fills, static_cast<uint64_t>(f.what >= Absolute ? f.add : f.add - 4), 8);
            }
            section(".rela", 4, 0, fills, 7, static_cast<uint32_t>(k + 1), 24);
        }
        std::string table(24, '\0');
        uint32_t locals = 1;
        for (const Symbol& s : symbols) {
            put(table, nameAt(s.name), 4);
            put(table, (s.local ? 0u : s.weak ? 32u : 16u) + (s.section == 0 ? 2u : s.section > 0 ? 1u : 0u), 1);
            put(table, 0, 1);
            put(table, static_cast<uint64_t>(s.section + 1), 2);
            put(table, s.at, 8);
            put(table, s.size, 8);
            if (s.local) ++locals;
        }
        section(".symtab", 2, 0, table, 8, locals, 24);
        const size_t own = nameAt(".strtab");
        put(headers, own, 4);
        put(headers, 3, 4);
        put(headers, 0, 16);
        put(headers, 64 + body.size(), 8);
        put(headers, names.size(), 8);
        put(headers, 0, 8);
        put(headers, 1, 8);
        put(headers, 0, 8);
        body += names;
        const bool arm = std::any_of(parts.begin(), parts.end(), [](const Part& p) { return !p.fills.empty() && p.fills[0].what >= Page; });
        out = hex(std::string("7f454c46020101000000000000000000 0100 ") + (arm ? "b700" : "3e00") + " 01000000 0000000000000000 0000000000000000");
        put(out, 64 + body.size(), 8);
        out += hex("00000000 4000 0000 0000 4000 0900 0800");
        return out + body + headers;
    }
    if (format == Coff) {
        std::string body, headers;
        const uint32_t flags[3] = {0x60500020, 0x40400040, 0xc0400040};
        const char* const titles[3] = {".text", ".rdata", ".data"};
        const size_t start = 20 + 3 * 40;
        for (int k = 0; k < 3; ++k) {
            Section& s = sections[k];
            for (const Fill& f : s.fills)
                for (int i = 0; i < (f.what == Absolute ? 8 : 4); ++i) s.bytes[static_cast<size_t>(f.at) + static_cast<size_t>(i)] = static_cast<char>(static_cast<uint64_t>(f.add) >> (i * 8) & 255);
            std::string fills;
            for (const Fill& f : s.fills) {
                put(fills, f.at, 4);
                put(fills, numberOf(f.symbol), 4);
                put(fills, f.what == Absolute ? 1 : 4, 2);
            }
            headers += padded(titles[k], 8);
            put(headers, 0, 8);
            put(headers, s.bytes.size(), 4);
            put(headers, start + body.size(), 4);
            put(headers, start + body.size() + s.bytes.size(), 4);
            put(headers, 0, 4);
            put(headers, s.fills.size(), 2);
            put(headers, 0, 2);
            put(headers, flags[k], 4);
            body += s.bytes + fills;
        }
        std::string table;
        names.clear();
        for (const Symbol& s : symbols) {
            put(table, 0, 4);
            put(table, nameAt(s.name) + 4, 4);
            put(table, s.at, 4);
            put(table, static_cast<uint64_t>(s.section + 1), 2);
            put(table, s.section == 0 ? 0x20 : 0, 2);
            put(table, s.local ? 3 : 2, 1);
            put(table, 0, 1);
        }
        put(out, 0x8664, 2);
        put(out, 3, 2);
        put(out, 0, 4);
        put(out, start + body.size(), 4);
        put(out, symbols.size(), 4);
        put(out, 0, 4);
        out += headers + body + table;
        put(out, names.size() + 4, 4);
        return out + names;
    }
    // One segment with three sections, then the symbols
    const size_t start = 32 + 72 + 3 * 80 + 24;
    std::string body, headers, fills;
    uint64_t address = 0;
    const uint32_t flags[3] = {0x80000400, 0, 0};
    const char* const titles[3][2] = {{"__text", "__TEXT"}, {"__const", "__TEXT"}, {"__data", "__DATA"}};
    size_t all = 0;
    uint64_t addresses[3];
    for (int k = 0; k < 3; ++k) {
        addresses[k] = all;
        all += sections[k].bytes.size();
        while (all % 8 != 0) ++all;
    }
    for (int k = 0; k < 3; ++k) {
        Section& s = sections[k];
        const size_t fillsAt = start + all + fills.size();
        for (const Fill& f : s.fills) {
            for (int i = 0; i < (f.what == Absolute ? 8 : 4); ++i) s.bytes[static_cast<size_t>(f.at) + static_cast<size_t>(i)] = static_cast<char>(static_cast<uint64_t>(f.add) >> (i * 8) & 255);
            put(fills, f.at, 4);
            put(fills, numberOf(f.symbol) | (f.what == Absolute ? 0x0e000000u : f.what == Call ? 0x2d000000u : 0x1d000000u), 4);
        }
        address = addresses[k];
        headers += padded(titles[k][0], 16) + padded(titles[k][1], 16);
        put(headers, address, 8);
        put(headers, s.bytes.size(), 8);
        put(headers, start + address, 4);
        put(headers, 3, 4);
        put(headers, fillsAt, 4);
        put(headers, s.fills.size(), 4);
        put(headers, flags[k], 4);
        put(headers, 0, 12);
        body.resize(address);
        body += s.bytes;
    }
    body.resize(all);
    std::string table;
    for (const Symbol& s : symbols) {
        put(table, nameAt(s.name), 4);
        put(table, (s.section >= 0 ? 0x0e : 0) | (s.local ? 0 : 1), 1);
        put(table, static_cast<uint64_t>(s.section + 1), 1);
        put(table, s.weak ? 0x80 : 0, 2);
        put(table, s.section >= 0 ? addresses[s.section] + s.at : 0, 8);
    }
    out = hex("cffaedfe 07000001 03000000 01000000 02000000");
    put(out, 72 + 3 * 80 + 24, 4);
    put(out, 0, 8);
    put(out, 0x19, 4);
    put(out, 72 + 3 * 80, 4);
    out += std::string(16, '\0');
    put(out, 0, 8);
    put(out, all, 8);
    put(out, start, 8);
    put(out, all, 8);
    put(out, 7, 4);
    put(out, 7, 4);
    put(out, 3, 4);
    put(out, 0, 4);
    out += headers;
    put(out, 2, 4);
    put(out, 24, 4);
    put(out, start + all + fills.size(), 4);
    put(out, symbols.size(), 4);
    put(out, start + all + fills.size() + table.size(), 4);
    put(out, names.size(), 4);
    return out + body + fills + table + names;
}

using Side = std::vector<std::vector<Part>>;

rsmo::ObjectReport ask(Format format, const Side& before, const Side& after) {
    rsmo::Builds builds;
    int n = 0;
    for (const auto& file : before) builds.add(rsmo::Builds::Old, std::to_string(n++) + ".o", make(format, file));
    n = 0;
    for (const auto& file : after) builds.add(rsmo::Builds::New, std::to_string(n++) + ".o", make(format, file));
    return builds.compare();
}

bool says(const std::vector<rsmo::ObjectFinding>& list, const std::string& text) {
    return std::any_of(list.begin(), list.end(), [&](const rsmo::ObjectFinding& f) {
        return f.title.find(text) != std::string::npos || std::any_of(f.details.begin(), f.details.end(), [&](const std::string& d) { return d.find(text) != std::string::npos; });
    });
}

// Names from C start with _ on macOS, and the test uses them everywhere.
Part function(const std::string& name, const std::string& code, std::vector<Fill> fills = {}, bool local = false) { return {name, hex(code), std::move(fills), local, Part::Function}; }
Part constant(const std::string& name, const std::string& bytes, bool local = true) { return {name, bytes, {}, local, Part::Constant}; }
Part variable(const std::string& name, const std::string& bytes, bool local = true) { return {name, bytes, {}, local, Part::Variable}; }

const Format kAll[] = {Elf, Coff, Macho};

// call _other, add eax 5, ret
Part caller(const std::string& name, const std::string& other, const std::string& number = "05") { return function(name, "e800000000 83c0" + number + " c3", {{1, Call, other}}); }
// lea rax, the address of something, ret
Part user(const std::string& name, const std::string& other, int64_t add = 0) { return function(name, "488d0500000000 c3", {{3, Address, other, add}}); }

}  // namespace

TEST(objectsMoved) {
    for (const Format f : kAll) {
        const auto r = ask(f, {{caller("_a", "_x"), caller("_b", "_a", "06")}, {caller("_c", "_x", "07")}}, {{caller("_b", "_a", "06")}, {caller("_c", "_x", "07"), caller("_a", "_x")}});
        EXPECT(r.differences.empty() && r.places.empty() && r.notes.empty());
        EXPECT(r.functions == 3 && r.moved == 1);
    }
}

TEST(objectsNumber) {
    for (const Format f : kAll) {
        const auto r = ask(f, {{caller("_a", "_x")}}, {{caller("_a", "_x", "06")}});
        EXPECT(r.differences.size() == 1 && says(r.differences, "has the number 5, now 6"));
        EXPECT(says(ask(f, {{function("_a", "8b4701 c3")}}, {{function("_a", "8b4704 c3")}}).differences, "has the offset 1, now 4"));
    }
}

TEST(objectsNames) {
    for (const Format f : kAll) {
        EXPECT(says(ask(f, {{caller("_a", "_x")}}, {{caller("_a", "_y")}}).differences, "uses _x, now _y"));
        EXPECT(says(ask(f, {{user("_a", "_x", 4)}}, {{user("_a", "_x", 8)}}).differences, "uses another part of _x"));
        EXPECT(says(ask(f, {{caller("_a", "_x"), caller("_b", "_x")}}, {{caller("_a", "_x")}}).differences, "function _b is gone"));
        EXPECT(says(ask(f, {{caller("_a", "_x")}}, {{caller("_a", "_x"), caller("_b", "_x")}}).differences, "function _b is new"));
    }
}

TEST(objectsContents) {
    // The name of a text is made up by the compiler and different in each file, so its content counts.
    for (const Format f : kAll) {
        const char* const one = f == Macho ? "l_.str" : ".Lone";
        const char* const other = f == Macho ? "l_.str.4" : ".Lother";
        const auto text = [&](const char* name, const char* content) { return constant(name, std::string(content) + '\0'); };
        EXPECT(ask(f, {{user("_a", one), text(one, "rm -rf %s/tmp")}}, {{text(one, "something else"), user("_b", one)}, {user("_a", other), text(other, "rm -rf %s/tmp")}}).differences.size() == 1);
        const auto r = ask(f, {{user("_a", one), text(one, "rm -rf %s/tmp")}}, {{user("_a", other), text(other, "rm -rf %s /tmp")}});
        EXPECT(r.differences.size() == 1 && says(r.differences, "uses \"rm -rf %s/tmp\", now \"rm -rf %s /tmp\""));
        // The name of the source file is no difference, but it is shown.
        const auto place = ask(f, {{user("_a", one), text(one, "src/a.c")}}, {{user("_a", other), text(other, "src/b.c")}});
        EXPECT(place.differences.empty() && says(place.places, "names the file \"src/a.c\", now \"src/b.c\""));
    }
}

TEST(objectsLoop) {
    // Two pieces of data without a name that lead to each other
    for (const Format f : kAll) {
        const std::string one = f == Macho ? "l_a" : ".La", other = f == Macho ? "l_b" : ".Lb";
        const auto ring = [&](const char* text) {
            return std::vector<Part>{user("_a", one), {one, std::string(8, '\0') + "12345678", {{0, Absolute, other}}, true, Part::Constant}, {other, std::string(8, '\0') + text, {{0, Absolute, one}}, true, Part::Constant}};
        };
        EXPECT(ask(f, {ring("abcdefgh")}, {{caller("_b", "_x")}, ring("abcdefgh")}).differences.size() == 1);  // _b is new
        EXPECT(ask(f, {ring("abcdefgh")}, {ring("abcdefgi")}).differences.size() == 1);
    }
}

TEST(objectsVariables) {
    for (const Format f : kAll) {
        EXPECT(ask(f, {{user("_a", "_v"), variable("_v", "12345678")}}, {{variable("_v", "12345678")}, {user("_a", "_v")}}).differences.size() == 1);  // _a uses one that another file has, and it was static
        EXPECT(ask(f, {{user("_a", "_v"), variable("_v", "12345678", false)}}, {{variable("_v", "12345678", false)}, {user("_a", "_v")}}).differences.empty());
        const auto r = ask(f, {{variable("_v", "12345678")}}, {{variable("_v", "12345679")}});
        EXPECT(r.differences.size() == 1 && r.variables == 1);
        EXPECT(says(ask(f, {{variable("_v", "12345678")}}, {{constant("_v", "12345678")}}).differences, "is constant now"));
    }
}

TEST(objectsStatic) {
    for (const Format f : kAll) {
        const auto helper = [](const char* number) {
            Part p = caller("_help", "_x", number);
            p.local = true;
            return p;
        };
        // _a goes to a file that has another _help.
        const auto r = ask(f, {{helper("01"), caller("_a", "_help"), caller("_b", "_help")}, {helper("02"), caller("_c", "_help")}}, {{helper("01"), caller("_b", "_help")}, {helper("02"), caller("_c", "_help"), caller("_a", "_help")}});
        EXPECT(r.differences.size() == 1 && says(r.differences, "function _a") && says(r.differences, "uses another _help"));
        // It takes its own along.
        EXPECT(ask(f, {{helper("01"), caller("_a", "_help")}, {helper("02"), caller("_c", "_help")}}, {{helper("02"), caller("_c", "_help")}, {helper("01"), caller("_a", "_help")}}).differences.empty());
        // The one that changed is in the report once, and not for each function that uses it.
        const auto changed = ask(f, {{helper("01"), caller("_a", "_help"), caller("_b", "_help")}}, {{helper("03"), caller("_a", "_help"), caller("_b", "_help")}});
        EXPECT(changed.differences.size() == 1 && changed.followers == 2 && says(changed.differences, "function _help"));
        // static goes away with the move.
        EXPECT(ask(f, {{helper("01"), caller("_a", "_help")}}, {{caller("_help", "_x", "01")}, {caller("_a", "_help")}}).differences.empty());
    }
}

TEST(objectsAlike) {
    // Each file has a function that runs before main, all with the same name and instructions. The one it calls tells them apart, and that one names its file.
    for (const Format f : kAll) {
        const char* const text = f == Macho ? "l_.str" : ".Lone";
        const auto file = [&](const char* code, const char* name) {
            Part start = caller("__GLOBAL__sub_I_x", "_init"), init = function("_init", std::string("488d0500000000 ") + code + " c3", {{3, Address, text}}, true);
            start.local = true;
            return std::vector<Part>{start, init, constant(text, std::string(name) + '\0')};
        };
        const auto r = ask(f, {file("50", "a.c"), file("51", "b.c"), file("52", "c.c")}, {file("51", "x/b.c"), file("52", "x/c.c"), file("50", "x/a.c")});
        EXPECT(r.differences.empty() && r.places.size() == 3 && r.followers == 3);
        EXPECT(ask(f, {file("50", "a.c"), file("51", "b.c")}, {file("53", "x/b.c"), file("50", "x/a.c")}).differences.size() == 1);
    }
}

TEST(objectsSharedVariable) {
    for (const Format f : kAll) {
        const Part v = variable("_count", "1234abcd");
        const auto r = ask(f, {{user("_a", "_count"), user("_b", "_count"), v}}, {{user("_a", "_count"), v}, {user("_b", "_count"), v}});
        EXPECT(r.differences.size() == 1 && says(r.differences, "variable _count is shared by other functions") && says(r.differences, "before: _a, _b"));
        EXPECT(ask(f, {{user("_a", "_count"), user("_b", "_count"), v}}, {{caller("_c", "_x")}, {user("_a", "_count"), user("_b", "_count"), v}}).differences.size() == 1);
    }
}

TEST(objectsSharedByAllFiles) {
    for (const Format f : kAll) {
        // One variable that two files share becomes one in each of them, or the other way round.
        const Part own = variable("_count", "1234abcd"), shared = variable("_count", "1234abcd", false);
        const Side one = {{user("_a", "_count"), shared}, {user("_b", "_count")}}, two = {{user("_a", "_count"), own}, {user("_b", "_count"), own}};
        const auto apart = ask(f, one, two);
        EXPECT(apart.differences.size() == 1 && says(apart.differences, "variable _count is shared by other functions") && says(apart.differences, "before: _a, _b") && says(apart.differences, "now: _a") && says(apart.differences, "now: _b"));
        const auto together = ask(f, two, one);
        EXPECT(together.differences.size() == 1 && says(together.differences, "now: _a, _b"));
        // static alone changes nothing when only one file uses it.
        EXPECT(ask(f, {{user("_a", "_count"), user("_b", "_count"), shared}}, {{user("_a", "_count"), user("_b", "_count"), own}}).differences.empty());
        EXPECT(ask(f, one, {{user("_b", "_count")}, {user("_a", "_count"), shared}}).differences.empty());
        // The same program twice, like a library that is built with and without -fPIC
        EXPECT(ask(f, {{user("_a", "_count"), shared}, {user("_a", "_count"), shared}}, {{user("_a", "_count"), own}, {user("_a", "_count"), own}}).differences.empty());
        if (f == Coff) continue;
        // A variable of an inline function: the linker takes one for all files. Of a static function, each file has its own.
        Part weak = shared;
        weak.weak = true;
        const Side inlined = {{user("_a", "_count"), weak}, {user("_a", "_count"), weak}}, each = {{user("_a", "_count"), own}, {user("_a", "_count"), own}};
        const auto more = ask(f, inlined, each), fewer = ask(f, each, inlined);
        EXPECT(more.differences.size() == 1 && says(more.differences, "was one for all object files, and several have their own now"));
        EXPECT(fewer.differences.size() == 1 && says(fewer.differences, "is one for all object files now, and several had their own"));
        EXPECT(ask(f, inlined, inlined).differences.empty() && ask(f, each, each).differences.empty());
    }
}

TEST(objectsThreads) {
    Part one = variable("_v", "12345678", false);
    one.perThread = true;
    const Part all = variable("_v", "12345678", false);
    EXPECT(ask(Elf, {{one}}, {{one}}).differences.empty());
    EXPECT(says(ask(Elf, {{one}}, {{all}}).differences, "each thread had its own, and it is one for all threads now"));
    EXPECT(says(ask(Elf, {{all}}, {{one}}).differences, "was one for all threads, and each thread has its own now"));
    one.bytes = std::string(8, '\0');
    EXPECT(ask(Elf, {{one}}, {{variable("_v", one.bytes, false)}}).differences.size() == 1);
}

TEST(objectsManySections) {
    // The 65,521st section has the number that means "no section" elsewhere.
    const auto file = [](char last) {
        std::string names = std::string(1, '\0') + ".text" + '\0' + "f" + '\0', headers(64, '\0'), symbols(24, '\0'), far(4, '\0');
        const uint32_t count = 0xfff1 + 4;
        put(symbols, 7, 4);
        put(symbols, 0x12, 1);
        put(symbols, 0, 1);
        put(symbols, 0xffff, 2);
        put(symbols, 0, 8);
        put(symbols, 3, 8);
        put(far, 0xfff1, 4);
        const std::string code = std::string("\x6a") + last + '\xc3';
        const auto section = [&](uint32_t type, uint64_t flags, uint64_t at, uint64_t size, uint32_t link, uint64_t each) {
            put(headers, type == 1 ? 1 : 0, 4);
            put(headers, type, 4);
            put(headers, flags, 8);
            put(headers, 0, 8);
            put(headers, at, 8);
            put(headers, size, 8);
            put(headers, link, 4);
            put(headers, 0, 4);
            put(headers, 1, 8);
            put(headers, each, 8);
        };
        for (uint32_t i = 1; i < 0xfff1; ++i) section(1, 6, 64, 0, 0, 0);
        const size_t symbolsAt = 64 + code.size(), farAt = symbolsAt + symbols.size(), namesAt = farAt + far.size();
        section(1, 6, 64, code.size(), 0, 0);
        section(2, 0, symbolsAt, symbols.size(), 0xfff4, 24);
        section(18, 0, farAt, far.size(), 0xfff2, 4);
        section(3, 0, namesAt, names.size(), 0, 0);
        // The number of sections and the one with their names stand in the first header.
        std::string zero(32, '\0');
        put(zero, count, 8);
        put(zero, 0xfff4, 4);
        put(zero, 0, 20);
        headers.replace(0, 64, zero);
        std::string out = hex("7f454c46020101000000000000000000 0100 3e00 01000000 0000000000000000 0000000000000000");
        put(out, namesAt + names.size(), 8);
        out += hex("00000000 4000 0000 0000 4000 0000 ffff");
        return out + code + symbols + far + names + headers;
    };
    rsmo::Builds builds;
    builds.add(rsmo::Builds::Old, "a.o", file(1));
    builds.add(rsmo::Builds::New, "a.o", file(2));
    const auto r = builds.compare();
    EXPECT(r.functions == 1 && r.differences.size() == 1 && says(r.differences, "function f"));
}

TEST(objectsWithoutRelocation) {
    // The assembler can fill in a call to a static function of the same file itself, and it can use a short jump.
    const Part help = function("_help", "83c001 c3", {}, true);  // at 0
    for (const Format f : kAll) {
        const std::string near = "e8f3ffffff c3";  // from 8 to 0
        const auto r = ask(f, {{help, function("_a", near)}}, {{help, function("_a", "e800000000 c3", {{1, Call, "_help"}})}});
        EXPECT(r.differences.empty());
        const auto jump = ask(f, {{help, function("_a", "85ff 74f4 c3")}}, {{help, function("_a", "85ff 0f8400000000 c3", {{4, Call, "_help"}})}});
        EXPECT(jump.differences.empty());
        EXPECT(ask(f, {{help, function("_a", "85ff 74f4 c3")}}, {{help, function("_a", "85ff 0f8500000000 c3", {{4, Call, "_help"}})}}).differences.size() == 1);
        // Jumps inside of the function: a longer one before the target does not matter, another target does.
        EXPECT(ask(f, {{function("_a", "7401 90 50 58 c3")}}, {{function("_a", "0f8400000000 50 58 c3")}}).differences.empty());
        EXPECT(ask(f, {{function("_a", "7400 50 58 c3")}}, {{function("_a", "7401 50 58 c3")}}).differences.size() == 1);
    }
}

TEST(objectsTableInCode) {
    // Visual C++ puts the table of a switch behind the function: je +1, ret, ret, two addresses in the function itself
    const auto withTable = [](const char* jump, int64_t first, int64_t second) {
        const uint64_t code = hex(jump).size() + 2;
        return function("_a", std::string(jump) + "c3 c3" + std::string(32, '0'), {{code, Absolute, "_a", first}, {code + 8, Absolute, "_a", second}});
    };
    for (const Format f : kAll) {
        EXPECT(ask(f, {{withTable("7401", 2, 3)}}, {{caller("_b", "_x"), withTable("7401", 2, 3)}}).differences.size() == 1);  // _b is new
        EXPECT(ask(f, {{withTable("7401", 2, 3)}}, {{withTable("7401", 3, 3)}}).differences.size() == 1);
        EXPECT(ask(f, {{withTable("7401", 2, 3)}}, {{withTable("7400", 2, 3)}}).differences.size() == 1);
    }
}

TEST(objectsAssert) {
    // mov edx, line; call __assert_fail
    const auto check = [](const char* line, const char* name) { return function("_a", std::string("ba") + line + "000000 e800000000 c3", {{6, Call, name}}); };
    for (const Format f : kAll) {
        const auto r = ask(f, {{check("0a", "__assert_fail")}}, {{check("14", "__assert_fail")}});
        EXPECT(r.differences.empty() && says(r.places, "line 10, now 20"));
        EXPECT(ask(f, {{check("0a", "_exit")}}, {{check("14", "_exit")}}).differences.size() == 1);
        // With the name of a source file next to it, it is a line too.
        const char* const text = f == Macho ? "l_.str" : ".Lstr";
        const auto log = [&](const char* line, const char* file) {
            return std::vector<Part>{function("_a", std::string("ba") + line + "000000 488d3500000000 e800000000 c3", {{8, Address, text}, {13, Call, "_log"}}), constant(text, std::string(file) + '\0')};
        };
        EXPECT(ask(f, {log("0a", "a.c")}, {log("14", "a.c")}).places.size() == 1);
        EXPECT(ask(f, {log("0a", "a.txt")}, {log("14", "a.txt")}).differences.size() == 1);
    }
}

TEST(objectsNamesOfCompilers) {
    EXPECT(rsmo::plainName("count.1234") == "count" && rsmo::plainName("f.constprop.0") == "f.constprop" && rsmo::plainName("f.part.0.cold") == "f.part.cold");
    EXPECT(rsmo::plainName("_ZL1fv") == "_Z1fv" && rsmo::plainName("_ZZL1fvE1x") == "_ZZ1fvE1x" && rsmo::plainName("_ZN1a1LE") == "_ZN1a1LE" && rsmo::plainName("_ZN2abL1fEi") == "_ZN2ab1fEi" && rsmo::plainName("_ZN2abL3L1fILi5EL1fEEvS1_") == "_ZN2ab3L1fILi5E1fEEvS1_" && rsmo::plainName("_ZNK2L22L3E") == "_ZNK2L22L3E" && rsmo::plainName("_Z99L1f") == "_Z99L1f" && rsmo::plainName("_ZLsRSoi") == "_ZLsRSoi");
    // Outside of all namespaces only a static variable has such a name.
    EXPECT(rsmo::plainName("_ZL5count") == "count" && rsmo::plainName("__ZL5count") == "_count" && rsmo::plainName("_ZL5count.7") == "count" && rsmo::plainName("_ZL5countv") == "_Z5countv" && rsmo::plainName("_Z0") == "_Z0" && rsmo::plainName("_Z") == "_Z");
    EXPECT(rsmo::plainName("?count@@3HA") == "count" && rsmo::plainName("?count@@YAHXZ") == "?count@@YAHXZ" && rsmo::plainName("?count@a@@3HA") == "?count@a@@3HA" && rsmo::plainName("??_7A@@3HA") == "??_7A@@3HA" && rsmo::plainName("?@@3") == "?@@3");
    EXPECT(rsmo::plainName("_GLOBAL__sub_I_main.cpp") == "_GLOBAL__sub_I_" && rsmo::plainName("a.b") == "a.b" && rsmo::plainName("x.2y") == "x.2y");
    EXPECT(rsmo::namesSource("a.c") && rsmo::namesSource("/tmp/my dir/B.HPP") && rsmo::namesSource("a.c:12") && rsmo::namesSource("C:\\x\\a.cpp"));
    EXPECT(!rsmo::namesSource("rm a.c") && !rsmo::namesSource(".c") && !rsmo::namesSource("a.txt") && !rsmo::namesSource("a.c\n") && !rsmo::namesSource("12") && !rsmo::namesSource(""));
}

TEST(objectsArm) {
    using rsmo::Machine;
    const auto word = [](uint32_t w) {
        std::string s;
        put(s, w, 4);
        return s;
    };
    const auto call = rsmo::decode(Machine::Arm64, word(0x97fffffe));  // bl .-8
    EXPECT(call && call->call && call->target == -8);
    const auto branch = rsmo::decode(Machine::Arm64, word(0x54000040));  // b.eq .+8
    EXPECT(branch && branch->jump && !branch->call && branch->target == 8);
    const auto number = rsmo::decode(Machine::Arm64, word(0x52800162));  // mov w2, 11
    EXPECT(number && number->loadsNumber && number->number == 11 && !number->target);
    const auto wide = rsmo::decode(Machine::Arm64, word(0xd2802762));  // mov x2, 315
    EXPECT(wide && wide->loadsNumber && wide->number == 315 && !rsmo::decode(Machine::Arm64, word(0xd2a02762))->loadsNumber);
    EXPECT(rsmo::withoutTarget(Machine::Arm64, word(0x97fffffe), *call) == word(0x94000000));
    EXPECT(rsmo::decode(Machine::Arm64, word(0xd503201f))->nothing && !rsmo::decode(Machine::Arm64, "abc"));
}

TEST(objectsArmAddress) {
    // The address of a function of the same file, and of one that is in another file now:
    // adrp x0, _f / add x2, x0, _f      adrp x2, [table] / ldr x2, [x2, table]
    const auto here = [](const char* code, const char* name) { return function("_a", code, {{0, Page, name}, {4, Low, name}}); };
    const auto table = [](const char* code, const char* name) { return function("_a", code, {{0, TablePage, name}, {4, TableLow, name}}); };
    const Part f = function("_f", "00040011 c0035fd6");
    const Part one = here("00000090 02000091 c0035fd6", "_f"), other = table("02000090 420040f9 c0035fd6", "_f");
    EXPECT(ask(Elf, {{one, f}}, {{other}, {here("00000090 02000091 c0035fd6", "_f"), f}}).differences.empty());
    EXPECT(ask(Elf, {{one}, {here("00000090 02000091 c0035fd6", "_g")}}, {{other}, {here("00000090 02000091 c0035fd6", "_g")}}).differences.empty());
    // Another function, another register at the end, and a value that comes out of the memory of the function
    EXPECT(says(ask(Elf, {{one}}, {{table("02000090 420040f9 c0035fd6", "_g")}}).differences, "uses _f, now _g"));
    EXPECT(ask(Elf, {{one}}, {{table("03000090 630040f9 c0035fd6", "_f")}}).differences.size() == 1);
    EXPECT(ask(Elf, {{one}}, {{here("00000090 020040f9 c0035fd6", "_f")}}).differences.size() == 1);
    // An address that the second half does not take from the first one
    EXPECT(ask(Elf, {{here("00000090 22000091 c0035fd6", "_f")}}, {{here("03000090 22000091 c0035fd6", "_f")}}).differences.size() == 1);
}

TEST(objectsLengths) {
    // One of each kind that is read in its own way
    for (const char* one : {"90", "f390", "660f1f840000000000", "f30f1efa", "48b81122334455667788", "66b81122", "f6c001", "f6d8", "66f7c01122", "c8100000", "a01122334455667788", "67a011223344", "8b0425112233 44",
                            "8b8424 11223344", "8b45 08", "c5f877", "c4e37d39c101", "62f17c4828 0511223344", "8fe97881c0", "8f00", "0f0f c1 9e", "0f38f0 00", "0f3a0f c1 08", "e811223344", "66e811223344", "eb01", "0f8411223344", "c7f811223344", "6448 8b0425 28000000"}) {
        const std::string bytes = hex(one);
        const auto i = rsmo::decode(rsmo::Machine::X64, bytes + std::string(15, '\0'));
        EXPECT(i && i->size == static_cast<int>(bytes.size()));
        for (size_t cut = 0; cut < bytes.size(); ++cut) rsmo::decode(rsmo::Machine::X64, bytes.substr(0, cut));
    }
    EXPECT(!rsmo::decode(rsmo::Machine::X64, "") && !rsmo::decode(rsmo::Machine::X64, hex("06")) && !rsmo::decode(rsmo::Machine::X64, std::string(20, '\x66')));
}

// Broken files get a message, or an answer that is worth nothing, but they never end the program.
TEST(objectsBroken) {
    const std::vector<Part> parts = {caller("_a", "_x"), user("_b", "_v", 4), function("_h", "7401 c3 c3", {}, true), variable("_v", "12345678"), {"_t", std::string(16, '\0'), {{0, Absolute, "_a"}, {8, Absolute, "_h", 1}}, true, Part::Constant}};
    int understood = 0, refused = 0;
    const auto tryIt = [&](const std::string& bytes) {
        rsmo::looksLikeObject(std::string_view(bytes).substr(0, rsmo::kObjectStart));
        try {
            rsmo::Builds builds;
            builds.add(rsmo::Builds::Old, "a", bytes);
            builds.add(rsmo::Builds::New, "a", bytes);
            EXPECT(builds.compare().differences.empty());
            ++understood;
        } catch (const rsmo::ObjectError&) {
            ++refused;
        }
    };
    for (const Format f : kAll) {
        const std::string good = make(f, parts);
        EXPECT(rsmo::looksLikeObject(good.substr(0, rsmo::kObjectStart)));
        for (size_t size = 0; size < good.size(); ++size) tryIt(good.substr(0, size));
        for (size_t at = 0; at < good.size(); ++at)
            for (const int value : {0, 1, 0x7f, 0x80, 0xff}) {
                std::string bad = good;
                bad[at] = static_cast<char>(value);
                tryIt(bad);
            }
        for (size_t at = 0; at + 4 <= good.size(); at += 2)
            for (const char* value : {"ffffffff", "ffffff7f", "00000080", "f0ffffff"}) tryIt(good.substr(0, at) + hex(value) + good.substr(at + 4));
    }
    EXPECT(understood > 1000 && refused > 1000);
    EXPECT(!rsmo::looksLikeObject("#include <a.h>\n") && !rsmo::looksLikeObject("") && !rsmo::looksLikeObject(std::string(64, '\0')));
}
