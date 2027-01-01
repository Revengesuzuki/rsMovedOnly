// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "objects.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "machine.h"
#include "object.h"

// Each function and variable becomes a form that does not depend on its address: the instructions without the addresses in them, and next to
// them the names or the contents of what these addresses stand for. Two pieces are the same when their forms are.

namespace rsmo {

namespace {

bool startsWith(std::string_view text, std::string_view start) { return text.substr(0, start.size()) == start; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

void append(std::string& out, uint64_t n, int bytes) {
    for (int i = 0; i < bytes; ++i) out += static_cast<char>(n >> (i * 8) & 255);
}

// Numbers from a file can be anything, so they wrap around.
int64_t sum(int64_t a, int64_t b) { return static_cast<int64_t>(static_cast<uint64_t>(a) + static_cast<uint64_t>(b)); }

uint32_t number32(std::string_view text, size_t at) {
    uint32_t n = 0;
    for (size_t i = 4; i-- > 0;) n = n << 8 | static_cast<unsigned char>(text[at + i]);
    return n;
}

// Texts and their numbers. Equal texts have the same number, on both sides.
class Table {
public:
    int of(std::string text) {
        const auto [it, isNew] = numbers_.try_emplace(std::move(text), static_cast<int>(texts_.size()));
        if (isNew) texts_.push_back(&it->first);
        return it->second;
    }
    const std::string& text(int number) const { return *texts_[static_cast<size_t>(number)]; }

private:
    std::unordered_map<std::string, int> numbers_;
    std::vector<const std::string*> texts_;
};

// What an address in the code stands for. The first letter of its text in the table says what kind it is.
constexpr char kNamed = 'n', kText = 's', kData = 'd', kZeros = 'z', kLoop = 'l';

struct Reference {
    int target = 0;
    uint32_t kind = 0;
    int64_t add = 0;
    bool operator==(const Reference&) const = default;
};

// A form starts with one of these letters. Steps follow: a byte with the size and marks, the bytes, and for a jump inside of the function the number of the step it goes to.
constexpr char kInstructions = 'i', kBytes = 'b';
constexpr unsigned kSizeOfStep = 15, kReferences = 3, kJumps = 0x40;

struct Shape {
    std::string about;  // is it code, can it be written, its section when that has a name of its own
    std::string form;
    std::vector<Reference> references;
};

struct Step {
    std::string_view bytes;
    int64_t goesTo = -1;
    size_t firstReference = 0, references = 0;
};

std::vector<Step> stepsOf(const Shape& shape) {
    std::vector<Step> steps;
    size_t reference = 0;
    const std::string_view form = shape.form;
    for (size_t at = 1; at < form.size();) {
        const unsigned mark = static_cast<unsigned char>(form[at++]);
        Step s;
        s.bytes = form.substr(at, mark & kSizeOfStep);
        at += mark & kSizeOfStep;
        s.firstReference = reference;
        s.references = mark >> 4 & kReferences;
        reference += s.references;
        if ((mark & kJumps) != 0) {
            s.goesTo = number32(form, at);
            at += 4;
        }
        steps.push_back(s);
    }
    return steps;
}

struct Piece {
    enum class Kind { Function, Variable, Content } kind = Kind::Function;  // Content: data without a name that uses something. It is no piece of its own for the report
    Symbol::Seen seen = Symbol::Seen::Local;
    bool writable = false;
    int key = 0;    // plainName in the table
    int name = 0;   // as it is in the file
    int shape = 0;
    int file = 0;
    // What it refers to, in the same order for pieces with the same shape: a piece that only this object file can see, or -1.
    std::vector<int> uses;
    // References that can also mean the end of a variable or a place in front of one: which one it is in the shape, and what it would be then.
    std::vector<std::pair<size_t, Reference>> ends;
    std::vector<uint32_t> lines;  // the line of the source for each step, when there is debug information
};

const char* const kAssert[] = {"__assert_fail", "__assert", "__assert_perror_fail", "_assert", "_wassert", "__assert_rtn", "___assert_rtn", "__assert_func", "__imp__assert", "__imp__wassert", "__assert2", "___assert"};

}  // namespace

std::string plainName(const std::string& name) {
    std::string out;
    for (size_t at = 0; at < name.size();) {
        if (name[at] == '.' && at > 0 && at + 1 < name.size() && isDigit(name[at + 1])) {
            size_t end = at + 1;
            while (end < name.size() && isDigit(name[end])) ++end;
            if (end == name.size() || name[end] == '.') {
                at = end;
                continue;
            }
        }
        out += name[at++];
    }
    if (const std::string_view alias = ".localalias"; out.size() > alias.size() && out.compare(out.size() - alias.size(), alias.size(), alias) == 0) out.resize(out.size() - alias.size());
    // _ZL1fv is a static f(), and _Z1fv is one that others see. Also _ZN1aL1fEv in a namespace.
    const size_t start = startsWith(out, "__Z") ? 3 : startsWith(out, "_Z") ? 2 : 0;
    if (start > 0) {
        const std::string mangled = std::move(out);
        out = mangled.substr(0, start);
        const auto digit = [&](size_t at) { return at < mangled.size() && isDigit(mangled[at]); };
        for (size_t at = start; at < mangled.size();) {
            if (digit(at)) {  // the length of a name, and the name
                size_t size = 0, end = at;
                while (digit(end) && size < mangled.size()) size = size * 10 + static_cast<size_t>(mangled[end++] - '0');
                end = std::min(mangled.size(), end + size);
                out.append(mangled, at, end - at);
                at = end;
            } else if (mangled[at] == 'L' && digit(at + 1)) {
                ++at;
            } else if (digit(at + 1)) {  // S1_, T0_, A10_ and i5E: numbers that are no lengths
                const size_t end = std::min(mangled.find_first_of("_E", at), mangled.size() - 1) + 1;
                const bool count = mangled[at] == 'S' || mangled[at] == 'T' || mangled[at] == 'A' || (mangled[at] >= 'a' && mangled[at] <= 'z' && at > 0 && mangled[at - 1] == 'L');
                if (count) out.append(mangled, at, end - at);
                else out += mangled[at];
                at = count ? end : at + 1;
            } else {
                out += mangled[at++];
            }
        }
    }
    // Nothing but a name: a variable outside of all namespaces. With static it is _ZL1v, and without it is v.
    if (start > 0 && start < out.size() && isDigit(out[start])) {
        size_t size = 0, at = start;
        while (at < out.size() && isDigit(out[at]) && size < out.size()) size = size * 10 + static_cast<size_t>(out[at++] - '0');
        if (size > 0 && size == out.size() - at) out = std::string(start - 2, '_') + out.substr(at);
    }
    // For Windows it is ?v@@3HA, and with static Clang leaves the name as it is.
    if (const size_t end = out.find("@@3"); end != std::string::npos && end > 1 && out[0] == '?' && out.find_first_of("?@$", 1) == end) out = out.substr(1, end - 1);
    // These have the name of the first function or of the file.
    for (const char* one : {"_GLOBAL__sub_I_", "_GLOBAL__sub_D_", "_GLOBAL__I_", "_GLOBAL__D_"}) {
        const size_t at = out.find(one);
        if (at <= 1) out.resize(at + std::string_view(one).size());
    }
    return out;
}

bool namesSource(const std::string& text) {
    std::string_view path = text;
    size_t digits = path.size();
    while (digits > 0 && isDigit(path[digits - 1])) --digits;
    if (digits > 1 && digits < path.size() && path[digits - 1] == ':') path = path.substr(0, digits - 1);
    if (path.size() > 4096 || std::any_of(path.begin(), path.end(), [](char c) { return static_cast<unsigned char>(c) < 32; })) return false;
    const std::string_view name = path.substr(path.find_last_of("/\\") + 1);
    const size_t dot = name.rfind('.');
    if (dot == 0 || dot == std::string_view::npos || name.find(' ') != std::string_view::npos) return false;
    std::string end(name.substr(dot + 1));
    for (char& c : end)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    for (const char* known : {"c", "cc", "cpp", "cxx", "c++", "h", "hh", "hpp", "hxx", "h++", "inl", "inc", "ipp", "tcc", "tpp", "m", "mm", "ino", "cu", "cppm", "ixx", "def"})
        if (end == known) return true;
    return false;
}

struct Builds::Inside {
    Table names;    // names and contents
    Table shapeKeys;
    std::vector<Shape> shapes;
    struct Half {
        std::vector<Piece> pieces;
        std::vector<std::string> files;
        std::set<int> chained;  // names of functions that run before or after main
        std::set<std::string> compilers;
    } halves[2];
    std::optional<Machine> machine;

    int shapeOf(Shape shape) {
        std::string key = shape.about;
        append(key, shape.form.size(), 8);
        key += shape.form;
        for (const Reference& r : shape.references) {
            append(key, static_cast<uint64_t>(r.target), 4);
            append(key, r.kind, 4);
            append(key, static_cast<uint64_t>(r.add), 8);
        }
        const int number = shapeKeys.of(std::move(key));
        if (number == static_cast<int>(shapes.size())) shapes.push_back(std::move(shape));
        return number;
    }
};

namespace {

// Takes one object file apart.
class Reader {
public:
    Reader(const Object& object, Table& names, size_t bytes) : o_(object), names_(names), work_(bytes * 64 + 50'000'000) {}

