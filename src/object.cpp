// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "object.h"

#include <algorithm>
#include <array>
#include <limits>

// An object file can come from somebody else. So every offset, size and number in it goes through View, which throws when it leads out of the file.

namespace rsmo {

namespace {

const char* const kNoCode = "it was built with link time optimization and has no machine code";

class View {
public:
    explicit View(std::string_view bytes) : bytes_(bytes) {}
    size_t size() const { return bytes_.size(); }
    std::string_view part(uint64_t at, uint64_t size) const {
        if (at > bytes_.size() || size > bytes_.size() - at) throw ObjectError("it is broken or cut off");
        return bytes_.substr(static_cast<size_t>(at), static_cast<size_t>(size));
    }
    uint64_t number(uint64_t at, int width) const {
        const std::string_view some = part(at, static_cast<uint64_t>(width));
        uint64_t n = 0;
        for (int i = width; i-- > 0;) n = n << 8 | static_cast<unsigned char>(some[static_cast<size_t>(i)]);
        return n;
    }
    uint8_t u8(uint64_t at) const { return static_cast<uint8_t>(number(at, 1)); }
    uint16_t u16(uint64_t at) const { return static_cast<uint16_t>(number(at, 2)); }
    uint32_t u32(uint64_t at) const { return static_cast<uint32_t>(number(at, 4)); }
    uint64_t u64(uint64_t at) const { return number(at, 8); }
    int64_t signedNumber(uint64_t at, int width) const {
        const uint64_t n = number(at, width);
        if (width >= 8) return static_cast<int64_t>(n);
        const uint64_t top = uint64_t{1} << (width * 8 - 1);
        return static_cast<int64_t>((n ^ top) - top);
    }
    // A table with this many entries. Asks before somebody makes room for them.
    View table(uint64_t at, uint64_t count, uint64_t each) const {
        if (count > bytes_.size() / each) throw ObjectError("it is broken or cut off");
        return View(part(at, count * each));
    }
    std::string text(uint64_t at) const {
        const std::string_view rest = part(at, at > size() ? 1 : size() - at);
        const size_t end = rest.find('\0');
        if (end == std::string_view::npos) throw ObjectError("it is broken or cut off");
        return std::string(rest.substr(0, end));
    }

private:
    std::string_view bytes_;
};

bool startsWith(std::string_view text, std::string_view start) { return text.substr(0, start.size()) == start; }

bool isOneOf(std::string_view name, std::initializer_list<std::string_view> starts) {
    return std::any_of(starts.begin(), starts.end(), [&](std::string_view s) { return startsWith(name, s) && (name.size() == s.size() || name[s.size()] == '.' || name[s.size()] == '$'); });
}

// Numbers that come from the file and get added up. They wrap around like the ones of the linker.
int64_t plus(int64_t a, uint64_t b) { return static_cast<int64_t>(static_cast<uint64_t>(a) + b); }

// Stripped, or made from a file without any code.
void needNothing(const Object& o) {
    for (const Section& s : o.sections)
        if (s.loaded && s.size > 0 && s.unwind == Section::Unwind::None && !startsWith(s.name, ".note")) throw ObjectError("it has no symbols");
}

void finish(Object& o) {
    for (Section& s : o.sections) {
        if (!s.loaded && !s.lines && s.unwind == Section::Unwind::None) s.relocations.clear();
        std::stable_sort(s.relocations.begin(), s.relocations.end(), [](const Relocation& a, const Relocation& b) { return a.at < b.at; });
        uint64_t end = 0, last = 0;
        for (const Relocation& r : s.relocations) {
            // Two for one ARM instruction are fine.
            if ((r.at < end && !(o.machine == Machine::Arm64 && r.at == last)) || r.at > s.size || static_cast<uint64_t>(r.width) > s.size - r.at || s.empty) throw ObjectError("it has an address to fill in at a place that cannot have one");
            last = r.at;
            end = r.at + static_cast<uint64_t>(r.width);
            if (r.symbol >= static_cast<int>(o.symbols.size()) || r.section >= static_cast<int>(o.sections.size()) || (r.symbol < 0 && r.section < 0)) throw ObjectError("it is broken or cut off");
            if (r.minus >= static_cast<int>(o.symbols.size()) || r.minusSection >= static_cast<int>(o.sections.size())) throw ObjectError("it is broken or cut off");
        }
    }
    for (Symbol& s : o.symbols) {
        if (s.section < 0) continue;
        if (s.section >= static_cast<int>(o.sections.size())) throw ObjectError("it is broken or cut off");
        const Section& in = o.sections[static_cast<size_t>(s.section)];
        if (s.at > in.size || (s.size && *s.size > in.size - s.at)) {
            if (in.loaded) throw ObjectError("it has a symbol outside of its section");
            s.section = -1;
            s.kind = Symbol::Kind::File;
        }
    }
}

// ---- ELF, for Linux and others ----

struct KnownKind {
    uint32_t kind;
    int width;
    bool fromEnd = false;
};

std::optional<KnownKind> elfX64(uint32_t type) {
    switch (type) {
        case 1: return KnownKind{kAbsolute, 8};
        case 2:
        case 4: return KnownKind{kRelative, 4, true};        // PC32, PLT32
        case 9:
        case 41:
        case 42: return KnownKind{kThroughTable, 4, true};   // GOTPCREL and the two that the linker may make shorter
        case 10:
        case 11: return KnownKind{type, 4};                  // 32, 32S
        case 12: return KnownKind{type, 2};
        case 13: return KnownKind{type, 2, true};
        case 14: return KnownKind{type, 1};
        case 15: return KnownKind{type, 1, true};
        case 3:                                              // GOT32
        case 21:                                             // DTPOFF32
        case 23:                                             // TPOFF32
        case 32: return KnownKind{type, 4};                  // SIZE32
        case 19:                                             // TLSGD
        case 20:                                             // TLSLD
        case 22:                                             // GOTTPOFF
        case 26:                                             // GOTPC32
        case 34: return KnownKind{type, 4, true};            // GOTPC32_TLSDESC
        case 16: case 17: case 18: case 24: case 25: case 27: case 28: case 29: case 30: case 31: case 33: return KnownKind{type, 8};
        default: return std::nullopt;
    }
}

std::optional<KnownKind> elfArm64(uint32_t type) {
    if (type == 257) return KnownKind{kAbsolute, 8};
    if (type == 260) return KnownKind{type, 8};
    if (type == 258 || type == 261 || type == 314) return KnownKind{type, 4};
    if (type == 259 || type == 262) return KnownKind{type, 2};
    if (type == 273 || type == 274 || (type >= 279 && type <= 283 && type != 281)) return KnownKind{kRelative, 4};  // a load from nearby, ADR, TBZ, B.cond, B, BL
    if (type >= 263 && type <= 573) return KnownKind{type, 4};
    return std::nullopt;
}

Object readElf(std::string_view bytes) {
    const View file(bytes);
    if (file.u8(4) != 2 || file.u8(5) != 1) throw ObjectError("it is for a processor that this tool does not know");
    if (file.u16(16) != 1) throw ObjectError("it is a finished program or library, not an object file");
    Object o;
    const uint16_t machine = file.u16(18);
    if (machine == 62) o.machine = Machine::X64;
    else if (machine == 183) o.machine = Machine::Arm64;
    else throw ObjectError("it is for a processor that this tool does not know");

    const uint64_t headersAt = file.u64(40);
    uint64_t count = file.u16(60);
    uint32_t namesIn = file.u16(62);
    if (headersAt == 0) throw ObjectError("it has no sections");
    if (file.u16(58) != 64) throw ObjectError("it is broken or cut off");
    const View zero = file.table(headersAt, 1, 64);
    if (count == 0) count = zero.u64(32);  // too many for the two bytes
    if (namesIn == 0xffff) namesIn = zero.u32(40);
    const View headers = file.table(headersAt, count, 64);
    if (count > static_cast<uint64_t>(std::numeric_limits<int>::max())) throw ObjectError("it is broken or cut off");

    struct Header {
        uint32_t type, link, info;
        uint64_t flags, at, size, each;
    };
    std::vector<Header> all;
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t h = i * 64;
        all.push_back({headers.u32(h + 4), headers.u32(h + 40), headers.u32(h + 44), headers.u64(h + 8), headers.u64(h + 24), headers.u64(h + 32), headers.u64(h + 56)});
    }
    const auto content = [&](uint64_t i) {
        if (i >= all.size() || all[i].type == 8) throw ObjectError("it is broken or cut off");
        return file.part(all[i].at, all[i].size);
    };
    const View names(content(namesIn));
    bool lto = false;
    for (uint64_t i = 0; i < count; ++i) {
        const Header& h = all[i];
        Section s;
        s.name = i == 0 ? "" : names.text(headers.u32(i * 64));
        s.loaded = (h.flags & 2) != 0;
        s.writable = (h.flags & 1) != 0 && !startsWith(s.name, ".data.rel.ro");
        s.code = (h.flags & 4) != 0;
        s.empty = h.type == 8;
        s.perThread = (h.flags & 0x400) != 0;
        s.size = h.type == 0 ? 0 : h.size;
        if (!s.empty && h.type != 0) s.bytes = content(i);
        if (s.loaded && !s.writable && (h.flags & 0x10) != 0 && h.each > 0 && h.each <= 64) {
            if ((h.flags & 0x20) != 0) s.strings = h.each == 1;
            else s.constants = static_cast<uint32_t>(h.each);
        }
        s.chained = h.type == 14 || h.type == 15 || h.type == 16 || isOneOf(s.name, {".init_array", ".fini_array", ".preinit_array", ".ctors", ".dtors"});
        s.own = s.loaded && !s.chained && !isOneOf(s.name, {".text", ".data", ".rodata", ".bss", ".tdata", ".tbss", ".init_array", ".gnu.linkonce", ".lbss", ".ldata", ".lrodata", ".eh_frame", ".gcc_except_table", ".sdata", ".sbss"});
        s.lines = s.name == ".debug_line" && !s.empty && (h.flags & 0x800) == 0;  // not when it is compressed
        if (s.name == ".eh_frame" && !s.empty) s.unwind = Section::Unwind::Frames;
        if (startsWith(s.name, ".gnu.lto_")) lto = true;
        if (s.name == ".comment" && !s.empty) {
            const std::string_view text = s.bytes;
            for (size_t at = 0; at < text.size();) {
                const size_t end = std::min(text.find('\0', at), text.size());
                if (end > at) o.compilers.emplace_back(text.substr(at, end - at));
                at = end + 1;
            }
        }
        o.sections.push_back(std::move(s));
    }

