// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace rsmo {

// Why there is no answer for an object file.
struct ObjectError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

enum class Machine { X64, Arm64 };

// How the linker fills in an address. The numbers of the file formats that mean the same become one of these, all others keep their number.
enum : uint32_t { kAbsolute = 1000, kRelative, kThroughTable, kOther };

// One place that the linker fills in.
struct Relocation {
    uint64_t at = 0;  // in its section
    uint32_t kind = 0;
    int width = 0;  // bytes
    // The target: a symbol, or a section when symbol is -1.
    int symbol = -1, section = -1;
    int64_t add = 0;
    // The address counts from the end of the instruction, and add does not know where that is. ELF only.
    bool fromEnd = false;
    int behind = 0;  // or it counts from a place this far behind, and add knows it. COFF only
    int minus = -1;  // the symbol that is taken away from it, Mach-O only
    int64_t minusAt = -1;  // or the place in the section minusSection
    int minusSection = -1;
};

struct Section {
    std::string name;
    bool loaded = false;  // it is a part of the program, no debug information
    bool code = false, writable = false, empty = false;  // empty: all zero, and the file has no bytes for it
    bool perThread = false;                              // each thread has its own
    bool strings = false;                                // text that ends with a zero, and nobody asks where it is
    bool chained = false;                                // functions that run before or after main
    uint32_t constants = 0;                              // equal constants of this size, and nobody asks where they are
    bool own = false;                                    // somebody gave the section its name in the code
    bool lines = false;                                  // debug information: which line of the source an instruction comes from
    // Lists of functions and what to do when an exception goes through them.
    enum class Unwind { None, Frames, Entries12, Entries32 } unwind = Unwind::None;
    std::string_view bytes;
    uint64_t size = 0;
    std::vector<Relocation> relocations;  // in the order of their places
};

struct Symbol {
    enum class Kind { Unknown, Function, Variable, Section, File } kind = Kind::Unknown;
    enum class Seen { Local, Global, Weak } seen = Seen::Local;
    std::string name;
    int section = -1;  // -1: it is in another object file
    bool common = false;  // a variable that the linker makes, only its size is known
    uint64_t at = 0;
    std::optional<uint64_t> size;  // not all formats know it
};

// From this place on the code comes from this line. 0: there is nothing any more.
struct LineStart {
    int section = 0;
    uint32_t line = 0;
    uint64_t at = 0;
};

struct Object {
    Machine machine = Machine::X64;
    bool underscores = false;  // names from C start with one, all others are made up by the compiler
    std::vector<Section> sections;
    std::vector<Symbol> symbols;
    std::vector<LineStart> lines;  // sorted. Empty without debug information, or when it is written in a way that this tool does not know
    std::vector<std::string> compilers;  // what the compiler wrote about itself
};

// Whether these first bytes of a file belong to an object file, or to one that has no machine code because the linker makes it.
bool looksLikeObject(std::string_view start);
constexpr size_t kObjectStart = 64;

// ELF, COFF or Mach-O. The object points into bytes. Throws ObjectError for a broken file and for one that it does not know.
Object readObject(std::string_view bytes);

}  // namespace rsmo