    struct Found {
        Piece piece;
        Shape shape;
    };
    std::vector<Found> read();
    std::vector<int> chained();

private:
    // A function or a variable with a name.
    struct Named {
        int symbol = 0;
        int section = -1;
        uint64_t start = 0, end = 0;
        bool sized = false;
        bool open = false;  // a constant whose size nobody knows. What is behind it can be one without a name
        int key = 0;
        std::vector<uint32_t> steps;  // where the instructions start, without the ones that only fill space
        std::vector<Instruction> instructions;  // all of them
        std::vector<uint32_t> calls;            // where they start
        bool readable = false;        // it starts with instructions
        uint64_t codeEnd = 0;         // and they go up to here. Tables for a switch can follow
        int exceptionSection = -1;
        uint64_t exceptionAt = 0;
    };
    struct Resolved {
        Reference reference;
        int uses = -1;
        int endOf = -1;         // it can also mean the end of this one
        uint64_t at = 0;
        int frontOf = -1;       // or a place in front of this one
        int insideOf = -1;      // or a part of this one
    };
    struct Content {
        int target = 0;
        int number = -1;  // of the piece for it, when it uses something that only this object file can see
        int depth = 0;    // while it is being read
    };

    bool isMadeUp(const std::string& name) const {
        if (name.empty() || name[0] == '$' || startsWith(name, ".L") || startsWith(name, "??_C@") || startsWith(name, "GCC_except_table")) return true;
        return o_.underscores && name[0] != '_';
    }
    void spend(uint64_t n) {
        if (n > work_) throw ObjectError("it would take too long to read");
        work_ -= n;
    }
    const Section& in(int section) const { return o_.sections[static_cast<size_t>(section)]; }
    void sortNamed();
    void findNamed();
    void findExceptions();
    void decodeAll();
    void findAnchors();
    int ownerOf(int section, uint64_t at, int* endOf);
    Content& contentAt(int section, uint64_t at);
    int pieceFor(int content, std::vector<int> uses);
    std::string describe(int section, uint64_t start, uint64_t end, std::vector<int>& uses);
    std::string describeExceptions(int section, uint64_t start, uint64_t end, const Named& function, std::vector<int>& uses);
    Resolved toPlace(int section, uint64_t at, uint32_t kind);
    // from: the end of the instruction, or nothing for data that starts at start.
    std::vector<Resolved> resolve(const Relocation& r, std::optional<uint64_t> instructionEnd, uint64_t start);
    std::vector<Relocation>::const_iterator firstFrom(int section, uint64_t at) const {
        const auto& all = in(section).relocations;
        return std::lower_bound(all.begin(), all.end(), at, [](const Relocation& r, uint64_t a) { return r.at < a; });
    }
    void bytesInto(Shape& shape, const Named& n, uint64_t from, std::vector<Resolved>& found);
    Shape shapeOf(const Named& n, Piece& piece);