    uint64_t table = 0;
    for (uint64_t i = 0; i < count; ++i) {
        if (all[i].type != 2) continue;
        if (table) throw ObjectError("it has two lists of symbols");
        table = i;
    }
    if (!table) {
        needNothing(o);
        return o;
    }
    std::string_view farSections;
    for (const Header& h : all)
        if (h.type == 18 && h.link == table) farSections = file.part(h.at, h.size);
    const uint64_t symbols = all[table].size / 24;
    const View symbolTable = file.table(all[table].at, symbols, 24);
    const View symbolNames(content(all[table].link));
    for (uint64_t i = 0; i < symbols; ++i) {
        const uint64_t at = i * 24;
        Symbol s;
        s.name = symbolNames.text(symbolTable.u32(at));
        const uint8_t info = symbolTable.u8(at + 4);
        uint32_t section = symbolTable.u16(at + 6);
        const bool absolute = section == 0xfff1;  // but the 65,521st section has this number too, and it is in the other list
        s.at = symbolTable.u64(at + 8);
        const uint64_t size = symbolTable.u64(at + 16);
        s.seen = info >> 4 == 0 ? Symbol::Seen::Local : info >> 4 == 1 ? Symbol::Seen::Global : Symbol::Seen::Weak;
        switch (info & 15) {
            case 1:
            case 6: s.kind = Symbol::Kind::Variable; break;
            case 5: s.kind = Symbol::Kind::Variable; break;
            case 2:
            case 10: s.kind = Symbol::Kind::Function; break;
            case 3: s.kind = Symbol::Kind::Section; break;
            case 4: s.kind = Symbol::Kind::File; break;
            default: break;
        }
        if (s.name == "__gnu_lto_slim") throw ObjectError(kNoCode);
        if (section == 0xffff) section = View(farSections).u32(i * 4);
        else if (section == 0xfff2) s.common = true;
        if (s.common || absolute || section == 0) {
            if (absolute && s.kind == Symbol::Kind::Unknown) s.kind = Symbol::Kind::File;
            s.at = 0;
            if (s.common) s.size = size;
        } else {
            if (section >= count) throw ObjectError("it is broken or cut off");
            s.section = static_cast<int>(section);
            if (size > 0) s.size = size;
        }
        o.symbols.push_back(std::move(s));
    }

    bool code = false;
    for (const Section& s : o.sections) code = code || (s.code && s.size > 0);
    if (lto && !code) throw ObjectError(kNoCode);

    for (const Header& h : all) {
        if (h.type != 4 && h.type != 9) continue;
        if (h.info == 0 || h.info >= count) throw ObjectError("it is broken or cut off");
        Section& s = o.sections[h.info];
        if (!s.loaded && !s.lines) continue;
        if (h.type == 9) throw ObjectError("it keeps its addresses in a way that this tool does not know");
        if (h.link != table) throw ObjectError("it is broken or cut off");
        const uint64_t many = h.size / 24;
        const View list = file.table(h.at, many, 24);
        for (uint64_t i = 0; i < many; ++i) {
            const uint32_t type = list.u32(i * 24 + 8), symbol = list.u32(i * 24 + 12);
            if (type == 0) continue;
            const auto known = o.machine == Machine::X64 ? elfX64(type) : elfArm64(type);
            if (!known) throw ObjectError("it has an address of a kind that this tool does not know, number " + std::to_string(type));
            if (symbol >= o.symbols.size()) throw ObjectError("it is broken or cut off");
            Relocation r;
            r.at = list.u64(i * 24);
            r.kind = known->kind;
            r.width = known->width;
            r.fromEnd = known->fromEnd;
            r.symbol = static_cast<int>(symbol);
            r.add = static_cast<int64_t>(list.u64(i * 24 + 16));
            if (o.symbols[symbol].kind == Symbol::Kind::Section) {
                r.section = o.symbols[symbol].section;
                r.symbol = -1;
                r.add = plus(r.add, o.symbols[symbol].at);
            }
            s.relocations.push_back(r);
        }
    }
    return o;
}

// ---- COFF, for Windows ----

constexpr std::string_view kBigObject("\xc7\xa1\xba\xd1\xee\xba\xa9\x4b\xaf\x20\xfa\xf6\x6a\xa4\xdc\xb8", 16);

Object readCoff(std::string_view bytes) {
    const View file(bytes);
    const bool special = file.u16(0) == 0 && file.u16(2) == 0xffff;
    const bool big = special && file.size() >= 56 && file.part(12, 16) == kBigObject;
    if (special && !big) throw ObjectError("it has no machine code. Built with /GL, or it is for a library");
    const uint16_t machine = file.u16(big ? 6 : 0);
    if (machine != 0x8664) throw ObjectError("it is for a processor that this tool does not know");
    Object o;
    const uint32_t count = big ? file.u32(44) : file.u16(2);
    const uint64_t symbolsAt = file.u32(big ? 48 : 8);
    const uint32_t symbols = file.u32(big ? 52 : 12);
    const uint64_t each = big ? 20 : 18;
    const uint64_t headersAt = big ? 56 : 20 + uint64_t{file.u16(16)};
    const View headers = file.table(headersAt, count, 40);
    const View list = file.table(symbolsAt, symbols, each);
    const uint64_t namesAt = symbolsAt + symbols * each;
    const View names(file.part(namesAt, namesAt > file.size() ? 1 : file.size() - namesAt));
    const auto shortName = [](std::string_view name) { return std::string(name.substr(0, name.find('\0'))); };

    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t h = uint64_t{i} * 40;
        Section s;
        s.name = shortName(headers.part(h, 8));
        if (s.name.size() > 1 && s.name[0] == '/' && s.name[1] >= '0' && s.name[1] <= '9') {
            uint64_t at = 0;
            for (size_t k = 1; k < s.name.size() && s.name[k] >= '0' && s.name[k] <= '9'; ++k) at = at * 10 + static_cast<uint64_t>(s.name[k] - '0');
            s.name = names.text(at);
        }
        const uint32_t flags = headers.u32(h + 36);
        s.code = (flags & 0x20000020) != 0;
        s.empty = (flags & 0x80) != 0;
        s.writable = (flags & 0x80000000) != 0;
        // Debug information goes away at the end, and .drectve is for the linker.
        s.loaded = (flags & 0x02000a00) == 0 && !startsWith(s.name, ".debug");
        s.size = headers.u32(h + 16);
        if (!s.empty && s.size > 0) s.bytes = file.part(headers.u32(h + 20), s.size);
        s.lines = s.name == ".debug_line";
        s.perThread = isOneOf(s.name, {".tls"});
        if (isOneOf(s.name, {".pdata"})) s.unwind = Section::Unwind::Entries12;
        s.chained = startsWith(s.name, ".CRT$X") || isOneOf(s.name, {".ctors", ".dtors"});
        s.own = s.loaded && !s.chained && !isOneOf(s.name, {".text", ".data", ".rdata", ".bss", ".tls", ".xdata", ".pdata", ".voltbl", ".chks64"});
        uint64_t many = headers.u16(h + 32), at = headers.u32(h + 24);
        if (many == 0xffff && (flags & 0x01000000) != 0) {
            many = file.u32(at);
            if (many == 0) throw ObjectError("it is broken or cut off");
            --many;
            at += 10;
        }
        const View relocations = file.table(at, many, 10);
        for (uint64_t k = 0; k < many && (s.loaded || s.lines); ++k) {
            Relocation r;
            r.at = relocations.u32(k * 10);
            r.symbol = static_cast<int>(std::min<uint32_t>(relocations.u32(k * 10 + 4), 0x7fffffff));
            const uint16_t type = relocations.u16(k * 10 + 8);
            if (type == 0) continue;
            if (type > 11) throw ObjectError("it has an address of a kind that this tool does not know, number " + std::to_string(type));
            r.width = type == 1 ? 8 : type == 10 ? 2 : 4;
            r.kind = type == 1 ? uint32_t{kAbsolute} : type >= 4 && type <= 9 ? uint32_t{kRelative} : uint32_t{type};
            if (type >= 4 && type <= 9) r.behind = type;
            if (s.empty) throw ObjectError("it is broken or cut off");
            r.add = View(s.bytes).signedNumber(r.at, r.width);
            s.relocations.push_back(r);
        }
        o.sections.push_back(std::move(s));
    }