    const Object& o_;
    Table& names_;
    uint64_t work_;
    std::vector<Named> named_;
    std::vector<std::vector<int>> inSection_;                // numbers of named_, by their start
    std::vector<std::vector<uint64_t>> reach_;               // the furthest end up to here
    std::vector<std::vector<uint64_t>> anchors_;             // places that something refers to
    std::vector<std::unordered_map<uint64_t, Content>> contents_;
    std::vector<int> ofSymbol_;
    int depth_ = 0;
    Content loop_;
    std::vector<Found> more_;  // behind the ones with a name
};

void Reader::sortNamed() {
    for (size_t k = 0; k < inSection_.size(); ++k) {
        auto& list = inSection_[k];
        std::sort(list.begin(), list.end(), [&](int a, int b) {
            const Named &x = named_[static_cast<size_t>(a)], &y = named_[static_cast<size_t>(b)];
            if (x.start != y.start) return x.start < y.start;
            if (x.end != y.end) return x.end > y.end;
            // The last one is found first. Most often code reaches a place by its address when the name for it is a local one.
            const bool one = o_.symbols[static_cast<size_t>(x.symbol)].seen == Symbol::Seen::Local, other = o_.symbols[static_cast<size_t>(y.symbol)].seen == Symbol::Seen::Local;
            if (one != other) return other;
            return x.symbol > y.symbol;
        });
        reach_[k].clear();
        uint64_t reach = 0;
        for (const int n : list) reach_[k].push_back(reach = std::max(reach, named_[static_cast<size_t>(n)].end));
    }
}

void Reader::findNamed() {
    ofSymbol_.assign(o_.symbols.size(), -1);
    inSection_.resize(o_.sections.size());
    reach_.resize(o_.sections.size());
    std::vector<int> labels;
    const auto take = [&](int i) {
        const Symbol& s = o_.symbols[static_cast<size_t>(i)];
        Named n;
        n.symbol = i;
        n.section = s.section;
        n.start = s.at;
        n.sized = s.size.has_value();
        n.end = s.at + s.size.value_or(0);
        n.key = names_.of(kNamed + plainName(s.name));
        ofSymbol_[static_cast<size_t>(i)] = static_cast<int>(named_.size());
        if (s.section >= 0) inSection_[static_cast<size_t>(s.section)].push_back(static_cast<int>(named_.size()));
        named_.push_back(std::move(n));
    };
    for (size_t i = 0; i < o_.symbols.size(); ++i) {
        const Symbol& s = o_.symbols[i];
        if (s.kind == Symbol::Kind::Section || s.kind == Symbol::Kind::File || isMadeUp(s.name)) continue;
        if (!s.common && (s.section < 0 || !in(s.section).loaded || in(s.section).unwind != Section::Unwind::None)) continue;
        if (s.kind == Symbol::Kind::Unknown && !s.size) labels.push_back(static_cast<int>(i));
        else take(static_cast<int>(i));
    }
    sortNamed();
    // A label inside of a function is no piece of its own.
    std::vector<int> outside;
    for (const int i : labels) {
        const Symbol& s = o_.symbols[static_cast<size_t>(i)];
        if (ownerOf(s.section, s.at, nullptr) < 0) outside.push_back(i);
    }
    for (const int i : outside) take(i);
    sortNamed();
    // Without a size it goes up to the next one.
    for (size_t k = 0; k < inSection_.size(); ++k) {
        const auto& list = inSection_[k];
        uint64_t next = in(static_cast<int>(k)).size;
        for (size_t i = list.size(); i-- > 0;) {
            Named& n = named_[static_cast<size_t>(list[i])];
            if (!n.sized) {
                n.end = next;
                n.open = !in(n.section).code && !in(n.section).writable && !in(n.section).empty;
            }
            if (i > 0 && named_[static_cast<size_t>(list[i - 1])].start < n.start) next = n.start;
        }
    }
    sortNamed();
}

// The piece that has this place, or -1. endOf: one that ends there, when another one starts or none does.
int Reader::ownerOf(int section, uint64_t at, int* endOf) {
    const auto& list = inSection_[static_cast<size_t>(section)];
    const auto& reach = reach_[static_cast<size_t>(section)];
    auto it = std::upper_bound(list.begin(), list.end(), at, [&](uint64_t a, int n) { return a < named_[static_cast<size_t>(n)].start; });
    int owner = -1;
    while (it != list.begin()) {
        --it;
        spend(1);
        const Named& n = named_[static_cast<size_t>(*it)];
        if (reach[static_cast<size_t>(it - list.begin())] < at) break;
        if (owner < 0 && (at < n.end || at == n.start)) owner = *it;
        if (endOf && *endOf < 0 && at == n.end && n.start < at) *endOf = *it;
        if (owner >= 0 && (!endOf || *endOf >= 0 || n.start < at)) break;
    }
    return owner;
}

void Reader::findExceptions() {
    std::map<std::pair<int, uint64_t>, std::pair<int, uint64_t>> found;
    const auto placeOf = [&](const Relocation& r) -> std::optional<std::pair<int, uint64_t>> {
        int section = r.section;
        int64_t at = r.add;
        if (r.symbol >= 0) {
            const Symbol& s = o_.symbols[static_cast<size_t>(r.symbol)];
            section = s.section;
            at = sum(at, static_cast<int64_t>(s.at));
        }
        if (section < 0 || at < 0 || static_cast<uint64_t>(at) > in(section).size) return std::nullopt;
        return std::pair(section, static_cast<uint64_t>(at));
    };
    for (size_t k = 0; k < o_.sections.size(); ++k) {
        const Section& s = o_.sections[k];
        const auto connect = [&](uint64_t functionAt, uint64_t exceptionFrom, uint64_t end) {
            const auto function = firstFrom(static_cast<int>(k), functionAt);
            const auto exception = firstFrom(static_cast<int>(k), exceptionFrom);
            if (function == s.relocations.end() || function->at != functionAt || exception == s.relocations.end() || exception->at >= end) return;
            const auto from = placeOf(*function), to = placeOf(*exception);
            if (from && to) found[*from] = *to;
        };
        if (s.unwind == Section::Unwind::Entries12)
            for (uint64_t at = 0; at + 12 <= s.size; at += 12) connect(at, at + 8, at + 12);
        if (s.unwind == Section::Unwind::Entries32)
            for (uint64_t at = 0; at + 32 <= s.size; at += 32) connect(at, at + 24, at + 32);
        if (s.unwind == Section::Unwind::Frames)
            for (uint64_t at = 0; at + 8 <= s.bytes.size();) {
                const uint64_t size = number32(s.bytes, at);
                if (size == 0) {
                    at += 4;
                    continue;
                }
                if (size < 4 || size > s.bytes.size() - at - 4) break;  // also the long form, which no compiler makes
                if (number32(s.bytes, at + 4) != 0) {
                    // The second address behind the one of the function. Some formats need two entries for one address.
                    connect(at + 8, at + 9, at + 4 + size);
                }
                at += 4 + size;
            }
    }
    for (Named& n : named_) {
        const auto it = found.find({n.section, n.start});
        if (n.section < 0 || it == found.end()) continue;
        n.exceptionSection = it->second.first;
        n.exceptionAt = it->second.second;
    }
}

void Reader::decodeAll() {
    for (Named& n : named_) {
        if (n.section < 0 || !in(n.section).code || in(n.section).empty) continue;
        const std::string_view bytes = in(n.section).bytes.substr(static_cast<size_t>(n.start), static_cast<size_t>(n.end - n.start));
        spend(bytes.size());
        size_t at = 0;
        n.readable = true;
        auto next = firstFrom(n.section, n.start);
        const auto last = in(n.section).relocations.end();
        while (at < bytes.size()) {
            const auto i = decode(o_.machine, bytes.substr(at));
            if (!i) {
                break;
            }
            // An address that the linker fills in has to be one of the numbers of the instruction.
            const uint64_t here = n.start + at, end = here + static_cast<uint64_t>(i->size);
            bool good = true;
            for (; next != last && next->at < end; ++next) {
                if (o_.machine == Machine::Arm64) {
                    if (next->at != here) good = false;
                    continue;
                }
                const auto is = [&](int where, int size) { return size > 0 && next->at == here + static_cast<uint64_t>(where) && next->width == size; };
                if (next->width > 0 && !is(i->offsetAt, i->offsetSize) && !is(i->immediateAt, i->immediateSize)) good = false;
            }
            if (!good) break;
            if (!i->nothing) n.steps.push_back(static_cast<uint32_t>(at));
            if (i->call) n.calls.push_back(static_cast<uint32_t>(at));
            n.instructions.push_back(*i);
            at += static_cast<size_t>(i->size);
        }
        n.readable = !n.steps.empty();
        if (!n.readable) n.instructions.clear();
        if (n.readable && !n.sized && at == bytes.size()) {
            // What fills the space up to the next function
            while (!n.instructions.empty()) {
                const Instruction& i = n.instructions.back();
                const char c = bytes[at - static_cast<size_t>(i.size)];
                if (!i.nothing && !(o_.machine == Machine::X64 && i.size == 1 && static_cast<unsigned char>(c) == 0xcc)) break;
                if (!i.nothing) n.steps.pop_back();
                at -= static_cast<size_t>(i.size);
                n.instructions.pop_back();
            }
            n.end = n.start + at;
        }
        n.codeEnd = n.start + at;
    }
}

// Something without a name goes up to the next place that something refers to.
void Reader::findAnchors() {
    anchors_.resize(o_.sections.size());
    contents_.resize(o_.sections.size());
    const auto add = [&](int section, int64_t at) {
        if (section >= 0 && at >= 0 && static_cast<uint64_t>(at) <= in(section).size) anchors_[static_cast<size_t>(section)].push_back(static_cast<uint64_t>(at));
    };
    const auto from = [&](const Relocation& r, int64_t behind) {
        if (r.section >= 0) add(r.section, sum(r.add, behind));
        else if (r.symbol >= 0 && o_.symbols[static_cast<size_t>(r.symbol)].section >= 0 && ofSymbol_[static_cast<size_t>(r.symbol)] < 0) add(o_.symbols[static_cast<size_t>(r.symbol)].section, sum(static_cast<int64_t>(o_.symbols[static_cast<size_t>(r.symbol)].at), sum(r.add, behind)));
    };
    for (const Symbol& s : o_.symbols)
        if (s.section >= 0 && s.kind != Symbol::Kind::Section) {
            add(s.section, static_cast<int64_t>(s.at));
            if (s.size) add(s.section, static_cast<int64_t>(s.at + *s.size));
        }
    std::vector<std::vector<bool>> used(o_.sections.size());
    for (size_t k = 0; k < o_.sections.size(); ++k) used[k].resize(o_.sections[k].relocations.size());
    for (const Named& n : named_) {
        if (!n.readable) continue;
        const auto& all = in(n.section).relocations;
        auto next = firstFrom(n.section, n.start);
        uint64_t at = n.start;
        for (const Instruction& i : n.instructions) {
            const uint64_t end = at + static_cast<uint64_t>(i.size);
            for (; next != all.end() && next->at < end; ++next) {
                from(*next, next->fromEnd || next->behind > 0 ? static_cast<int64_t>(end - next->at) - next->behind : 0);
                used[static_cast<size_t>(n.section)][static_cast<size_t>(next - all.begin())] = true;
            }
            at = end;
        }
    }
    for (size_t k = 0; k < o_.sections.size(); ++k)
        for (size_t i = 0; i < used[k].size(); ++i)
            // In a table the address counts from the start of the table, and such an anchor would be at a wrong place.
            if (!used[k][i] && !o_.sections[k].relocations[i].fromEnd && o_.sections[k].relocations[i].behind == 0) from(o_.sections[k].relocations[i], 0);
    for (const Named& n : named_)
        if (n.exceptionSection >= 0) add(n.exceptionSection, static_cast<int64_t>(n.exceptionAt));
    for (auto& list : anchors_) {
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
    }
    for (Named& n : named_) {
        if (!n.open) continue;
        const auto& list = anchors_[static_cast<size_t>(n.section)];
        const auto next = std::upper_bound(list.begin(), list.end(), n.start);
        if (next != list.end()) n.end = std::min(n.end, *next);
    }
    sortNamed();
}

Reader::Resolved Reader::toPlace(int section, uint64_t at, uint32_t kind) {
    Resolved r;
    r.at = at;
    r.reference.kind = kind;
    int endOf = -1;
    int owner = ownerOf(section, at, &endOf);
    if (owner < 0 && endOf >= 0 && (at == in(section).size || in(section).code)) {
        owner = endOf;
        endOf = -1;
    }
    if (owner >= 0 && named_[static_cast<size_t>(owner)].open && at > named_[static_cast<size_t>(owner)].start && at < in(section).size) {
        r.insideOf = owner;
        owner = -1;
    }
    if (owner >= 0) {
        const Named& n = named_[static_cast<size_t>(owner)];
        r.reference.target = n.key;
        r.reference.add = static_cast<int64_t>(at - n.start);
        if (n.readable && at >= n.codeEnd && n.codeEnd < n.end) {
            r.reference.add = static_cast<int64_t>(at - n.codeEnd);
            r.reference.kind += 400000;
        } else if (r.reference.add != 0 && n.readable) {
            // The number of the instruction, because jumps before it can be shorter somewhere else.
            const auto step = std::lower_bound(n.steps.begin(), n.steps.end(), at - n.start);
            r.reference.add = step - n.steps.begin();
            r.reference.kind += 100000;
        }
        r.uses = o_.symbols[static_cast<size_t>(n.symbol)].seen == Symbol::Seen::Local ? owner : -1;
        r.endOf = endOf;
        return r;
    }
    const Content& c = contentAt(section, at);
    if (!in(section).code) {
        // It can also be a place in front of the next one. A loop that counts from 1 starts there.
        const auto& list = inSection_[static_cast<size_t>(section)];
        const auto next = std::upper_bound(list.begin(), list.end(), at, [&](uint64_t a, int n) { return a < named_[static_cast<size_t>(n)].start; });
        if (next != list.end() && named_[static_cast<size_t>(*next)].start - at <= 64) r.frontOf = *next;
    }
    r.reference.target = c.target;
    r.uses = c.number;
    r.endOf = endOf;
    return r;
}

std::vector<Reader::Resolved> Reader::resolve(const Relocation& r, std::optional<uint64_t> instructionEnd, uint64_t start) {
    std::vector<Resolved> all;
    const auto toSymbol = [&](int symbol, int64_t add, uint32_t kind) {
        const Symbol& s = o_.symbols[static_cast<size_t>(symbol)];
        const bool hidden = s.section >= 0 && in(s.section).loaded && (s.seen == Symbol::Seen::Local || isMadeUp(s.name));
        const int64_t at = sum(static_cast<int64_t>(s.at), add);
        if (hidden && at >= 0 && static_cast<uint64_t>(at) <= in(s.section).size) return all.push_back(toPlace(s.section, static_cast<uint64_t>(at), kind));
        Resolved one;
        one.reference = {names_.of(kNamed + plainName(s.name)), kind, add};
        const int own = ofSymbol_[static_cast<size_t>(symbol)];
        if (own >= 0 && s.seen == Symbol::Seen::Local) one.uses = own;
        all.push_back(one);
    };
    const auto toSection = [&](int section, int64_t at, uint32_t kind) {
        if (at >= 0 && static_cast<uint64_t>(at) <= in(section).size && in(section).loaded) return all.push_back(toPlace(section, static_cast<uint64_t>(at), kind));
        Resolved one;
        one.reference = {names_.of("?" + in(section).name), kind, at};
        if (const auto& list = inSection_[static_cast<size_t>(section)]; !list.empty() && in(section).loaded) {
            // In front of the first one, or behind the last one. A loop that counts from 1 does this.
            const Named& n = named_[static_cast<size_t>(at < 0 ? list.front() : list.back())];
            one.reference = {n.key, kind, sum(at, -static_cast<int64_t>(n.start))};
            if (o_.symbols[static_cast<size_t>(n.symbol)].seen == Symbol::Seen::Local) one.uses = at < 0 ? list.front() : list.back();
        }
        all.push_back(one);
    };
    int64_t add = r.add;
    if ((r.fromEnd || r.behind > 0) && instructionEnd) add = sum(add, static_cast<int64_t>(*instructionEnd - r.at) - r.behind);
    if (r.section >= 0) {
        if ((r.fromEnd || r.behind > 0) && !instructionEnd) {
            // An entry of a table can count from the start of the table or from itself. For code it is the table, and for a text it is the one that leads to the start of a text.
            const int64_t fromTable = sum(add, -static_cast<int64_t>(r.at - start) - r.behind);
            const Section& to = in(r.section);
            const bool fits = fromTable >= 0 && static_cast<uint64_t>(fromTable) <= to.size;
            if (fits && (to.code || (to.strings && static_cast<uint64_t>(fromTable) < to.size && (fromTable == 0 || to.bytes[static_cast<size_t>(fromTable - 1)] == '\0')))) add = fromTable;
        }
        toSection(r.section, add, r.kind);
    } else {
        toSymbol(r.symbol, add, r.kind);
    }
    if (r.minus >= 0) toSymbol(r.minus, 0, 200000);
    if (r.minusSection >= 0) {
        // Only the distance counts, and where it starts is not in the file. The section is all that is known.
        Resolved one;
        one.reference = {names_.of("?" + in(r.minusSection).name), 200000, 0};
        all.push_back(one);
    }
    return all;
}

// The bytes between two places without a name for them.
std::string Reader::describe(int section, uint64_t start, uint64_t end, std::vector<int>& uses) {
    const Section& s = in(section);
    std::string bytes(s.bytes.substr(static_cast<size_t>(start), static_cast<size_t>(end - start)));
    spend(bytes.size());
    std::string behind;
    size_t keep = 0;
    for (auto r = firstFrom(section, start); r != s.relocations.end() && r->at + static_cast<uint64_t>(r->width) <= end; ++r) {
        const size_t at = static_cast<size_t>(r->at - start);
        std::fill(bytes.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin() + static_cast<std::ptrdiff_t>(at) + r->width, '\0');
        keep = at + static_cast<size_t>(r->width);
        for (const Resolved& one : resolve(*r, std::nullopt, start)) {
            append(behind, at, 8);
            append(behind, one.reference.kind, 4);
            append(behind, static_cast<uint64_t>(one.reference.target), 4);
            append(behind, static_cast<uint64_t>(one.reference.add), 8);
            uses.push_back(one.uses);
        }
        spend(32);
    }
    // Zeros at the end can be the space up to the next one.
    while (bytes.size() > keep && bytes.back() == '\0') bytes.pop_back();
    const bool text = behind.empty() && !bytes.empty() && std::all_of(bytes.begin(), bytes.end(), [](char c) { return static_cast<unsigned char>(c) >= 32 || c == '\n' || c == '\t' || c == '\r'; });
    if (text) return kText + bytes;
    std::string out(1, kData);
    append(out, bytes.size(), 8);
    return out + bytes + behind;
}

// Contents can lead to contents, and many of them to the same one, so what they use is not written into what leads to them.
int Reader::pieceFor(int content, std::vector<int> uses) {
    if (std::all_of(uses.begin(), uses.end(), [](int u) { return u < 0; })) return -1;
    Found f;
    f.piece.kind = Piece::Kind::Content;
    f.piece.key = f.piece.name = content;
    f.piece.uses = std::move(uses);
    f.shape.about = "c";
    f.shape.form = kBytes;
    f.shape.references.push_back({content, 0, 0});
    more_.push_back(std::move(f));
    return static_cast<int>(named_.size() + more_.size() - 1);
}

Reader::Content& Reader::contentAt(int section, uint64_t at) {
    Content& c = contents_[static_cast<size_t>(section)][at];
    if (c.depth > 0) {
        // It leads back to itself. What it has is written down where the loop started, so the number of steps back is enough.
        Content& loop = loop_;
        loop.target = names_.of(kLoop + std::to_string(depth_ - c.depth));
        return loop;
    }
    if (c.target != 0) return c;
    const Section& s = in(section);
    std::string text;
    std::vector<int> uses;
    if (s.unwind != Section::Unwind::None) {
        text = "?" + s.name;
    } else if (s.empty) {
        text = kZeros;
    } else if (s.strings) {
        const std::string_view rest = s.bytes.substr(static_cast<size_t>(at));
        const size_t size = std::min(rest.find('\0'), rest.size());
        spend(size + 1);
        text = kText + std::string(rest.substr(0, size));
    } else if (s.constants > 0 && at + s.constants <= s.size && firstFrom(section, at) == s.relocations.end()) {
        text = describe(section, at, at + s.constants, uses);
    } else {
        const auto& anchors = anchors_[static_cast<size_t>(section)];
        const auto next = std::upper_bound(anchors.begin(), anchors.end(), at);
        c.depth = ++depth_;
        if (depth_ > 200) throw ObjectError("its data is nested too deep");
        uint64_t end = next == anchors.end() ? s.size : *next;
        // A text goes on up to its zero, also when something refers to a place in the middle of it.
        const auto letter = [](char ch) { return ch >= 32 && ch < 127; };
        const std::string_view first = s.bytes.substr(static_cast<size_t>(at), static_cast<size_t>(end - at));
        if (end < s.size && !first.empty() && std::all_of(first.begin(), first.end(), letter)) {
            spend(first.size());
            uint64_t behind = end;
            while (behind < s.size && letter(s.bytes[static_cast<size_t>(behind)])) ++behind;
            spend(behind - end);
            if (behind < s.size && s.bytes[static_cast<size_t>(behind)] == '\0') end = behind;
        }
        text = describe(section, at, end, uses);
        --depth_;
    }
    // The map can have grown, but its entries stay where they are.
    c.depth = 0;
    c.target = names_.of(std::move(text));
    c.number = pieceFor(c.target, std::move(uses));
    return c;
}

// The table that says which exceptions a function catches where. Its places become the numbers of instructions. Empty when it is not written like that.
std::string Reader::describeExceptions(int section, uint64_t start, uint64_t end, const Named& function, std::vector<int>& uses) {
    const Section& s = in(section);
    const std::string_view all = s.bytes.substr(0, static_cast<size_t>(end));
    uint64_t at = start;
    bool good = true;
    const auto byte = [&]() -> unsigned {
        if (at >= all.size()) {
            good = false;
            return 0;
        }
        return static_cast<unsigned char>(all[static_cast<size_t>(at++)]);
    };
    const auto packed = [&] {
        uint64_t n = 0;
        for (int shift = 0;; shift += 7) {
            const unsigned b = byte();
            if (shift < 63) n |= static_cast<uint64_t>(b & 127) << shift;
            else good = false;
            if ((b & 128) == 0 || !good) return n;
        }
    };
    const auto entry = [&](unsigned how) -> uint64_t {
        if (how == 1) return packed();
        if (how == 3 || how == 0x0b || how == 0x1b) {
            if (at + 4 > all.size()) {
                good = false;
                return 0;
            }
            at += 4;
            return number32(all, static_cast<size_t>(at - 4));
        }
        good = false;
        return 0;
    };
    if (!function.readable) return {};
    if (byte() != 0xff) return {};
    const unsigned types = byte();
    if (types != 0xff) packed();  // where the types are, it follows from the rest
    const unsigned how = byte();
    const uint64_t size = packed();
    if (!good || size > all.size() - at) return {};
    const uint64_t stop = at + size;
    std::string out = "e";
    const auto step = [&](uint64_t place) { append(out, static_cast<uint64_t>(std::lower_bound(function.steps.begin(), function.steps.end(), place) - function.steps.begin()), 4); };
    while (at < stop && good) {
        const auto r = firstFrom(section, at);
        if (r != s.relocations.end() && r->at < stop) return {};
        const uint64_t from = entry(how), length = entry(how), pad = entry(how), action = packed();
        // An exception comes out of a call, so it only matters which calls are in it. The compiler starts such a part some instructions earlier or later.
        for (const uint64_t place : {from, from + length}) append(out, static_cast<uint64_t>(std::lower_bound(function.calls.begin(), function.calls.end(), place) - function.calls.begin()), 4);
        step(pad);
        append(out, action, 4);
    }
    if (!good || at != stop) return {};
    return out + describe(section, stop, end, uses);
}

// Bytes that are no instructions, from a place in the piece up to its end.
void Reader::bytesInto(Shape& shape, const Named& n, uint64_t from, std::vector<Resolved>& found) {
    const Section& s = in(n.section);
    const std::string_view bytes = s.bytes;
    uint64_t end = n.end;
    auto next = firstFrom(n.section, from);
    if (!n.sized) {
        // The space up to the next one
        uint64_t keep = from;
        for (auto r = next; r != s.relocations.end() && r->at < end; ++r) keep = r->at + static_cast<uint64_t>(r->width);
        while (end > keep && (bytes[static_cast<size_t>(end - 1)] == '\0' || (s.code && (bytes[static_cast<size_t>(end - 1)] == '\xcc' || bytes[static_cast<size_t>(end - 1)] == '\x90')))) --end;
    }
    spend(end - from);
    for (uint64_t at = from; at < end;) {
        uint64_t stop = std::min(end, at + 8);
        if (next != s.relocations.end() && next->at < stop) stop = next->at;
        if (stop > at) {
            shape.form += static_cast<char>(stop - at);
            shape.form += bytes.substr(static_cast<size_t>(at), static_cast<size_t>(stop - at));
            at = stop;
        } else {
            const Relocation& r = *next++;
            const uint64_t behind = std::min(end, r.at + static_cast<uint64_t>(r.width));
            const auto some = resolve(r, s.code && r.fromEnd ? std::optional(r.at + static_cast<uint64_t>(r.width)) : std::nullopt, n.start);
            shape.form += static_cast<char>((behind - at) | some.size() << 4);
            shape.form.append(static_cast<size_t>(behind - at), '\0');
            found.insert(found.end(), some.begin(), some.end());
            at = behind;
            while (next != s.relocations.end() && next->at < at) ++next;
        }
    }
}

Shape Reader::shapeOf(const Named& n, Piece& piece) {
    Shape shape;
    const Symbol& symbol = o_.symbols[static_cast<size_t>(n.symbol)];
    if (symbol.common) {
        shape.about = "vw";
        shape.form = kBytes;
        append(shape.about, n.end - n.start, 8);
        return shape;
    }
    const Section& s = in(n.section);
    const std::string kind = s.code ? "f" : s.perThread ? "vt" : s.writable ? "vw" : "vr";
    shape.about = kind;
    if (s.empty) {
        shape.form = kBytes;
        if (n.sized) append(shape.about, n.end - n.start, 8);
        else shape.about += "?";
        if (s.own) shape.about += s.name;
        return shape;
    }
    if (s.own) shape.about += "        " + s.name;
    std::vector<Resolved> found;
    if (!n.readable) {
        shape.form = kBytes;
        bytesInto(shape, n, n.start, found);
        // All of it zero is the same as a variable that the file has no bytes for.
        if (!s.code && !n.sized && shape.form.size() == 1) shape.about = kind + "?" + (s.own ? s.name : std::string());
        if (!s.code && n.sized && found.empty() && std::all_of(s.bytes.begin() + static_cast<std::ptrdiff_t>(n.start), s.bytes.begin() + static_cast<std::ptrdiff_t>(n.end), [](char c) { return c == '\0'; })) {
            shape.about = kind;
            append(shape.about, n.end - n.start, 8);
            if (s.own) shape.about += s.name;
            shape.form = kBytes;
        }
    } else {
        shape.form = kInstructions;
        uint64_t at = n.start;
        auto line = std::lower_bound(o_.lines.begin(), o_.lines.end(), n.start, [&](const LineStart& l, uint64_t a) { return std::pair(l.section, l.at) < std::pair(n.section, a); });
        uint32_t now = 0;
        size_t halfAt = 0;  // where the first half of an address on ARM is in the form, when it is the instruction before
        auto next = firstFrom(n.section, n.start);
        for (const Instruction& i : n.instructions) {
            const std::string_view bytes = s.bytes.substr(static_cast<size_t>(at), static_cast<size_t>(i.size));
            const uint64_t end = at + static_cast<uint64_t>(i.size);
            std::vector<Resolved> here;
            std::string left(bytes);
            bool filled = false;
            for (; next != s.relocations.end() && next->at < end; ++next) {
                filled = filled || o_.machine == Machine::Arm64 || (i.target && next->at == at + static_cast<uint64_t>(i.jump ? i.immediateAt : i.offsetAt));
                if (o_.machine == Machine::X64)
                    for (int k = 0; k < next->width; ++k) left[static_cast<size_t>(next->at - at) + static_cast<size_t>(k)] = '\0';
                const auto some = resolve(*next, end, n.start);
                here.insert(here.end(), some.begin(), some.end());
            }
            unsigned mark = 0;
            std::string goesTo;
            if (i.target) {
                left = withoutTarget(o_.machine, left, i);
                if (!filled) {
                    const uint64_t place = at + static_cast<uint64_t>(*i.target);
                    // A place in the same section that the assembler has filled in already
                    const bool atEnd = place == n.end && i.jump && ownerOf(n.section, place, nullptr) < 0;
                    if (((place >= n.start && place < n.end) || atEnd) && !i.call) {
                        mark = kJumps;
                        if (place >= n.codeEnd && n.codeEnd < n.end) append(goesTo, 0x80000000 + (place - n.codeEnd), 4);
                        else append(goesTo, static_cast<uint64_t>(std::lower_bound(n.steps.begin(), n.steps.end(), place - n.start) - n.steps.begin()), 4);
                    } else if (place <= s.size) {
                        here.push_back(toPlace(n.section, place, kRelative));
                    } else {
                        left = std::string(bytes);
                    }
                }
            }
            // A function of another file is asked for its address through a table, and one of the same file is not. The linker turns the first way
            // into the second one when it can:  mov rax, [table]  into  lea rax, [f],  and  call [table]  into  call f.
            // GCC for Windows has a table of its own, one constant for each name.
            if (const std::string_view through = ".refptr."; o_.machine == Machine::X64 && i.target && !i.jump && here.size() == 1 && here[0].reference.kind == kRelative && here[0].reference.add == 0 && left[static_cast<size_t>(i.opcodeAt)] == '\x8b') {
                const std::string& name = names_.text(here[0].reference.target);
                if (name.compare(0, 1 + through.size(), kNamed + std::string(through)) == 0) {
                    here[0].reference.target = names_.of(kNamed + name.substr(1 + through.size()));
                    here[0].reference.kind = kThroughTable;
                }
            }
            if (o_.machine == Machine::X64 && i.target && !i.jump && here.size() == 1 && here[0].reference.kind == kThroughTable && here[0].reference.add == 0) {
                const unsigned opcode = static_cast<unsigned char>(left[static_cast<size_t>(i.opcodeAt)]), modrm = static_cast<unsigned char>(left[static_cast<size_t>(i.opcodeAt) + 1]);
                if (opcode == 0x8b) left[static_cast<size_t>(i.opcodeAt)] = '\x8d';
                if (opcode == 0xff && modrm == 0x15) left = "\xe8";
                if (opcode == 0x8b || (opcode == 0xff && modrm == 0x15)) here[0].reference.kind = kRelative;
            }
            // The same on ARM:  adrp x0, [table] and ldr x0, [x0, table]  into  adrp x0, f and add x0, x0, f
            if (o_.machine == Machine::Arm64 && here.size() == 1 && here[0].reference.add == 0) {
                uint32_t& how = here[0].reference.kind;
                if (how == 311 || how == 5) {
                    how = how == 311 ? 275 : 3;
                } else if ((how == 312 || how == 6) && (number32(left, 0) & 0xffc00000) == 0xf9400000) {
                    const uint32_t add = (number32(left, 0) & 0x3ff) | 0x91000000;
                    left.clear();
                    append(left, add, 4);
                    how = how == 312 ? 277 : 4;
                }
            }
            // The first of the two often goes through a register that the second one does not write to, but only when no table is needed:
            // adrp x0, f and add x2, x0, f. So the register in between does not count.
            const bool first = o_.machine == Machine::Arm64 && here.size() == 1 && (here[0].reference.kind == 275 || here[0].reference.kind == 3) && (number32(left, 0) & 0x9f000000) == 0x90000000;
            if (halfAt > 0 && here.size() == 1 && (here[0].reference.kind == 277 || here[0].reference.kind == 4) && here[0].reference.target == found.back().reference.target && here[0].reference.add == found.back().reference.add) {
                const uint32_t before = number32(shape.form, halfAt), after = number32(left, 0);
                if ((after & 0xffc00000) == 0x91000000 && (after >> 5 & 31) == (before & 31) && (after & 31) != 31) {
                    std::string pair;
                    append(pair, (before & ~31u) | (after & 31), 4);
                    shape.form.replace(halfAt, 4, pair);
                    left.clear();
                    append(left, (after & ~0x3e0u) | (after & 31) << 5, 4);
                }
            }
            if (!i.nothing) halfAt = first ? shape.form.size() + 1 : 0;
            if (!i.nothing) {
                if (!o_.lines.empty()) {
                    while (line != o_.lines.end() && line->section == n.section && line->at <= at) now = (line++)->line;
                    piece.lines.push_back(now);
                }
                if (here.size() > kReferences) throw ObjectError("one instruction has too many addresses");
                shape.form += static_cast<char>(left.size() | here.size() << 4 | mark);
                shape.form += left + goesTo;
                found.insert(found.end(), here.begin(), here.end());
            }
            at = end;
        }
        if (n.codeEnd < n.end) bytesInto(shape, n, n.codeEnd, found);
    }
    if (n.exceptionSection >= 0 && !in(n.exceptionSection).empty) {
        const auto& anchors = anchors_[static_cast<size_t>(n.exceptionSection)];
        const auto next = std::upper_bound(anchors.begin(), anchors.end(), n.exceptionAt);
        const uint64_t end = next == anchors.end() ? in(n.exceptionSection).size : *next;
        Resolved r;
        std::vector<int> uses;
        std::string text = describeExceptions(n.exceptionSection, n.exceptionAt, end, n, uses);
        if (text.empty()) {
            uses.clear();
            text = describe(n.exceptionSection, n.exceptionAt, end, uses);
        }
        r.reference.target = names_.of(std::move(text));
        r.reference.kind = 300000;
        r.uses = pieceFor(r.reference.target, std::move(uses));
        found.push_back(std::move(r));
    }
    // The end of one variable is the start of the next one, and nothing in the file says which of the two is meant. When the first one is used
    // here too, it may be a loop over it.
    std::set<int> used;
    for (const Resolved& r : found) used.insert(r.reference.target);
    for (const Resolved& r : found) {
        if (r.endOf >= 0) {
            const Named& before = named_[static_cast<size_t>(r.endOf)];
            if (!in(before.section).code && used.count(before.key)) piece.ends.push_back({shape.references.size(), {before.key, r.reference.kind, static_cast<int64_t>(before.end - before.start)}});
        }
        if (r.insideOf >= 0) {
            const Named& around = named_[static_cast<size_t>(r.insideOf)];
            if (used.count(around.key)) piece.ends.push_back({shape.references.size(), {around.key, r.reference.kind, static_cast<int64_t>(r.at - around.start)}});
        }
        if (r.frontOf >= 0) {
            const Named& behind = named_[static_cast<size_t>(r.frontOf)];
            piece.ends.push_back({shape.references.size(), {behind.key, r.reference.kind, -static_cast<int64_t>(behind.start - r.at)}});
        }
        shape.references.push_back(r.reference);
        piece.uses.push_back(r.uses);
    }
    return shape;
}

std::vector<Reader::Found> Reader::read() {
    names_.of("");  // number 0 is nothing
    findNamed();
    findExceptions();
    decodeAll();
    findAnchors();
    std::vector<Found> all;
    for (const Named& n : named_) {
        Found f;
        const Symbol& s = o_.symbols[static_cast<size_t>(n.symbol)];
        f.piece.kind = n.section >= 0 && in(n.section).code ? Piece::Kind::Function : Piece::Kind::Variable;
        f.piece.seen = s.seen;
        f.piece.writable = s.common || (n.section >= 0 && in(n.section).writable);
        f.piece.key = n.key;
        f.piece.name = names_.of(kNamed + s.name);
        f.shape = shapeOf(n, f.piece);
        all.push_back(std::move(f));
    }
    std::move(more_.begin(), more_.end(), std::back_inserter(all));
    return all;
}

std::vector<int> Reader::chained() {
    std::vector<int> all;
    for (size_t k = 0; k < o_.sections.size(); ++k) {
        const Section& s = o_.sections[k];
        if (!s.chained) continue;
        for (const Relocation& r : s.relocations)
            for (const Resolved& one : resolve(r, std::nullopt, r.at))
                if (names_.text(one.reference.target)[0] == kNamed) all.push_back(names_.of(s.name + " " + names_.text(one.reference.target).substr(1)));
    }
    return all;
}

// Numbers can look like a text at first sight.
bool isUtf8(std::string_view text) {
    for (size_t at = 0; at < text.size();) {
        const unsigned c = static_cast<unsigned char>(text[at++]);
        const int more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : -1;
        if (more < 0) return false;
        for (int i = 0; i < more; ++i)
            if (at >= text.size() || (static_cast<unsigned char>(text[at++]) & 0xc0) != 0x80) return false;
    }
    return true;
}

std::string shown(const std::string& target) {
    const std::string rest = target.substr(1);
    if (target[0] == kNamed) return rest;
    const auto hex = [&](size_t from, size_t size) {
        std::string out = std::to_string(size) + (size == 1 ? " byte" : " bytes") + " without a name (";
        for (size_t i = 0; i < size && i < 8; ++i) {
            const unsigned c = static_cast<unsigned char>(rest[from + i]);
            out += (i > 0 ? " " : "") + std::string(1, "0123456789abcdef"[c >> 4]) + "0123456789abcdef"[c & 15];
        }
        return out + (size > 8 ? " ...)" : ")");
    };
    if (target[0] == kText && !isUtf8(rest)) return hex(0, rest.size());
    if (target[0] == kText) return "\"" + (rest.size() > 200 ? rest.substr(0, 200) + " ..." : rest) + "\"";
    if (target[0] == kZeros) return "zeros without a name";
    if (target[0] == 'e') return "its table of exceptions";
    if (target[0] == '?') return "section " + rest;
    if (target[0] != kData || rest.size() < 8) return "data without a name";
    return hex(8, number32(rest, 0));
}

std::string countOf(size_t n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

int64_t signedNumber(std::string_view bytes, int at, int size) {
    uint64_t n = 0;
    for (int i = size; i-- > 0;) n = n << 8 | static_cast<unsigned char>(bytes[static_cast<size_t>(at + i)]);
    if (size >= 8) return static_cast<int64_t>(n);
    const uint64_t top = uint64_t{1} << (size * 8 - 1);
    return static_cast<int64_t>((n ^ top) - top);
}

}  // namespace

Builds::Builds() : inside_(std::make_unique<Inside>()) {}
Builds::~Builds() = default;

void Builds::add(Side side, const std::string& name, std::string_view bytes) {
    const Object object = readObject(bytes);
    if (inside_->machine && *inside_->machine != object.machine) throw ObjectError("it is for another processor than the files before it");
    Reader reader(object, inside_->names, bytes.size());
    auto found = reader.read();
    const auto chained = reader.chained();

    inside_->machine = object.machine;
    Inside::Half& half = inside_->halves[side];
    const int first = static_cast<int>(half.pieces.size());
    for (auto& f : found) {
        f.piece.file = static_cast<int>(half.files.size());
        f.piece.shape = inside_->shapeOf(std::move(f.shape));
        for (int& u : f.piece.uses)
            if (u >= 0) u += first;
        half.pieces.push_back(std::move(f.piece));
    }
    half.files.push_back(name);
    half.chained.insert(chained.begin(), chained.end());
    half.compilers.insert(object.compilers.begin(), object.compilers.end());
}

ObjectReport Builds::compare() const {
    const Inside& in = *inside_;
    const auto& olds = in.halves[Old].pieces;
    const auto& news = in.halves[New].pieces;
    ObjectReport report;

    // Two pieces are in one class when they have the same shape, and what only their object files can see is in one class too. Every round
    // looks one step further, until no class falls apart any more.
    std::vector<int> oldClass, newClass;
    for (const Piece& p : olds) oldClass.push_back(p.shape);
    for (const Piece& p : news) newClass.push_back(p.shape);
    size_t classes = 0;
    for (int round = 0;; ++round) {
        Table table;
        const auto next = [&](const std::vector<Piece>& pieces, const std::vector<int>& now) {
            std::vector<int> result;
            result.reserve(pieces.size());
            for (size_t i = 0; i < pieces.size(); ++i) {
                std::string key;
                append(key, static_cast<uint64_t>(now[i]), 4);
                for (const int u : pieces[i].uses)
                    append(key, u < 0 ? 0xffffffffu : static_cast<uint64_t>(now[static_cast<size_t>(u)]), 4);
                result.push_back(table.of(std::move(key)));
            }
            return result;
        };
        auto oldNext = next(olds, oldClass), newNext = next(news, newClass);
        const size_t many = static_cast<size_t>(std::max(oldNext.empty() ? -1 : *std::max_element(oldNext.begin(), oldNext.end()), newNext.empty() ? -1 : *std::max_element(newNext.begin(), newNext.end())) + 1);
        oldClass = std::move(oldNext);
        newClass = std::move(newNext);
        if (many == classes) break;
        classes = many;
        if (round > 10000) throw ObjectError("static functions use each other in chains that are too long");
    }

    struct Same {
        std::vector<int> olds, news;
    };
    std::map<int, Same> byName;
    for (size_t i = 0; i < olds.size(); ++i)
        if (olds[i].kind != Piece::Kind::Content) byName[olds[i].key].olds.push_back(static_cast<int>(i));
    for (size_t i = 0; i < news.size(); ++i)
        if (news[i].kind != Piece::Kind::Content) byName[news[i].key].news.push_back(static_cast<int>(i));
    const auto oldAt = [&](int i) -> const Piece& { return olds[static_cast<size_t>(i)]; };
    const auto newAt = [&](int i) -> const Piece& { return news[static_cast<size_t>(i)]; };
    const auto shapeOf = [&](const Piece& p) -> const Shape& { return in.shapes[static_cast<size_t>(p.shape)]; };
    const auto oldFile = [&](int i) -> const std::string& { return in.halves[Old].files[static_cast<size_t>(oldAt(i).file)]; };
    const auto newFile = [&](int i) -> const std::string& { return in.halves[New].files[static_cast<size_t>(newAt(i).file)]; };
    const auto nameOf = [&](const Piece& p) { return (p.kind == Piece::Kind::Function ? "function " : "variable ") + in.names.text(p.name).substr(1); };
    const auto target = [&](int number) -> const std::string& { return in.names.text(number); };

    // Whether the two differ only in numbers of lines and names of source files. details: what they are.
    const auto onlyPlaces = [&](const Piece& a, const Piece& b, std::vector<std::string>& details, bool& otherUses) {
        const Shape &x = shapeOf(a), &y = shapeOf(b);
        if (x.about != y.about || x.references.size() != y.references.size() || x.form.size() != y.form.size() || x.form[0] != y.form[0]) return false;
        for (size_t i = 0; i < x.references.size(); ++i) {
            const Reference &r = x.references[i], &s = y.references[i];
            if (r == s) continue;
            const std::string &before = target(r.target), &after = target(s.target);
            const auto canBe = [](const Piece& p, size_t n, const Reference& other) {
                return std::any_of(p.ends.begin(), p.ends.end(), [&](const auto& e) { return e.first == n && e.second == other; });
            };
            const Reference* which = canBe(a, i, s) ? &s : canBe(b, i, r) ? &r : nullptr;
            // Two contents without a name that differ are a difference, wherever they are.
            if (before[0] == kNamed && after[0] == kNamed)
                for (const auto& e : a.ends)
                    if (!which && e.first == i && canBe(b, i, e.second)) which = &e.second;
            if (which) {
                const std::string line = std::string("uses ") + (which->add < 0 ? "a place in front of " : "the end of ") + shown(target(which->target)) + ", or else " + shown(target(r.target)) + ", now " + shown(target(s.target));
                if (std::find(details.begin(), details.end(), line) == details.end()) details.push_back(line);
                otherUses = true;
                continue;
            }
            if (r.kind != s.kind || r.add != s.add || before[0] != kText || after[0] != kText || !namesSource(before.substr(1)) || !namesSource(after.substr(1))) return false;
            const std::string line = "names the file " + shown(before) + ", now " + shown(after);
            if (std::find(details.begin(), details.end(), line) == details.end()) details.push_back(line);
        }
        if (x.form == y.form) return true;
        if (x.form[0] != kInstructions) return false;
        const auto before = stepsOf(x), after = stepsOf(y);
        if (before.size() != after.size()) return false;
        std::vector<std::string> lines;
        for (size_t i = 0; i < before.size(); ++i) {
            const Step &s = before[i], &t = after[i];
            if (s.bytes == t.bytes && s.goesTo == t.goesTo && s.references == t.references) continue;
            if (s.goesTo != t.goesTo || s.references != t.references) return false;
            const auto one = decode(*in.machine, s.bytes), other = decode(*in.machine, t.bytes);
            if (!one || !other || !one->loadsNumber || !other->loadsNumber || s.references > 0 || static_cast<size_t>(one->size) != s.bytes.size() || s.bytes.size() != t.bytes.size()) return false;
            // The same register, and a call behind it that gets the name of a file too or is the one of assert
            const auto registerOf = [&](const Step& step, const Instruction& in2) { return *in.machine == Machine::Arm64 ? std::string{static_cast<char>(step.bytes[0] & 31), step.bytes[3]} : std::string(step.bytes.substr(0, static_cast<size_t>(in2.immediateAt))); };
            if (registerOf(s, *one) != registerOf(t, *other)) return false;
            const auto namesFile = [&](const Step& step) {
                for (size_t k = 0; k < step.references; ++k) {
                    const std::string& text = target(x.references[step.firstReference + k].target);
                    if (text[0] == kText && namesSource(text.substr(1))) return true;
                }
                return false;
            };
            const auto calls = [&](const Step& step) {
                const auto what = decode(*in.machine, std::string(step.bytes) + std::string(8, '\0'));  // the place that it goes to is not in the form
                return what && what->call;
            };
            bool isLine = false;
            for (size_t k = i; k-- > 0 && !isLine && i - k < 30 && !calls(before[k]);) isLine = namesFile(before[k]);
            for (size_t k = i + 1; k < before.size() && !isLine && k - i < 30; ++k) {
                isLine = namesFile(before[k]);
                if (!calls(before[k])) continue;
                for (size_t m = 0; m < before[k].references; ++m)
                    for (const char* known : kAssert) isLine = isLine || target(x.references[before[k].firstReference + m].target) == kNamed + std::string(known);
                break;
            }
            // With debug information it is known where the lines of the function went. The number has to be between two that went as far as it did.
            // Its own instruction can have the line of a function that the compiler has put in here.
            bool below = false, above = false;
            for (size_t k = 0; k < a.lines.size() && k < b.lines.size(); ++k) {
                if (a.lines[k] == 0 || b.lines[k] == 0 || b.lines[k] - a.lines[k] != other->number - one->number) continue;
                below = below || a.lines[k] <= one->number;
                above = above || a.lines[k] >= one->number;
            }
            isLine = isLine || (below && above);
            if (!isLine) return false;
            lines.push_back("line " + std::to_string(one->number) + ", now " + std::to_string(other->number));
        }
        details.insert(details.end(), lines.begin(), lines.end());
        return true;
    };

    // What is in one side only stays without a partner, and what is not the same gets the one that fits best.
    std::vector<std::pair<int, int>> pairs;
    std::vector<int> goneOld, onlyNew;
    std::set<std::pair<int, int>> newByNameAndClass;
    for (size_t i = 0; i < news.size(); ++i) newByNameAndClass.insert({news[i].key, newClass[i]});
    std::set<std::pair<int, std::string>> newPlaces;  // class and file
    for (size_t i = 0; i < news.size(); ++i) newPlaces.insert({newClass[i], in.halves[New].files[static_cast<size_t>(news[i].file)]});

    for (auto& [key, same] : byName) {
        std::set<int> here, there;
        for (const int i : same.olds) here.insert(oldClass[static_cast<size_t>(i)]);
        for (const int i : same.news) there.insert(newClass[static_cast<size_t>(i)]);
        std::vector<int> left, open;  // one for each class
        std::set<int> seen;
        for (const int i : same.olds) {
            const int c = oldClass[static_cast<size_t>(i)];
            if (!there.count(c) && seen.insert(c).second) left.push_back(i);
        }
        seen.clear();
        for (const int i : same.news) {
            const int c = newClass[static_cast<size_t>(i)];
            if (!here.count(c) && seen.insert(c).second) open.push_back(i);
        }
        const auto match = [&](const auto& fits) {
            if (left.size() * open.size() > 1'000'000) return;
            for (size_t i = 0; i < left.size();) {
                const auto it = std::find_if(open.begin(), open.end(), [&](int n) { return fits(left[i], n); });
                if (it == open.end()) {
                    ++i;
                    continue;
                }
                pairs.emplace_back(left[i], *it);
                left.erase(left.begin() + static_cast<std::ptrdiff_t>(i));
                open.erase(it);
            }
        };
        const auto sameFile = [&](int a, int b) { return oldFile(a) == newFile(b); };
        const auto places = [&](int a, int b) {
            std::vector<std::string> none;
            bool other = false;
            return onlyPlaces(oldAt(a), newAt(b), none, other);
        };
        match([&](int a, int b) { return oldAt(a).shape == newAt(b).shape && sameFile(a, b); });
        match([&](int a, int b) { return oldAt(a).shape == newAt(b).shape; });
        match([&](int a, int b) { return sameFile(a, b) && places(a, b); });
        match(places);
        match(sameFile);
        match([](int, int) { return true; });
        goneOld.insert(goneOld.end(), left.begin(), left.end());
        onlyNew.insert(onlyNew.end(), open.begin(), open.end());
    }

    std::map<int, int> partnerOfClass;  // old class -> new class, for everything that has the same content as a pair
    for (const auto& [a, b] : pairs) partnerOfClass[oldClass[static_cast<size_t>(a)]] = newClass[static_cast<size_t>(b)];

    // Whether what a pair uses is the same or is in the report on its own. Else it is another one with the same name.
    const auto usesOthers = [&](int first, int second) {
        std::vector<std::string> others;
        const auto fits = [&](int p, int n) {
            const int before = oldClass[static_cast<size_t>(p)], after = newClass[static_cast<size_t>(n)];
            if (before == after) return true;
            const auto it = partnerOfClass.find(before);
            if (it != partnerOfClass.end()) return it->second == after;
            return !newByNameAndClass.count({oldAt(p).key, before});  // it is gone, and the report says so
        };
        std::set<std::pair<int, int>> seen;
        std::vector<std::pair<int, int>> open = {{first, second}};
        while (!open.empty()) {
            const auto [a, b] = open.back();
            open.pop_back();
            const Piece &x = oldAt(a), &y = newAt(b);
            for (size_t i = 0; i < x.uses.size() && i < y.uses.size(); ++i) {
                const int u = x.uses[i], v = y.uses[i];
                if (u < 0 && v < 0) continue;
                const bool content = u >= 0 && oldAt(u).kind == Piece::Kind::Content, other = v >= 0 && newAt(v).kind == Piece::Kind::Content;
                if (content && other) {
                    // Data without a name: the question is what it uses.
                    if (oldClass[static_cast<size_t>(u)] != newClass[static_cast<size_t>(v)] && seen.insert({u, v}).second) open.emplace_back(u, v);
                    continue;
                }
                if (content || other) continue;  // one of them uses nothing that is hidden, and the names are the same
                bool good = false;
                int name = 0;
                if (u >= 0 && v >= 0) {
                    good = fits(u, v);
                    name = oldAt(u).key;
                } else {
                    // One side can be seen by all object files now, so look at all with that name.
                    name = u >= 0 ? oldAt(u).key : newAt(v).key;
                    const Same& all = byName.at(name);
                    if (u >= 0) good = all.news.empty() || std::any_of(all.news.begin(), all.news.end(), [&](int n) { return newAt(n).seen != Symbol::Seen::Local && fits(u, n); });
                    else good = all.olds.empty() || std::any_of(all.olds.begin(), all.olds.end(), [&](int p) { return oldAt(p).seen != Symbol::Seen::Local && fits(p, v); });
                }
                const std::string line = "uses another " + target(name).substr(1) + ", which only its own object file sees";
                if (!good && std::find(others.begin(), others.end(), line) == others.end()) others.push_back(line);
            }
        }
        return others;
    };

    // The function that runs before main has the same name and the same instructions in each file, and only what it uses tells them apart. So among
    // pieces like that, take the partner whose uses fit.
    std::map<std::pair<int, int>, std::vector<size_t>> alikes;  // name and shape -> pairs
    for (size_t i = 0; i < pairs.size(); ++i)
        if (const Piece& p = oldAt(pairs[i].first); p.shape == newAt(pairs[i].second).shape) alikes[{p.key, p.shape}].push_back(i);
    bool again = true;
    for (int round = 0; again && round < 10; ++round) {
        again = false;
        for (const auto& [name, group] : alikes) {
            if (group.size() < 2) continue;
            std::vector<size_t> wrong;
            for (const size_t i : group)
                if (!usesOthers(pairs[i].first, pairs[i].second).empty()) wrong.push_back(i);
            if (wrong.size() > 500) continue;
            for (const size_t i : wrong) {
                const auto better = std::find_if(wrong.begin(), wrong.end(), [&](size_t k) { return k != i && usesOthers(pairs[i].first, pairs[k].second).empty() && !usesOthers(pairs[k].first, pairs[k].second).empty(); });
                if (better == wrong.end() || usesOthers(pairs[i].first, pairs[i].second).empty()) continue;
                std::swap(pairs[i].second, pairs[*better].second);
                for (const size_t k : {i, *better}) partnerOfClass[oldClass[static_cast<size_t>(pairs[k].first)]] = newClass[static_cast<size_t>(pairs[k].second)];
                again = true;
            }
        }
    }

    const auto explain = [&](const Piece& a, const Piece& b) {
        std::vector<std::string> details;
        const Shape &x = shapeOf(a), &y = shapeOf(b);
        if (a.kind != b.kind) return std::vector<std::string>{"a function on one side and a variable on the other"};
        if (x.about != y.about) {
            if (a.writable != b.writable) details.push_back(b.writable ? "was constant, and can be written now" : "could be written, and is constant now");
            else if (a.kind == Piece::Kind::Variable && (x.about[1] == 't') != (y.about[1] == 't')) details.push_back(y.about[1] == 't' ? "was one for all threads, and each thread has its own now" : "each thread had its own, and it is one for all threads now");
            else details.push_back("another size or another section");
        }
        const auto before = stepsOf(x), after = stepsOf(y);
        const char *one = "instruction", *many = "instructions";
        if (x.form[0] != kInstructions || y.form[0] != kInstructions) one = many = "place";
        else if (before.size() != after.size()) details.push_back(countOf(before.size(), one, many) + ", now " + std::to_string(after.size()));
        size_t i = 0;
        const auto same = [&](size_t k) {
            const Step &s = before[k], &t = after[k];
            if (s.bytes != t.bytes || s.goesTo != t.goesTo || s.references != t.references) return false;
            for (size_t m = 0; m < s.references; ++m)
                if (!(x.references[s.firstReference + m] == y.references[t.firstReference + m])) return false;
            return true;
        };
        const bool aligned = before.size() == after.size();
        for (; i < before.size() && i < after.size(); ++i) {
            if (same(i)) continue;
            const Step &s = before[i], &t = after[i];
            std::string where = std::string(one) + " " + std::to_string(i + 1) + " ";
            if (i < a.lines.size() && i < b.lines.size() && a.lines[i] > 0 && b.lines[i] > 0) where += "(line " + std::to_string(a.lines[i]) + (a.lines[i] == b.lines[i] ? "" : ", now " + std::to_string(b.lines[i])) + ") ";
            std::string what;
            for (size_t m = 0; m < s.references && m < t.references && what.empty(); ++m) {
                const Reference &r = x.references[s.firstReference + m], &q = y.references[t.firstReference + m];
                if (r.target != q.target) what = "uses " + shown(target(r.target)) + ", now " + shown(target(q.target));
                else if (r.add != q.add) what = "uses another part of " + shown(target(r.target));
            }
            if (what.empty() && x.form[0] == kInstructions && y.form[0] == kInstructions && s.bytes.size() == t.bytes.size()) {
                const auto u = decode(*in.machine, s.bytes), v = decode(*in.machine, t.bytes);
                const auto changed = [&](int at, int size) {
                    return size > 0 && s.bytes.substr(0, static_cast<size_t>(at)) == t.bytes.substr(0, static_cast<size_t>(at)) && s.bytes.substr(static_cast<size_t>(at + size)) == t.bytes.substr(static_cast<size_t>(at + size));
                };
                if (u && v && s.goesTo == t.goesTo && u->size == v->size) {
                    if (u->loadsNumber && v->loadsNumber && u->number != v->number) what = "has the number " + std::to_string(u->number) + ", now " + std::to_string(v->number);
                    else if (changed(u->immediateAt, u->immediateSize)) what = "has the number " + std::to_string(signedNumber(s.bytes, u->immediateAt, u->immediateSize)) + ", now " + std::to_string(signedNumber(t.bytes, v->immediateAt, v->immediateSize));
                    else if (changed(u->offsetAt, u->offsetSize)) what = "has the offset " + std::to_string(signedNumber(s.bytes, u->offsetAt, u->offsetSize)) + ", now " + std::to_string(signedNumber(t.bytes, v->offsetAt, v->offsetSize));
                }
            }
            details.push_back(where + (what.empty() ? "is another one" : what));
            if (!aligned) break;
        }
        if (details.empty() && x.references != y.references) details.push_back("catches other exceptions, or catches them at other places");
        if (details.empty()) details.push_back(before.size() < after.size() ? "has more behind its old end" : "ends earlier");
        return details;
    };

    std::sort(pairs.begin(), pairs.end());
    std::set<int> alike;  // classes of pieces that are the same but for lines, or for something that they use
    for (const auto& [a, b] : pairs) {
        std::vector<std::string> details;
        const bool same = oldAt(a).shape == newAt(b).shape;
        bool otherUses = false;
        const bool places = !same && onlyPlaces(oldAt(a), newAt(b), details, otherUses);
        if (same || places) {
            auto others = otherUses ? std::vector<std::string>() : usesOthers(a, b);
            if (!others.empty()) {
                report.differences.push_back({nameOf(oldAt(a)), oldFile(a), newFile(b), std::move(others)});
            } else if (places) {
                alike.insert(oldClass[static_cast<size_t>(a)]);
                report.places.push_back({nameOf(oldAt(a)), oldFile(a), newFile(b), std::move(details)});
            } else {
                alike.insert(oldClass[static_cast<size_t>(a)]);
                ++report.followers;
            }
            continue;
        }
        report.differences.push_back({nameOf(oldAt(a)), oldFile(a), newFile(b), explain(oldAt(a), newAt(b))});
    }
    std::sort(goneOld.begin(), goneOld.end());
    std::sort(onlyNew.begin(), onlyNew.end());
    for (const int i : goneOld) {
        const bool others = !byName.at(oldAt(i).key).news.empty();
        ObjectFinding f{nameOf(oldAt(i)) + (others ? " had one more version" : " is gone"), oldFile(i), "", {}};
        (oldAt(i).seen == Symbol::Seen::Weak ? report.notes : report.differences).push_back(std::move(f));
    }
    for (const int i : onlyNew) {
        const bool others = !byName.at(newAt(i).key).olds.empty();
        ObjectFinding f{nameOf(newAt(i)) + (others ? " has one more version" : " is new"), "", newFile(i), {}};
        (newAt(i).seen == Symbol::Seen::Weak ? report.notes : report.differences).push_back(std::move(f));
    }

    // A variable that functions share. After a move two files can have one each, with the same name and the same value.
    struct Users {
        std::vector<std::set<int>> each;  // for each such variable the names of its users
        bool one = false;                 // the linker takes one of them for all files
    };
    const auto findUsers = [&](const std::vector<Piece>& pieces) {
        std::map<int, Users> out;
        std::map<int, std::set<int>> own, shared;  // by piece when only its own file sees it, by name when all do
        for (size_t i = 0; i < pieces.size(); ++i) {
            const Piece& p = pieces[i];
            if (p.kind != Piece::Kind::Variable || !p.writable) continue;
            if (p.seen == Symbol::Seen::Local) own[static_cast<int>(i)];
            else shared[p.key];
            if (p.seen == Symbol::Seen::Weak) out[p.key].one = true;
        }
        for (const Piece& p : pieces) {
            if (p.kind == Piece::Kind::Content) continue;
            const std::vector<Reference>& references = shapeOf(p).references;
            for (size_t k = 0; k < p.uses.size(); ++k) {
                if (const int u = p.uses[k]; u >= 0) {
                    if (pieces[static_cast<size_t>(u)].writable) own[u].insert(p.key);
                } else if (const auto it = shared.find(references[k].target); it != shared.end()) {
                    it->second.insert(p.key);
                }
            }
        }
        for (auto& [variable, some] : own) out[pieces[static_cast<size_t>(variable)].key].each.push_back(std::move(some));
        for (auto& [name, some] : shared) out[name].each.push_back(std::move(some));
        return out;
    };
    const auto oldUsers = findUsers(olds), newUsers = findUsers(news);
    for (const auto& [name, was] : oldUsers) {
        const auto it = newUsers.find(name);
        if (it == newUsers.end()) continue;
        const std::vector<std::set<int>>&before = was.each, &after = it->second.each;
        const auto together = [](const std::vector<std::set<int>>& some, const std::set<int>& known) {
            std::set<std::set<int>> result;
            for (const std::set<int>& users : some) {
                std::set<int> left;
                std::set_intersection(users.begin(), users.end(), known.begin(), known.end(), std::inserter(left, left.end()));
                if (!left.empty()) result.insert(std::move(left));
            }
            return result;
        };
        std::set<int> inOld, inNew, both;
        for (const auto& users : before) inOld.insert(users.begin(), users.end());
        for (const auto& users : after) inNew.insert(users.begin(), users.end());
        std::set_intersection(inOld.begin(), inOld.end(), inNew.begin(), inNew.end(), std::inserter(both, both.end()));
        const auto a = together(before, both), b = together(after, both);
        if (a == b) {
            // The same function in several files, like an inline one of a header: do all of them use one variable, or each its own?
            const auto many = [&](const std::vector<std::set<int>>& some) {
                return std::any_of(both.begin(), both.end(), [&](int user) { return std::count_if(some.begin(), some.end(), [&](const auto& users) { return users.count(user) > 0; }) > 1; });
            };
            const std::string title = "variable " + target(name).substr(1);
            if (was.one && !it->second.one && many(after)) report.differences.push_back({title + " was one for all object files, and several have their own now", "", "", {}});
            if (!was.one && it->second.one && many(before)) report.differences.push_back({title + " is one for all object files now, and several had their own", "", "", {}});
            continue;
        }
        ObjectFinding f{"variable " + target(name).substr(1) + " is shared by other functions", "", "", {}};
        const auto list = [&](const char* when, const std::set<std::set<int>>& all, const std::set<std::set<int>>& known) {
            for (const auto& users : all) {
                if (known.count(users)) continue;
                std::string line = when;
                size_t shownUsers = 0;
                for (const int u : users) {
                    if (++shownUsers > 5) break;
                    line += (shownUsers > 1 ? ", " : "") + target(u).substr(1);
                }
                if (users.size() > 5) line += " and " + std::to_string(users.size() - 5) + " more";
                f.details.push_back(line);
            }
        };
        list("before: ", a, b);
        list("now: ", b, a);
        report.differences.push_back(std::move(f));
    }

    for (const auto& [from, to, end] : {std::tuple(Old, New, " does not run there any more"), std::tuple(New, Old, " runs there now")})
        for (const int one : in.halves[from].chained)
            if (!in.halves[to].chained.count(one)) {
                const std::string& text = target(one);
                const size_t space = text.find(' ');
                report.differences.push_back({"function " + text.substr(space + 1) + end + ", before or after main (" + text.substr(0, space) + ")", "", "", {}});
            }

    std::set<int> counted;
    for (const auto& [key, same] : byName) {
        if (same.olds.empty()) continue;
        const Piece& p = oldAt(same.olds[0]);
        ++(p.kind == Piece::Kind::Function ? report.functions : report.variables);
        if (p.seen == Symbol::Seen::Weak) continue;
        for (const int i : same.olds) {
            const int c = oldClass[static_cast<size_t>(i)];
            const auto it = partnerOfClass.find(c);
            const int now = it == partnerOfClass.end() ? c : it->second;
            if ((newByNameAndClass.count({key, c}) || alike.count(c)) && !newPlaces.count({now, oldFile(i)})) {
                ++report.moved;
                break;
            }
        }
    }
    if (in.halves[Old].compilers != in.halves[New].compilers && !in.halves[Old].compilers.empty() && !in.halves[New].compilers.empty()) {
        for (const auto& c : in.halves[Old].compilers) report.compilers.push_back("old: " + c);
        for (const auto& c : in.halves[New].compilers) report.compilers.push_back("new: " + c);
    }
    return report;
}

}  // namespace rsmo