    for (uint32_t i = 0; i < symbols; ++i) {
        const uint64_t at = i * each;
        Symbol s;
        s.name = list.u32(at) == 0 ? names.text(list.u32(at + 4)) : shortName(list.part(at, 8));
        const uint32_t value = list.u32(at + 8);
        const int64_t section = big ? list.signedNumber(at + 12, 4) : list.signedNumber(at + 12, 2);
        const uint64_t rest = big ? at + 16 : at + 14;
        const uint16_t type = list.u16(rest);
        const uint8_t storage = list.u8(rest + 2), more = list.u8(rest + 3);
        s.seen = storage == 2 ? Symbol::Seen::Global : storage == 105 ? Symbol::Seen::Weak : Symbol::Seen::Local;
        if (section > 0) {
            if (section > static_cast<int64_t>(count)) throw ObjectError("it is broken or cut off");
            s.section = static_cast<int>(section - 1);
            s.at = value;
            const Section& in = o.sections[static_cast<size_t>(s.section)];
            if (storage == 3 && value == 0 && more > 0 && s.name == in.name) s.kind = Symbol::Kind::Section;
            else if ((type & 0x30) == 0x20) s.kind = Symbol::Kind::Function;
            else if (storage == 6) s.kind = Symbol::Kind::Unknown;
            else if (!in.code) s.kind = Symbol::Kind::Variable;
        } else if (section == 0 && value > 0 && storage == 2) {
            s.common = true;
            s.kind = Symbol::Kind::Variable;
            s.size = value;
        } else if (storage == 103 || section < 0) {
            s.kind = Symbol::Kind::File;
        }
        o.symbols.push_back(std::move(s));
        // The entries behind it belong to it. They keep their number.
        for (uint32_t k = 0; k < more && i + 1 < symbols; ++k, ++i) {
            Symbol none;
            none.kind = Symbol::Kind::File;
            o.symbols.push_back(std::move(none));
        }
    }

    // The linker takes one of several equal sections. That makes the symbol in it a weak one.
    std::vector<bool> oneOfMany(count);
    for (size_t i = 0; i < o.symbols.size(); ++i)
        if (o.symbols[i].kind == Symbol::Kind::Section && i + 1 < o.symbols.size() && (headers.u32(static_cast<uint64_t>(o.symbols[i].section) * 40 + 36) & 0x1000) != 0) {
            const uint8_t choice = list.u8((i + 1) * each + 14);
            if (choice != 1 && choice != 0) oneOfMany[static_cast<size_t>(o.symbols[i].section)] = true;
        }
    for (Symbol& s : o.symbols)
        if (s.section >= 0 && s.seen == Symbol::Seen::Global && oneOfMany[static_cast<size_t>(s.section)]) s.seen = Symbol::Seen::Weak;
    for (Section& s : o.sections)
        for (Relocation& r : s.relocations) {
            if (r.symbol < 0 || r.symbol >= static_cast<int>(o.symbols.size())) throw ObjectError("it is broken or cut off");
            const Symbol& target = o.symbols[static_cast<size_t>(r.symbol)];
            if (target.kind == Symbol::Kind::Section) {
                r.section = target.section;
                r.symbol = -1;
            }
        }
    return o;
}

// ---- Mach-O, for macOS ----

bool isKnownMacho(std::string_view name) {
    if (startsWith(name, "__TEXT,__literal") || startsWith(name, "__DATA,__objc_") || startsWith(name, "__DATA,__thread_") || startsWith(name, "__DATA_CONST,") || startsWith(name, "__TEXT,__swift")) return true;
    for (const char* known : {"__TEXT,__text", "__TEXT,__const", "__TEXT,__cstring", "__TEXT,__ustring", "__TEXT,__textcoal_nt", "__TEXT,__const_coal", "__TEXT,__StaticInit", "__TEXT,__gcc_except_tab", "__TEXT,__eh_frame", "__TEXT,__constg_swiftt",
                              "__DATA,__data", "__DATA,__bss", "__DATA,__common", "__DATA,__const", "__DATA,__cfstring", "__DATA,__datacoal_nt", "__DATA,__got", "__DATA,__la_symbol_ptr", "__DATA,__nl_symbol_ptr"})
        if (name == known) return true;
    return false;
}

Object readMacho(std::string_view bytes) {
    const View file(bytes);
    if (file.u32(0) != 0xfeedfacf) throw ObjectError("it is for a processor that this tool does not know");
    Object o;
    o.underscores = true;
    const uint32_t processor = file.u32(4);
    if (processor == 0x01000007) o.machine = Machine::X64;
    else if (processor == 0x0100000c) o.machine = Machine::Arm64;
    else throw ObjectError("it is for a processor that this tool does not know");
    if (file.u32(12) != 1) throw ObjectError("it is a finished program or library, not an object file");
    const uint32_t commands = file.u32(16);
    struct Header {
        uint64_t address, relocationsAt, relocations;
    };
    std::vector<Header> all;
    uint64_t symbolsAt = 0, symbols = 0, namesAt = 0, namesSize = 0;
    bool haveSymbols = false;
    uint64_t at = 32;
    for (uint32_t i = 0; i < commands; ++i) {
        const uint32_t command = file.u32(at), size = file.u32(at + 4);
        if (size < 8) throw ObjectError("it is broken or cut off");
        const View body(file.part(at, size));
        if (command == 0x19) {
            const uint32_t count = body.u32(64);
            const View list = body.table(72, count, 80);
            for (uint32_t k = 0; k < count; ++k) {
                const uint64_t h = uint64_t{k} * 80;
                const auto name = [&](uint64_t where) {
                    const std::string_view text = list.part(where, 16);
                    return std::string(text.substr(0, text.find('\0')));
                };
                const std::string segment = name(h + 16);
                Section s;
                s.name = segment + "," + name(h);
                s.size = list.u64(h + 40);
                const uint32_t flags = list.u32(h + 64), type = flags & 0xff;
                s.empty = type == 1 || type == 12 || type == 18;
                if (!s.empty) s.bytes = file.part(list.u32(h + 48), s.size);
                s.code = (flags & 0x80000400) != 0;
                s.loaded = (flags & 0x02000000) == 0 && segment != "__DWARF" && segment != "__LLVM" && segment != "__LD";
                s.writable = segment == "__DATA" && s.name != "__DATA,__const" && s.name != "__DATA,__cfstring";
                s.strings = type == 2;
                s.perThread = type >= 17 && type <= 19;
                s.constants = type == 3 ? 4 : type == 4 ? 8 : type == 14 ? 16 : 0;
                s.chained = type == 9 || type == 10 || type == 21 || type == 22;
                s.own = s.loaded && !s.chained && !isKnownMacho(s.name);
                s.lines = s.name == "__DWARF,__debug_line";
                if (s.name == "__TEXT,__eh_frame") s.unwind = Section::Unwind::Frames;
                if (s.name == "__LD,__compact_unwind") s.unwind = Section::Unwind::Entries32;
                all.push_back({list.u64(h + 32), list.u32(h + 56), list.u32(h + 60)});
                o.sections.push_back(std::move(s));
            }
        } else if (command == 2) {
            symbolsAt = body.u32(8);
            symbols = body.u32(12);
            namesAt = body.u32(16);
            namesSize = body.u32(20);
            haveSymbols = true;
        }
        at += size;
    }
    if (!haveSymbols) {
        needNothing(o);
        return o;
    }
    const View names(file.part(namesAt, namesSize));
    const View list = file.table(symbolsAt, symbols, 16);
    for (uint64_t i = 0; i < symbols; ++i) {
        Symbol s;
        s.name = names.size() == 0 ? "" : names.text(list.u32(i * 16));
        const uint8_t type = list.u8(i * 16 + 4), section = list.u8(i * 16 + 5);
        const uint16_t about = list.u16(i * 16 + 6);
        const uint64_t value = list.u64(i * 16 + 8);
        if ((type & 0xe0) != 0) {
            s.kind = Symbol::Kind::File;  // for the debugger
        } else if ((type & 0x0e) == 0x0e) {
            if (section == 0 || section > all.size()) throw ObjectError("it is broken or cut off");
            s.section = section - 1;
            const uint64_t start = all[static_cast<size_t>(s.section)].address;
            if (value < start) throw ObjectError("it has a symbol outside of its section");
            s.at = value - start;
            s.seen = (type & 1) == 0 ? Symbol::Seen::Local : (about & 0x80) != 0 ? Symbol::Seen::Weak : Symbol::Seen::Global;
            s.kind = o.sections[static_cast<size_t>(s.section)].code ? Symbol::Kind::Function : Symbol::Kind::Variable;
        } else {
            s.seen = Symbol::Seen::Global;
            if ((type & 0x0e) == 0 && value > 0) {
                s.common = true;
                s.kind = Symbol::Kind::Variable;
                s.size = value;
            }
        }
        o.symbols.push_back(std::move(s));
    }

    const auto sectionAt = [&](uint64_t address, int hint) -> std::pair<int, int64_t> {
        // The address one behind the end still belongs to it.
        if (hint < 1 || hint > static_cast<int>(all.size())) throw ObjectError("it is broken or cut off");
        return {hint - 1, static_cast<int64_t>(address - all[static_cast<size_t>(hint - 1)].address)};
    };
    for (size_t i = 0; i < all.size(); ++i) {
        Section& s = o.sections[i];
        if (!s.loaded && !s.lines && s.unwind == Section::Unwind::None) continue;
        const View some = file.table(all[i].relocationsAt, all[i].relocations, 8);
        const View inside(s.bytes);
        std::optional<int64_t> added;
        std::optional<Relocation> taken;
        for (uint64_t k = 0; k < all[i].relocations; ++k) {
            const uint32_t where = some.u32(k * 8), rest = some.u32(k * 8 + 4);
            if ((where & 0x80000000) != 0) throw ObjectError("it keeps its addresses in a way that this tool does not know");
            const uint32_t number = rest & 0xffffff, type = rest >> 28;
            const bool relative = (rest >> 24 & 1) != 0, external = (rest >> 27 & 1) != 0;
            Relocation r;
            r.at = where;
            r.width = 1 << (rest >> 25 & 3);
            const bool arm = o.machine == Machine::Arm64;
            if (arm && type == 10) {  // the number that belongs to the next one
                added = static_cast<int64_t>(static_cast<int32_t>((number ^ 0x800000u) - 0x800000u));
                continue;
            }
            if (type > 9) throw ObjectError("it has an address of a kind that this tool does not know, number " + std::to_string(type));
            const bool inInstruction = arm && type >= 2 && type != 7;
            const int64_t field = inInstruction ? 0 : inside.signedNumber(r.at, r.width);
            if (type == (arm ? 1u : 5u)) {  // SUBTRACTOR, the next one says from what
                if (external) {
                    r.minus = static_cast<int>(number);
                } else {
                    r.minusSection = static_cast<int>(number) - 1;
                    r.minusAt = 0;
                    if (r.minusSection < 0) throw ObjectError("it is broken or cut off");
                }
                taken = r;
                continue;
            }
            const uint32_t plain = type;
            if (arm) r.kind = plain == 0 ? kAbsolute : plain == 2 ? kRelative : plain;
            else r.kind = plain == 0 ? kAbsolute : plain == 1 || plain == 2 || (plain >= 6 && plain <= 8) ? kRelative : plain == 3 || plain == 4 ? kThroughTable : kOther + plain;
            const int behind = !arm && plain >= 6 && plain <= 8 ? 1 << (plain - 6) : 0;
            if (external) {
                r.symbol = static_cast<int>(number);
                r.add = plus(added.value_or(field), static_cast<uint64_t>(behind));
            } else {
                if (inInstruction) throw ObjectError("it keeps its addresses in a way that this tool does not know");
                const uint64_t end = all[i].address + r.at + static_cast<uint64_t>(r.width + behind);
                const auto [section, offset] = sectionAt(relative ? end + static_cast<uint64_t>(field) : static_cast<uint64_t>(field), static_cast<int>(number));
                r.section = section;
                r.add = offset;
            }
            if (taken) {
                if (taken->at != r.at || taken->width != r.width) throw ObjectError("it is broken or cut off");
                r.minus = taken->minus;
                r.minusSection = taken->minusSection;
                r.minusAt = taken->minusAt;
            }
            taken.reset();
            added.reset();
            s.relocations.push_back(r);
        }
        if (taken || added) throw ObjectError("it is broken or cut off");
    }
    return o;
}

// ---- DWARF, only the numbers of the lines ----

void readLines(Object& o, const Section& s) {
    const View all(s.bytes);
    for (uint64_t unit = 0; unit < all.size();) {
        const uint64_t size = all.u32(unit);
        if (size >= 0xfffffff0) throw ObjectError("it has debug information of 64 bits");
        const View v(all.part(0, unit + 4 + size));
        uint64_t at = unit + 4;
        const uint16_t version = v.u16(at);
        if (version < 2 || version > 5) throw ObjectError("it has unknown debug information");
        at += version >= 5 ? 4 : 2;
        const uint64_t program = at + 4 + v.u32(at);
        at += 4;
        const uint64_t least = v.u8(at);  // the size of the shortest instruction
        at += version >= 4 ? 3 : 2;
        const int base = static_cast<int>(v.signedNumber(at, 1));
        const unsigned range = v.u8(at + 1), firstSpecial = v.u8(at + 2);
        if (range == 0 || firstSpecial == 0) throw ObjectError("it is broken or cut off");
        const uint64_t arguments = at + 3;
        at = program;
        const auto packed = [&] {
            uint64_t n = 0;
            for (int shift = 0;; shift += 7) {
                const uint8_t b = v.u8(at++);
                if (shift < 64) n |= static_cast<uint64_t>(b & 127) << shift;
                if ((b & 128) == 0) return std::pair(n, shift + 7 < 64 && (b & 64) != 0 ? n | ~uint64_t{0} << (shift + 7) : n);  // without and with a sign
            }
        };
        int section = -1;
        uint64_t place = 0;
        uint32_t line = 1;
        const auto add = [&](uint32_t number) {
            if (section >= 0) o.lines.push_back({section, number, place});
        };
        while (at < v.size()) {
            const uint8_t code = v.u8(at++);
            if (code >= firstSpecial) {
                const unsigned n = static_cast<unsigned>(code - firstSpecial);
                place += n / range * least;
                line += static_cast<uint32_t>(base + static_cast<int>(n % range));
                add(line);
            } else if (code == 0) {
                const uint64_t length = packed().first, next = at + length;
                if (length == 0 || length > v.size() - at) throw ObjectError("it is broken or cut off");
                const uint8_t what = v.u8(at);
                if (what == 1) {
                    add(0);
                    section = -1;
                    place = 0;
                    line = 1;
                } else if (what == 2) {
                    const auto r = std::lower_bound(s.relocations.begin(), s.relocations.end(), at + 1, [](const Relocation& x, uint64_t y) { return x.at < y; });
                    section = -1;
                    if (r != s.relocations.end() && r->at == at + 1) {
                        section = r->section;
                        place = static_cast<uint64_t>(r->add);
                        if (r->symbol >= 0) {
                            section = o.symbols[static_cast<size_t>(r->symbol)].section;
                            place += o.symbols[static_cast<size_t>(r->symbol)].at;
                        }
                    }
                }
                at = next;
            } else if (code == 1) {
                add(line);
            } else if (code == 2) {
                place += packed().first * least;
            } else if (code == 3) {
                line += static_cast<uint32_t>(packed().second);
            } else if (code == 8) {
                place += (255u - firstSpecial) / range * least;
            } else if (code == 9) {
                place += v.u16(at);
                at += 2;
            } else {
                for (unsigned k = v.u8(arguments + code - 1); k > 0; --k) packed();
            }
        }
        unit += 4 + size;
    }
    std::stable_sort(o.lines.begin(), o.lines.end(), [](const LineStart& a, const LineStart& b) { return std::pair(a.section, a.at) < std::pair(b.section, b.at); });
}

enum class Format { None, Elf, Coff, Macho, Bitcode, Fat };

Format formatOf(std::string_view start) {
    if (startsWith(start, "\x7f" "ELF")) return Format::Elf;
    if (startsWith(start, "\xcf\xfa\xed\xfe") || startsWith(start, "\xce\xfa\xed\xfe")) return Format::Macho;
    if (startsWith(start, "BC\xc0\xde") || startsWith(start, "\xde\xc0\x17\x0b")) return Format::Bitcode;
    if (start.size() >= 20) {
        const View v(start);
        const uint16_t machine = v.u16(0);
        // Text and pictures can start with the number of a processor by accident, so more of the header has to fit.
        if ((machine == 0x8664 || machine == 0xaa64 || machine == 0x14c || machine == 0x1c4) && v.u16(16) == 0 && (v.u16(18) & 0x2002) == 0) return Format::Coff;
        if (machine == 0 && v.u16(2) == 0xffff && start.size() >= 28) {
            if (v.part(12, 16) == kBigObject) return Format::Coff;
            const uint16_t processor = v.u16(6);
            if (v.u16(4) >= 1 && (processor == 0 || processor == 0x8664 || processor == 0xaa64 || processor == 0x14c)) return Format::Coff;
        }
    }
    return Format::None;
}

}  // namespace

bool looksLikeObject(std::string_view start) {
    const Format format = formatOf(start);
    if (format == Format::None) return false;
    // Programs and libraries start the same way.
    if (format == Format::Elf) return start.size() < 18 || start[5] == 2 || (start[16] == 1 && start[17] == 0);
    if (format == Format::Macho) return start.size() < 16 || View(start).u32(12) == 1;
    return true;
}

Object readObject(std::string_view bytes) {
    Object o;
    switch (formatOf(bytes.substr(0, kObjectStart))) {
        case Format::Elf: o = readElf(bytes); break;
        case Format::Coff: o = readCoff(bytes); break;
        case Format::Macho: o = readMacho(bytes); break;
        case Format::Bitcode: throw ObjectError(kNoCode);
        default: throw ObjectError("it is not an object file");
    }
    finish(o);
    // Broken debug information is no reason not to compare the code.
    try {
        for (const Section& s : o.sections)
            if (s.lines) readLines(o, s);
    } catch (const ObjectError&) {
        o.lines.clear();
    }
    return o;
}

}  // namespace rsmo
