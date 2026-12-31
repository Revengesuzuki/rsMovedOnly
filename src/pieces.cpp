// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "pieces.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <initializer_list>
#include <optional>
#include <set>
#include <utility>

namespace rsmo {

namespace {

const std::string kNone;

// Read-only view over a token list with a safe "past the end".
struct View {
    const Ids& ids;
    size_t size() const { return ids.size(); }
    const std::string& operator[](size_t i) const { return i < ids.size() ? textOf(ids[i]) : kNone; }
};

bool oneOf(const std::string& text, std::initializer_list<const char*> list) {
    return std::any_of(list.begin(), list.end(), [&](const char* item) { return text == item; });
}

bool opens(const std::string& t) { return t == "(" || t == "[" || t == "{"; }
bool closes(const std::string& t) { return t == ")" || t == "]" || t == "}"; }
bool classKey(const std::string& t) { return t == "class" || t == "struct" || t == "union"; }

// Index just past the bracket that matches the one at i.
size_t skipGroup(const View& t, size_t i) {
    int depth = 0;
    for (; i < t.size(); ++i) {
        if (opens(t[i])) ++depth;
        if (closes(t[i]) && --depth == 0) return i + 1;
    }
    return t.size();
}

// Index just past the '>' that matches the '<' at i, or i when it is not a template list.
size_t skipAngles(const View& t, size_t i) {
    const size_t start = i;
    int depth = 0;
    while (i < t.size()) {
        const std::string& s = t[i];
        if (opens(s)) {
            if (s == "{") return start;
            i = skipGroup(t, i);
            continue;
        }
        if (s == ";" || closes(s)) return start;
        if (s == "<") ++depth;
        if (s == ">") --depth;
        if (s == ">>") depth -= 2;
        ++i;
        if (depth <= 0) return i;
    }
    return start;
}

bool wordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

bool closesAngles(const std::string& s) { return s == ">" || s == ">>"; }

// The A of  A<int>  or  A<B<int>>  when i is at its end, and i itself when no brackets end there.
size_t beforeAngles(const View& t, size_t i, size_t begin) {
    if (!closesAngles(t[i])) return i;
    int depth = 0;
    for (;; --i) {
        if (t[i] == ">") ++depth;
        if (t[i] == ">>") depth += 2;
        if (t[i] == "<") --depth;
        if (depth <= 0 || i <= begin) break;
    }
    return i > begin ? i - 1 : i;
}

// requires (A && B<T>) || C<T>, or requires requires (T t) { ... }
size_t skipRequires(const View& t, size_t i) {
    ++i;
    while (i < t.size()) {
        if (t[i] == "requires") {
            ++i;
            if (t[i] == "(") i = skipGroup(t, i);
            if (t[i] == "{") i = skipGroup(t, i);
        } else if (t[i] == "(") {
            i = skipGroup(t, i);
        } else {
            while (t[i] == "!") ++i;
            if (!isWord(t[i])) return i;
            ++i;
            while (t[i] == "::" || t[i] == "<") {
                if (t[i] == "::") {
                    i += 2;
                } else {
                    const size_t next = skipAngles(t, i);
                    if (next == i) return i;
                    i = next;
                }
            }
            if (t[i] == "(") i = skipGroup(t, i);
        }
        if (t[i] != "&&" && t[i] != "||") return i;
        ++i;
    }
    return i;
}

size_t skipTemplate(const View& t, size_t i) {
    while (t[i] == "template") {
        if (t[i + 1] != "<") return i + 1;  // explicit instantiation
        const size_t next = skipAngles(t, i + 1);
        if (next == i + 1) return i;
        i = next;
        if (t[i] == "requires") i = skipRequires(t, i);
    }
    return i;
}

Ids slice(const Ids& ids, size_t from, size_t to) {
    from = std::min(from, ids.size());
    to = std::min(std::max(from, to), ids.size());
    return Ids(ids.begin() + static_cast<std::ptrdiff_t>(from), ids.begin() + static_cast<std::ptrdiff_t>(to));
}

// Words before '(' that do not name a function.
bool neverAName(const std::string& t) {
    return oneOf(t, {"decltype", "alignas", "noexcept", "__attribute__", "__attribute", "__declspec", "explicit", "typeof", "__typeof__",
                     "sizeof", "requires", "throw", "return", "if", "while", "for", "switch", "static_assert", "_Static_assert", "asm", "__asm__"});
}

// What may stand right after a parameter list.
bool afterParams(const std::string& t) {
    return t.empty() || isShouting(t) || isDirective(t) ||
           oneOf(t, {"{", ";", ":", "=", "->", "&", "&&", "const", "volatile", "noexcept", "override", "final", "throw", "try", "requires",
                     "__attribute__", "__attribute", "asm", "__asm__", "[", "mutable"});
}

struct HeadShape {
    size_t begin = 0;   // after template <...>
    size_t name = 0;    // first token of the name, qualifiers included
    size_t params = 0;  // the '('
    size_t after = 0;   // just past the ')'
    bool found = false;
};

HeadShape shapeOf(const View& t) {
    HeadShape shape;
    shape.begin = skipTemplate(t, 0);
    HeadShape fallback;
    for (size_t i = shape.begin; i < t.size();) {
        const std::string& s = t[i];
        if (s == "operator") {
            size_t p = i + 1;
            if (t[p] == "(" && t[p + 1] == ")") p += 2;
            while (p < t.size() && t[p] != "(" && t[p] != ";" && t[p] != "{") ++p;
            if (t[p] != "(") return fallback;
            size_t n = i;
            while (n >= shape.begin + 2 && t[n - 1] == "::" && (isWord(t[n - 2]) || closesAngles(t[n - 2]))) n = beforeAngles(t, n - 2, shape.begin);
            shape.name = n;
            shape.params = p;
            shape.after = skipGroup(t, p);
            shape.found = true;
            return shape;
        }
        if (s == "{" || s == "=" || s == ";" || s == "}") break;
        if (s == "requires") {
            i = skipRequires(t, i);
            continue;
        }
        if (s == "[") {
            i = skipGroup(t, i);
            continue;
        }
        if (s == "<") {
            const size_t next = skipAngles(t, i);
            i = next == i ? i + 1 : next;
            continue;
        }
        if (s != "(") {
            ++i;
            continue;
        }
        const size_t after = skipGroup(t, i);
        if (i > shape.begin + 1 && isShouting(t[i - 1]) && isWord(t[i + 1]) && after == i + 3 && t[after] == "(") {
            const size_t end = skipGroup(t, after);  // static int UNUSED(f)(int a) { }
            if (t[end] == "{" || t[end] == ";") {
                shape.name = i - 1;
                shape.params = after;
                shape.after = end;
                shape.found = true;
                return shape;
            }
        }
        if (i > shape.begin && isWord(t[i + 1]) && !isShouting(t[i - 1]) && !neverAName(t[i - 1]) && after == i + 3 && t[after] == "(") {
            const size_t end = skipGroup(t, after);  // T *(f)(int a) { }   keeps a macro f away
            if (t[end] == "{" || t[end] == ";") {
                shape.name = i;
                shape.params = after;
                shape.after = end;
                shape.found = true;
                return shape;
            }
        }
        const bool named = i > shape.begin && (isWord(t[i - 1]) || closesAngles(t[i - 1])) && !neverAName(t[i - 1]);
        if (named && afterParams(t[after])) {
            HeadShape hit = shape;
            hit.params = i;
            hit.after = after;
            hit.found = true;
            size_t n = beforeAngles(t, i - 1, shape.begin);  // f<int>(...), f<A<int>>(...)
            if (n > shape.begin && t[n - 1] == "~") --n;
            while (n >= shape.begin + 2 && t[n - 1] == "::") {
                const size_t q = beforeAngles(t, n - 2, shape.begin);
                if (!isWord(t[q])) break;
                n = q;
            }
            hit.name = n;
            // ATTRIBUTE(x) FOO void f(): a later candidate is the better one
            if (i == shape.begin + 1 && isShouting(t[i - 1]) && isShouting(t[after])) {
                fallback = hit;
                i = after;
                continue;
            }
            return hit;
        }
        i = after;
    }
    return fallback;
}

std::vector<Ids> splitCommas(const Ids& ids) {
    std::vector<Ids> parts;
    const View t{ids};
    Ids part;
    int depth = 0;
    for (size_t i = 0; i < t.size();) {
        if (t[i] == "<" && depth == 0) {
            const size_t next = skipAngles(t, i);
            if (next != i) {
                for (; i < next; ++i) part.push_back(ids[i]);
                continue;
            }
        }
        if (opens(t[i])) ++depth;
        if (closes(t[i])) --depth;
        if (t[i] == "," && depth == 0) {
            parts.push_back(std::move(part));
            part.clear();
        } else {
            part.push_back(ids[i]);
        }
        ++i;
    }
    if (!part.empty()) parts.push_back(std::move(part));
    return parts;
}

void addExtra(Head& head, const std::string& what) { head.extras[intern(what)] = what; }

// The function is not seen outside its library. It stands where static stood in one file.
bool hidden(const std::string& word) { return oneOf(word, {"G_GNUC_INTERNAL", "DECLSPEC_HIDDEN", "Q_DECL_HIDDEN"}); }

Head readHead(const Ids& ids, bool inClass) {
    const View t{ids};
    const HeadShape shape = shapeOf(t);
    Head head;
    if (!shape.found) return head;
    head.ok = true;
    head.templ = slice(ids, 0, shape.begin);

    for (size_t i = shape.begin; i < shape.name;) {
        const std::string& s = t[i];
        if (s == "[" && t[i + 1] == "[") {
            const size_t end = skipGroup(t, i);
            addExtra(head, join(slice(ids, i, end)));
            i = end;
        } else if (s == "extern" && t[i + 1] == "\"C\"") {
            addExtra(head, "extern \"C\"");
            i += 2;
        } else if (s == "inline" || hidden(s) || (!inClass && (s == "static" || s == "extern"))) {
            head.linkage.push_back(s);
            ++i;
        } else if (oneOf(s, {"virtual", "explicit", "friend", "static", "constexpr", "consteval"})) {
            if (s == "explicit" && t[i + 1] == "(") {
                const size_t end = skipGroup(t, i + 1);
                addExtra(head, join(slice(ids, i, end)));
                i = end;
            } else {
                addExtra(head, s);
                ++i;
            }
        } else {
            head.type.push_back(ids[i++]);
        }
    }

    // name and qualifier
    size_t lastScope = shape.name;
    const size_t nameEnd = shape.params;
    for (size_t i = shape.name; i < nameEnd;) {
        if (t[i] == "operator") break;
        if (t[i] == "<") {
            const size_t next = skipAngles(t, i);
            i = next == i ? i + 1 : next;
            continue;
        }
        if (t[i] == "::") lastScope = i + 1;
        ++i;
    }
    if (lastScope > shape.name) head.qualifier = slice(ids, shape.name, lastScope - 1);
    head.name = slice(ids, lastScope, nameEnd);
    if (head.name.size() == 3 && textOf(head.name[0]) == "(") head.name = {head.name[1]};

    int number = 0;
    for (Ids& param : splitCommas(slice(ids, shape.params + 1, shape.after - 1))) {
        ++number;
        const View p{param};
        size_t eq = 0;
        int depth = 0;
        for (; eq < p.size(); ++eq) {
            if (opens(p[eq])) ++depth;
            if (closes(p[eq])) --depth;
            if (p[eq] == "=" && depth == 0) break;
        }
        if (eq < p.size()) addExtra(head, "argument " + std::to_string(number) + " defaults to " + join(slice(param, eq + 1, param.size())));
        head.params.push_back(slice(param, 0, eq));
    }

    size_t i = shape.after;
    while (i < t.size()) {
        const std::string& s = t[i];
        if (s == "{" || s == ";" || s == ":" || s == "try") break;
        if (s == "=") {
            if (t[i + 1] == "0" && t[i + 2] == ";") {
                addExtra(head, "= 0");
                i += 2;
            }
            break;
        }
        if (hidden(s)) {
            head.linkage.push_back(s);
            ++i;
        } else if (s == "override" || s == "final") {
            addExtra(head, s);
            ++i;
        } else if (isShouting(s) || s == "__attribute__" || (s == "[" && t[i + 1] == "[")) {
            size_t end = i + 1;
            if (s == "[") end = skipGroup(t, i);
            else if (t[end] == "(") end = skipGroup(t, end);
            addExtra(head, join(slice(ids, i, end)));
            i = end;
        } else if (s == "(" || s == "[") {
            const size_t end = skipGroup(t, i);
            for (; i < end; ++i) head.trail.push_back(ids[i]);
        } else {
            head.trail.push_back(ids[i++]);
        }
    }
    head.rest = slice(ids, i, ids.size());
    return head;
}

// True when the '{' that follows these tokens opens a class body.
bool opensClass(const Ids& ids) {
    const View t{ids};
    size_t i = skipTemplate(t, 0);
    bool key = false;
    for (; i < t.size();) {
        if (t[i] == "=" || t[i] == "operator") return false;
        if (t[i] == "enum") return false;
        if (classKey(t[i])) key = true;
        if (t[i] == "<") {
            const size_t next = skipAngles(t, i);
            i = next == i ? i + 1 : next;
        } else if (opens(t[i])) {
            i = skipGroup(t, i);
        } else {
            ++i;
        }
    }
    if (!key) return false;
    size_t last = t.size();
    while (last > 0 && oneOf(t[last - 1], {"const", "volatile", "noexcept", "override", "&", "&&"})) --last;
    if (last > 1 && t[last - 1] == "final" && t[last - 2] == ")") --last;
    // struct X f() {   but not   struct alignas(8) {
    if (last > 0 && t[last - 1] == ")") return last == t.size() && !shapeOf(t).found;
    return true;
}

std::string className(const Ids& ids) {
    const View t{ids};
    size_t i = skipTemplate(t, 0);
    while (i < t.size() && !classKey(t[i])) ++i;
    ++i;
    if (t[i] == "class" || t[i] == "struct") ++i;  // enum class
    std::string name;
    while (i < t.size()) {
        if (t[i] == "[" || ((t[i] == "alignas" || isShouting(t[i]) || t[i] == "__attribute__" || t[i] == "__declspec") && t[i + 1] == "(")) {
            i = skipGroup(t, t[i] == "[" ? i : i + 1);
            continue;
        }
        if (!isWord(t[i]) || t[i] == "final") break;
        if (isWord(t[i + 1]) && t[i + 1] != "final") {  // EXPORT_API Name
            ++i;
            continue;
        }
        name += t[i++];
        if (t[i] == "<") {
            const size_t next = skipAngles(t, i);
            name += join(slice(ids, i, next));
            i = next;
        }
        if (t[i] != "::") break;
        name += t[i++];
    }
    return name.empty() ? "{unnamed}" : name;
}

bool plainForwardClass(const Ids& ids) {
    const View t{ids};
    size_t i = skipTemplate(t, 0);
    if (i > 0 && std::find(ids.begin(), ids.end(), intern("=")) != ids.end()) return false;  // default arguments mean something
    if (t[i] == "enum") ++i;
    if (!classKey(t[i])) return false;
    ++i;
    if (!isWord(t[i])) return false;
    ++i;
    while (t[i] == "::" && isWord(t[i + 1])) i += 2;
    return t[i] == ";" && i + 1 == t.size();
}

// FEATURE(a, "b", ...) for a macro with an #if between its brackets, and the whole line for others.
std::string callName(const Ids& ids) {
    const auto at = std::find_if(ids.begin(), ids.end(), [](int id) { return isDirective(textOf(id)); });
    std::string name = join(Ids(ids.begin(), at)).substr(0, 60);
    if (at != ids.end()) name += (name.back() == ',' ? " ...)" : " ...");
    return name;
}

// @import A.B;   or   import a.b;   A line without its semicolon would take the code after it along.
bool importsModule(const View& t) {
    if ((t[0] != "@import" && t[0] != "import") || !isWord(t[1])) return false;
    size_t i = 2;
    while (t[i] == "." && isWord(t[i + 1])) i += 2;
    return t[i] == ";" && i + 1 == t.size();
}

// _Pragma("pack(1)") and __pragma(pack(1)) are other ways to write #pragma pack(1). Only for pragmas with a state: the others
// stay with the code after them. Nothing when more follows.
std::string pragmaIn(const Ids& ids) {
    const View t{ids};
    if ((t[0] != "_Pragma" && t[0] != "__pragma") || t[1] != "(" || skipGroup(t, 1) != t.size()) return {};
    std::string text = join(slice(ids, 2, ids.size() - 1));
    if (t[0] == "_Pragma") {
        const size_t open = text.find('"');
        if (ids.size() != 4 || open == std::string::npos || text.back() != '"' || text.find('R') < open) return {};
        std::string plain;
        for (size_t i = open + 1; i + 1 < text.size(); ++i) {
            if (text[i] == '\\' && (text[i + 1] == '"' || text[i + 1] == '\\')) ++i;
            plain += text[i];
        }
        text = plain;
    }
    const LexResult line = lex("#pragma " + text + "\n");
    if (line.tokens.size() != 1) return {};
    const std::string& name = line.tokens[0].text();
    for (const char* start : {"pack", "push_macro", "pop_macro", "optimize", "float_control", "runtime_checks", "data_seg", "bss_seg", "const_seg", "code_seg", "init_seg", "execution_character_set", "options align", "warning", "STDC ", "clang attribute", "clang diagnostic",
                              "clang fp", "clang optimize", "clang section", "GCC diagnostic", "GCC optimize", "GCC pop_options", "GCC push_options", "GCC reset_options", "GCC target", "GCC visibility"})
        if (name.compare(8, std::char_traits<char>::length(start), start) == 0 && name.rfind("#pragma optimize=", 0) != 0) return name;
    return {};
}

void describe(Piece& piece) {
    const View t{piece.ids};
    const std::string& first = t[0];
    if (isDirective(first)) {
        piece.name = first;
        piece.kind = first.rfind("#include ", 0) == 0 || first.rfind("#import ", 0) == 0 ? Kind::Include
                     : first.rfind("#define ", 0) == 0                                 ? Kind::Define
                                                                                       : Kind::Directive;
        if (piece.kind == Kind::Define) {
            const size_t end = first.find_first_of(" (", 8);
            piece.name = first.substr(8, end == std::string::npos ? end : end - 8);
        }
        return;
    }
    if (std::string pragma = pragmaIn(piece.ids); !pragma.empty()) {
        piece.kind = Kind::Directive;
        piece.name = std::move(pragma);
        return;
    }
    if (first == "using" && t[1] == "namespace") {
        piece.kind = Kind::Using;
        piece.name = join(piece.ids);
        for (size_t i = 2; i < t.size() && t[i] != ";"; ++i) piece.opened += t[i];
        return;
    }
    if (first == "using" || first == "typedef" || first == "namespace") {
        piece.kind = Kind::Using;
        piece.name = join(piece.ids);
        return;
    }
    if (first == "import" && piece.scopes.empty() && importsModule(t)) {  // C++20
        piece.kind = Kind::Include;
        piece.name = join(piece.ids);
        return;
    }
    if (first[0] == '@') {  // Objective-C
        piece.kind = (first == "@class" || first == "@protocol") && t.size() == 3 ? Kind::ForwardClass : importsModule(t) ? Kind::Include : Kind::Other;
        size_t last = t.size() - 1;
        while (last > 1 && !isWord(t[last])) --last;
        piece.name = first == "@property" ? first + " " + t[last] : piece.kind == Kind::ForwardClass ? t[1] : first + " " + (piece.kind == Kind::Include ? join(slice(piece.ids, 1, piece.ids.size())) : t[1]);
        return;
    }
    if (piece.inClass() && piece.scopes.back().name[0] == '@') {
        if (first == "{") {
            piece.name = "instance variables";
            return;
        }
        if (first == "-" || first == "+") {
            piece.kind = t[t.size() - 1] == "}" ? Kind::Function : Kind::Declaration;
            piece.name = first;
            size_t i = t[1] == "(" ? skipGroup(t, 1) : 1;
            const size_t name = i;
            for (; i < t.size() && t[i] != "{" && t[i] != ";"; ++i) {
                if (t[i] == "(") i = skipGroup(t, i) - 1;
                else if (t[i] == ":") piece.name += (i > name && isWord(t[i - 1]) ? t[i - 1] : "") + ":";
            }
            if (piece.name.size() == 1) piece.name += t[name];
            return;
        }
    }
    if (plainForwardClass(piece.ids)) {
        piece.kind = Kind::ForwardClass;
        piece.name = t[t.size() - 2];
        return;
    }
    if (oneOf(first, {"static_assert", "_Static_assert", "friend", "asm", "__asm__"})) {
        piece.name = join(piece.ids).substr(0, 60);
        return;
    }
    const size_t start = skipTemplate(t, 0);
    for (size_t i = start; i < t.size() && t[i] != "(" && t[i] != "{" && t[i] != "="; ++i) {
        if (t[i] == "enum") {
            piece.kind = Kind::Enum;
            piece.name = t[i + 1] == "class" || t[i + 1] == "struct" ? t[i + 2] : t[i + 1];
            if (!isWord(piece.name)) piece.name = "without a name";
            return;
        }
        if (t[i] == "<") {
            const size_t next = skipAngles(t, i);
            if (next != i) i = next - 1;
        }
    }
    piece.head = readHead(piece.ids, piece.inClass());
    if (piece.head.ok) {
        const View rest{piece.head.rest};
        const bool body = rest.size() > 0 && rest[0] != ";" && !(rest[0] == "=" && rest[1] != "default" && rest[1] != "delete");
        // Type name("text", 3);   makes an object, no parameter of a function looks like that
        const bool arguments = !body && std::any_of(piece.head.params.begin(), piece.head.params.end(), [](const Ids& param) {
            const auto literal = [](const std::string& s) { return s[0] == '\'' || s.back() == '"'; };
            if (param.empty()) return false;
            const char c = textOf(param[0])[0];
            return (c >= '0' && c <= '9') || std::any_of(param.begin(), param.end(), [&](int id) { return literal(textOf(id)); });
        });
        const bool variable = (rest[0] == "=" && !body) || (arguments && !piece.inClass());
        if (!variable) {
            piece.kind = body ? Kind::Function : Kind::Declaration;
            piece.name = join(piece.head.name);
            if (!piece.head.qualifier.empty()) piece.name = join(piece.head.qualifier) + "::" + piece.name;
            if (piece.head.type.empty() && piece.head.qualifier.empty() && isShouting(piece.name) && !piece.inClass()) {  // TEST(Suite, Case)
                piece.name += "(";
                for (size_t i = 0; i < piece.head.params.size(); ++i) piece.name += (i ? ", " : "") + join(piece.head.params[i]);
                piece.name += ")";
            }
            return;
        }
        piece.head = {};
    }
    piece.kind = Kind::Variable;
    size_t end = start;
    while (end < t.size() && t[end] != "=" && t[end] != "{" && t[end] != ";" && t[end] != ":") {
        if (t[end] == "[" && end > start && isWord(t[end - 1])) break;
        if (t[end] == "(" && end > start && isWord(t[end - 1]) && !neverAName(t[end - 1])) break;
        if (end > start + 1 && t[end + 1] == "(" && isWord(t[end - 1]) && (isShouting(t[end]) || oneOf(t[end], {"__attribute__", "__attribute", "asm", "__asm__"}))) {
            const size_t after = skipGroup(t, end + 1);  // int a ALIGNED(8);
            if (oneOf(t[after], {"=", ";", "[", "{"})) break;
        }
        if (t[end] == "<") {
            const size_t next = skipAngles(t, end);
            end = next == end ? end + 1 : next;
        } else {
            end = opens(t[end]) ? skipGroup(t, end) : end + 1;
        }
    }
    piece.name = end > start ? t[end - 1] : first;
    if (!isWord(piece.name) && end > start) {  // no variable: FEATURE(a, 1) with an #if between its brackets, or a statement
        piece.kind = Kind::Other;
        piece.name = isShouting(t[start]) && t[start + 1] == "(" ? callName(piece.ids) : t[start];
        return;
    }
    for (size_t i = start; i + 3 < t.size() && t[i] != "=" && t[i] != "{"; ++i) {  // int (*hook)(int), int (*const hooks[2])(int)
        if (t[i] != "(" || t[i + 1] != "*") continue;
        const size_t at = t[i + 2] == "const" ? i + 3 : i + 2;
        if (isWord(t[at]) && (t[at + 1] == ")" || t[at + 1] == "[")) piece.name = t[at];
    }
}

// Macros that stand alone and never belong to the code after them.
bool standsAlone(const std::string& t) {
    return oneOf(t, {"END_TEST", "Q_OBJECT", "Q_GADGET", "Q_NAMESPACE", "BOOST_AUTO_TEST_SUITE", "BOOST_FIXTURE_TEST_SUITE", "BOOST_AUTO_TEST_SUITE_END"}) ||
           t.find("BEGIN_NAMESPACE") != std::string::npos || t.find("END_NAMESPACE") != std::string::npos ||
           t.find("NAMESPACE_BEGIN") != std::string::npos || t.find("NAMESPACE_END") != std::string::npos ||
           t.find("ASSUME_NONNULL") != std::string::npos || t.find("DEPRECATIONS") != std::string::npos || t.find("DEPRECATED_DECLARATIONS") != std::string::npos ||
           t.find("UNSAFE_BUFFER_USAGE") != std::string::npos || t.find("BEGIN_DECLS") != std::string::npos || t.find("BEGIN_C_DECLS") != std::string::npos || t.find("END_C_DECLS") != std::string::npos || t.find("END_DECLS") != std::string::npos;
}

// type_init(x) and module_init(x) are such lines too, although they are not written in capitals.
bool registers(const std::string& t) {
    return isWord(t) && (t.ends_with("_init") || t.ends_with("_exit") || t.ends_with("_initcall"));
}

// #if defined( A )&&B   and   #if defined A && B   are both   #if defined(A) && B
std::string tidyCondition(const std::string& directive) {
    const size_t start = directive.find(' ');
    if (start == std::string::npos) return directive;
    const auto part = [](char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    std::string out = directive.substr(0, start + 1);
    bool bare = false;  // after "defined" without a bracket
    for (size_t i = start; i < directive.size();) {
        const char c = directive[i];
        if (c == ' ') {
            ++i;
        } else if (part(c)) {
            size_t end = i;
            while (end < directive.size() && part(directive[end])) ++end;
            const std::string word = directive.substr(i, end - i);
            if (part(out.back()) && !bare) out += ' ';
            out += bare ? "(" + word + ")" : word;
            i = end;
            bare = word == "defined" && directive.find_first_not_of(' ', i) != directive.find('(', i);
        } else {
            const std::string two = directive.substr(i, 2);
            const bool both = oneOf(two, {"&&", "||", "==", "!=", "<=", ">="});
            if (both && out.back() != ' ') out += ' ';
            out += both ? two + " " : std::string(1, c);
            i += both ? 2 : 1;
        }
    }
    while (out.back() == ' ') out.pop_back();
    return out;
}

// #if defined(A)   is   #ifdef A
std::string plainCondition(const std::string& raw) {
    const std::string directive = raw.rfind("#if ", 0) == 0 || raw.rfind("#elif ", 0) == 0 ? tidyCondition(raw) : raw;
    for (const bool negated : {false, true}) {
        const std::string from = negated ? "#if !defined(" : "#if defined(";
        if (directive.rfind(from, 0) != 0 || directive.back() != ')') continue;
        const std::string name = directive.substr(from.size(), directive.size() - from.size() - 1);
        if (isWord(name) && name.find_first_of(" ()&|!") == std::string::npos) return (negated ? "#ifndef " : "#ifdef ") + name;
    }
    return directive;
}

// #ifdef A ... #else   is the same place as   #ifndef A
std::string withElse(const std::string& condition, const std::string& directive) {
    if (directive == "#else" && condition.rfind("#ifdef ", 0) == 0 && condition.find('#', 1) == std::string::npos) return "#ifndef " + condition.substr(7);
    if (directive == "#else" && condition.rfind("#ifndef ", 0) == 0 && condition.find('#', 1) == std::string::npos) return "#ifdef " + condition.substr(8);
    if (condition == "#if 0" && directive == "#else") return {};
    if (condition == "#if 0" && directive.rfind("#elif ", 0) == 0) return plainCondition("#if " + directive.substr(6));
    if (directive == "#else" && condition.rfind("#if ", 0) == 0) {  // #if A ... #else   is   #if !A
        const bool negated = condition[4] == '!';
        const std::string word = condition.substr(negated ? 5 : 4);
        if (isWord(word) && word.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos) return (negated ? "#if " : "#if !") + word;
    }
    return condition + " " + directive;
}

struct Open {
    Scope scope;
    std::vector<Token> head;  // class head up to the '{'
    std::string condition;
    int count = 1;            // a::b opens two names with one brace
};

struct Condition {
    std::string text;     // empty when it says nothing about the code under it
    std::string written;  // as it stands in the file
    std::vector<Open> open;
    std::vector<char> brackets;
    bool branches = false;  // an #else or #elif was there
    std::vector<Open> language;  // extern "C" { that an earlier branch opened and did not close
};

class Splitter {
public:
    // emptyElse: an #if without #else leaves the brackets as they were before it. That is what a compiler sees that skips it.
    Splitter(SourceFile& file, std::vector<Token> tokens, bool emptyElse, const PragmaMacros& macros, const LeavingIncludes& includes, const std::vector<Scope>& inside)
        : file_(file), t_(std::move(tokens)), emptyElse_(emptyElse), macros_(macros), includes_(includes), outside_(inside.size()) {
        for (const Scope& scope : inside) open_.push_back({scope, {}, {}});
    }

    void run() {
        const std::string start = open_.empty() ? std::string() : open_.back().scope.access;
        findChecks();
        findGuard();
        findInnerGuards();
        for (i_ = 0; i_ < t_.size() && file_.error.empty();) step();
        if (!file_.error.empty()) return;
        if (!conditions_.empty()) return fail("an #if without #endif", lastLine());
        for (const auto& [text, open] : weight_)
            if (open != 0) return fail("a bracket under an #if has no partner", lastLine());
        if (inObjectiveC() && brackets_.empty()) return fail("an @end is missing", lastLine());
        if (!atTop() || !brackets_.empty()) return fail("a bracket is never closed", current_.empty() ? lastLine() : current_[0].line);
        if (!current_.empty()) flush();
        if (outside_ > 0 && open_.back().scope.access != start) file_.lastAccess = open_.back().scope.access;
        linkMacroLines();
        findPacking();
        findSettings();
    }

private:
    static constexpr size_t kDeepest = 1000;

    // Not in a namespace or class of this file.
    bool atTop() const { return open_.size() <= outside_; }
    const std::string& at(size_t i) const { return i < t_.size() ? t_[i].text() : kNone; }
    int lastLine() const { return t_.empty() ? 1 : t_.back().line; }

    void fail(const char* why, int line) {
        if (!file_.error.empty()) return;
        file_.error = why;
        file_.errorLine = line;
    }

    static std::string word(const std::string& directive) {
        size_t end = 1;
        while (end < directive.size() && directive[end] >= 'a' && directive[end] <= 'z') ++end;
        return directive.substr(1, end - 1);
    }

    struct Block {
        size_t start;
        std::vector<size_t> marks;  // the #if and each #else or #elif
        bool plain = true;          // no #elif
    };

    // #ifdef A  ...  #ifdef A   when nothing in between defines A or takes it back
    bool asksAgain(const std::vector<Block>& around, size_t at_) const {
        const std::string asks = plainCondition(at(at_));
        for (const Block& b : around) {
            if (!b.plain || b.marks.size() != 1 || plainCondition(at(b.start)) != asks) continue;
            const auto changes = [&](const Token& token) {
                const std::string& line = token.text();
                if (line.rfind("#define ", 0) != 0 && line.rfind("#undef ", 0) != 0) return false;
                const size_t from = line.find(' ') + 1;
                return asks.find(line.substr(from, line.find_first_of(" (", from) - from)) != std::string::npos;
            };
            if (std::none_of(t_.begin() + static_cast<std::ptrdiff_t>(b.start), t_.begin() + static_cast<std::ptrdiff_t>(at_), changes)) return true;
        }
        return false;
    }

    // #ifdef A  code  #else  #error  #endif   says nothing about the code: without A nothing is built.
    void findChecks() {
        std::vector<Block> blocks;
        for (size_t k = 0; k < t_.size(); ++k) {
            if (!isDirective(at(k))) continue;
            const std::string w = word(at(k));
            if (w == "if" || w == "ifdef" || w == "ifndef") {
                blocks.push_back({k, {k}});
                if (blocks.size() > kDeepest) return fail("too many levels of brackets or #if", t_[k].line);
            } else if (blocks.empty()) {
                if (w == "endif") return;
            } else if (w == "else") {
                blocks.back().marks.push_back(k);
            } else if (w.rfind("el", 0) == 0) {
                blocks.back().plain = false;
            } else if (w == "endif") {
                const Block block = std::move(blocks.back());
                blocks.pop_back();
                if (block.plain && block.marks.size() == 1 && asksAgain(blocks, block.start)) checks_.insert(block.start);
                if (!block.plain || block.marks.size() != 2) continue;
                const auto stops = [&](size_t from, size_t to) {
                    for (size_t i = from; i < to; ++i)
                        if (at(i).rfind("#error", 0) != 0) return false;
                    return from < to;
                };
                if (stops(block.marks[1] + 1, k)) checks_.insert(block.marks[0]);
                if (stops(block.marks[0] + 1, block.marks[1])) checks_.insert(block.marks[1]);
            }
        }
    }

    // Lines that may stand around an include guard without weakening it.
    bool besideGuard(const std::string& s) const {
        return s.rfind("#include ", 0) == 0 || s.rfind("#import ", 0) == 0 || (s.rfind("#pragma ", 0) == 0 && s.rfind("#pragma pack", 0) != 0);
    }

    void findGuard() {
        size_t i = 0;
        int around = 0;
        for (; i < t_.size(); ++i) {
            if (at(i) == "#pragma once") file_.guarded = true;
            else if (checks_.count(i)) ++around;
            else if (at(i).rfind("#if", 0) == 0 && at(i + 1).rfind("#error", 0) == 0 && at(i + 2) == "#endif") i += 2;  // include this one through another header
            else if (isMainFile(file_.path) || !besideGuard(at(i))) break;
        }
        const std::string a = tidyCondition(at(i));
        std::string name;
        if (a.rfind("#ifndef ", 0) == 0) name = a.substr(8);
        if (a.rfind("#if !defined(", 0) == 0 && a.back() == ')') name = a.substr(13, a.size() - 14);
        if (name.empty() || (at(i + 1) != "#define " + name && at(i + 1) != "#define " + name + " 1")) return;
        int depth = 0;
        for (size_t k = i; k < t_.size(); ++k) {
            if (!isDirective(at(k))) continue;
            const std::string w = word(at(k));
            if (w == "if" || w == "ifdef" || w == "ifndef") ++depth;
            if ((w == "else" || w == "elif") && depth == 1) return;
            if (w == "endif" && --depth == 0) {
                for (++k; k < t_.size(); ++k) {
                    if (at(k) == "#endif" && --around >= 0) continue;
                    if (around > 0 && (at(k) == "#else" || at(k).rfind("#error", 0) == 0)) continue;
                    if (isMainFile(file_.path) || !besideGuard(at(k))) return;
                }
                guardIf_ = i;
                file_.guarded = true;
                file_.guardName = name;
            }
        }
    }

    // The same around a part of a header: #ifndef DIR_NAME_H, #define DIR_NAME_H. The name has to be the one of the file,
    // because #ifndef HAVE_X in the same form is a question.
    void findInnerGuards() {
        if (isMainFile(file_.path)) return;
        const auto plain = [](const std::string& s) {
            std::string out;
            for (const char c : s)
                if (c >= 'a' && c <= 'z') out += static_cast<char>(c - 32);
                else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out += c;
            return out;
        };
        const std::string own = plain(file_.path.substr(file_.path.rfind('/') + 1));
        for (size_t i = 0; i + 1 < t_.size(); ++i) {
            if (i == guardIf_ || at(i).rfind("#ifndef ", 0) != 0) continue;
            const std::string name = at(i).substr(8);
            if (at(i + 1) != "#define " + name || !(plain(name).ends_with(own) || plain(name).ends_with(own + "INCLUDED"))) continue;
            int depth = 0;
            for (size_t k = i; k < t_.size(); ++k) {
                if (!isDirective(at(k))) continue;
                const std::string w = word(at(k));
                if (w == "if" || w == "ifdef" || w == "ifndef") ++depth;
                if (w.rfind("el", 0) == 0 && depth == 1) break;
                if (w != "endif" || --depth > 0) continue;
                innerGuards_.insert(i);
                file_.innerGuards.push_back(name);
                break;
            }
        }
    }

    // What a branch opens has to be closed by another branch with the same condition.
    void weigh(const Condition& c) {
        weight_[c.written] += static_cast<int>(open_.size() + brackets_.size()) - static_cast<int>(c.open.size() + c.brackets.size());
    }

    std::string condition() const {
        std::string all;
        for (const Condition& c : conditions_) {
            if (c.text.empty()) continue;
            if (!all.empty()) all += " / ";
            all += c.text;
        }
        return all;
    }

    void step() {
        // Each piece names everything around it, so thousands of levels would take all memory. People and compilers stop far earlier.
        if (open_.size() > kDeepest || conditions_.size() > kDeepest) return fail("too many levels of brackets or #if", t_[std::min(i_, t_.size() - 1)].line);
        const std::string& s = at(i_);
        if (isDirective(s)) return directive();
        if (current_.empty() && brackets_.empty()) {
            if (s == "}") return closeScope();
            if (s == ";") {
                ++i_;
                return;
            }
            if (openNamespace() || objectiveC()) return;
            if (accessLabel()) return;
            condition_ = condition();
            if (statePragma()) return;
        }
        if (brackets_.empty() && s == "@end") return flush();
        if (brackets_.empty() && opensObjectiveC(s) && objectiveC()) return;  // EXPORT @interface
        current_.push_back(t_[i_]);
        if (opens(s)) {
            // A file with nothing but  {1, "a"}, {2, "b"},  can have 20,000 of them, and each look goes over all that came before.
            const bool inList = current_.size() > 1 && current_.front().text() == "," && current_[current_.size() - 2].text() == ",";
            if (s == "{" && brackets_.empty() && !isClass_ && !inList && opensClass(currentIds(1))) {
                Open open;
                const Ids ids = currentIds(1);
                open.scope.what = Scope::What::Class;
                open.scope.name = className(ids);
                const View v{ids};  // template <class T> struct X is still public by default
                size_t k = skipTemplate(v, 0);
                while (k < v.size() && !classKey(v[k])) ++k;
                open.scope.access = v[k] == "class" ? "private:" : "public:";
                open.head = std::move(current_);
                open.condition = condition_;
                current_.clear();
                open_.push_back(std::move(open));
                ++i_;
                return;
            }
            brackets_.push_back(s[0]);
            ++i_;
            return;
        }
        if (closes(s)) {
            if (brackets_.empty()) {
                if (s != "}") return fail("a closing bracket without its opening one", t_[i_].line);
                current_.pop_back();  // code without a semicolon before the end of a scope
                flush();
                return closeScope();
            }
            const char want = brackets_.back() == '(' ? ')' : brackets_.back() == '[' ? ']' : '}';
            if (s[0] != want) return fail("brackets do not match", t_[i_].line);
            brackets_.pop_back();
        }
        ++i_;
        if (!brackets_.empty()) return;
        if (!tailOf_.empty()) return flush();
        const bool methodGoesOn = s == ";" && at(i_) == "{" && inObjectiveC() && open_.back().scope.name.rfind("@implementation", 0) == 0 && std::string("-+").find(current_[0].text()) != std::string::npos;
        if (methodGoesOn) return;  // - (void)f; { ... }   is an old way to write a method
        if (s == ";") return flush();
        if (s == "}" && bodyEnds()) return flush();
        if (macroLineEnds(s)) return flush();
    }

    // _Pragma("pack(1)")   is a line of its own, whatever stands behind it.
    bool statePragma() {
        if (macros_.count(at(i_)) && at(i_ + 1) != "(") {
            current_.push_back(t_[i_++]);
            flush();
            return true;
        }
        if ((at(i_) != "_Pragma" && at(i_) != "__pragma") || at(i_ + 1) != "(") return false;
        Ids ids;
        for (size_t k = i_, depth = 0; k < t_.size() && !isDirective(at(k)); ++k) {
            ids.push_back(t_[k].id);
            if (opens(at(k))) ++depth;
            if (closes(at(k)) && --depth == 0) break;
        }
        if (pragmaIn(ids).empty()) return false;
        current_.assign(t_.begin() + static_cast<std::ptrdiff_t>(i_), t_.begin() + static_cast<std::ptrdiff_t>(i_ + ids.size()));
        i_ += ids.size();
        flush();
        return true;
    }

    Ids currentIds(size_t drop = 0) const {
        Ids ids;
        ids.reserve(current_.size());
        for (size_t i = 0; i + drop < current_.size(); ++i) ids.push_back(current_[i].id);
        return ids;
    }

    bool bodyEnds() const {
        const std::string& first = current_[0].text();
        if (first == "{" || (inObjectiveC() && (first == "-" || first == "+"))) return true;
        const std::string& next = at(i_);
        if (next == "," || next == "{" || next == "catch" || next == "(" || next == "...") return false;
        const Ids ids = currentIds();
        const View t{ids};
        const HeadShape shape = shapeOf(t);
        if (!shape.found) return false;
        for (size_t i = shape.after; i < t.size() && t[i] != "{" && t[i] != ":"; ++i)
            if (t[i] == "=") return false;
        return true;
    }

    // Whether the line before or the next one starts with the same word, or this line stands in a row of another one.
    bool inRow(const std::string& word) const {
        if (!isWord(word) || oneOf(word, {"__attribute__", "__attribute", "__declspec", "alignas", "_Alignas", "_Pragma", "__pragma"})) return false;
        return listed_ == word || at(i_) == word || (!listed_.empty() && (at(i_) == listed_ || i_ >= t_.size() || isDirective(at(i_))));
    }

    bool macroLineEnds(const std::string& last) const {
        const std::string& first = current_[0].text();
        const bool one = current_.size() == 4 && registers(first) && isWord(current_[2].text()) && current_[2].text() != "void";
        // row(a, 1)  row(b, 2)  on lines of their own: a list for a macro, whatever its name looks like
        const bool list = inRow(first);
        if (!isShouting(first) && !one && !list) return false;
        const std::string& next = at(i_);
        const bool newLine = i_ >= t_.size() || t_[i_].line > current_.back().line;
        if (current_.size() == 1) return newLine && next != "(" && (standsAlone(first) || framesFile());
        if (last != ")" || current_[1].text() != "(") return false;
        int depth = 0;  // only NAME ( ... ), nothing behind the bracket
        for (size_t k = 1; k < current_.size(); ++k) {
            if (opens(current_[k].text())) ++depth;
            if (closes(current_[k].text()) && --depth == 0 && k + 1 != current_.size()) return false;
        }
        if (!newLine) return false;
        return !oneOf(next, {"{", ";", ":", ",", "=", "->", "const", "noexcept", "override", "final", "try", "&", "&&", ".", "(", "["});
    }

    // FOO_BEGIN on a line of its own, and nothing it could belong to follows: a namespace, an #include or the end of the file.
    bool framesFile() const {
        size_t k = i_;
        const auto lonely = [&](size_t n) { return isShouting(at(n)) && t_[n].line > t_[n - 1].line && (n + 1 >= t_.size() || (t_[n + 1].line > t_[n].line && at(n + 1) != "(")); };
        while (k < t_.size() && lonely(k)) ++k;
        const std::string& s = at(k);
        if (s == "namespace" || (s == "inline" && at(k + 1) == "namespace") || (s == "extern" && at(k + 2) == "{") || s.rfind("#include ", 0) == 0) return true;
        while (at(k) == "#endif") ++k;
        return k >= t_.size() && atTop();
    }

    // A condition with __cplusplus in it, and not one that asks for its absence.
    static bool trueInCpp(const std::string& text) {
        const std::string name = "__cplusplus";
        for (size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + 1)) {
            if ((at > 0 && wordChar(text[at - 1])) || (at + name.size() < text.size() && wordChar(text[at + name.size()]))) continue;
            const std::string before = text.substr(0, at);
            if (!before.ends_with("#ifndef ") && !before.ends_with("!defined(")) return true;
        }
        return false;
    }

    // #ifdef _cplusplus  extern "C" {  #endif   is no extern "C" for a C++ compiler, the name is another one.
    void underCondition(const Condition& c) {
        if (c.text.empty() || open_.size() <= c.open.size() || trueInCpp(c.text)) return;
        for (size_t i = c.open.size(); i < open_.size(); ++i)
            if (Scope& scope = open_[i].scope; scope.what == Scope::What::Language) scope.name += " under '" + c.text + "'";
    }

    bool onlyLanguage(const Condition& c) const {
        return open_.size() > c.open.size() && brackets_.size() == c.brackets.size() &&
               std::all_of(open_.begin() + static_cast<std::ptrdiff_t>(c.open.size()), open_.end(), [](const Open& open) { return open.scope.what == Scope::What::Language; });
    }

    void directive() {
        const std::string& s = at(i_);
        const std::string w = word(s);
        const int line = t_[i_].line;
        const bool inside = !current_.empty();
        if ((w == "else" || w == "endif") && s.size() > w.size() + 1 && s[w.size() + 1] != ' ') return fail("a preprocessor line that makes no sense", line);
        if (w == "if" || w == "ifdef" || w == "ifndef") {
            const std::string written = guardIf_ == i_ || innerGuards_.count(i_) ? std::string() : plainCondition(s);
            conditions_.push_back({checks_.count(i_) || written == "#if 1" ? std::string() : written, written, open_, brackets_, false, {}});
        } else if (w == "elif" || w == "else" || w == "elifdef" || w == "elifndef") {
            if (conditions_.empty()) return fail("an #else without #if", line);
            Condition& c = conditions_.back();
            if (emptyElse_) weigh(c);
            c.branches = true;
            underCondition(c);
            if (onlyLanguage(c)) c.language = open_;
            open_ = c.open;
            brackets_ = c.brackets;
            if (!inside && !brackets_.empty() && !file_.pieces.empty() && tailOf_.empty()) tailOf_ = file_.pieces.back().name;
            c.written = withElse(c.written, plainCondition(s));
            c.text = checks_.count(i_) ? std::string() : c.written;
        } else if (w == "endif") {
            if (conditions_.empty()) return fail("an #endif without #if", line);
            if (emptyElse_ && !conditions_.back().branches && !conditions_.back().text.empty()) {
                weigh(conditions_.back());
                open_ = conditions_.back().open;
                brackets_ = conditions_.back().brackets;
            }
            underCondition(conditions_.back());
            // #ifdef __cplusplus  extern "C" {  #else  ...  #endif   leaves it open like the same lines without #else
            if (!conditions_.back().language.empty() && open_.size() == conditions_.back().open.size() && brackets_.size() == conditions_.back().brackets.size()) open_ = conditions_.back().language;
            conditions_.pop_back();
        } else if (!inside) {
            ++i_;
            if (s == "#pragma once") {
                file_.guarded = true;
                return;
            }
            if ((guardIf_ != kNoGuard && i_ - 1 == guardIf_ + 1) || (i_ > 1 && innerGuards_.count(i_ - 2))) return;
            condition_ = condition();
            current_.push_back(t_[i_ - 1]);
            return flush();
        }
        if (inside) current_.push_back(t_[i_]);
        ++i_;
    }

    static bool opensObjectiveC(const std::string& s) { return s == "@interface" || s == "@implementation" || s == "@protocol"; }
    bool inObjectiveC() const { return !open_.empty() && open_.back().scope.name[0] == '@'; }

    // @interface A (B) : C <D> { int x; }   opens a scope that ends at @end. Its head is a piece, like the head of a class.
    bool objectiveC() {
        const std::string& s = at(i_);
        if (s == "@end") {
            if (!inObjectiveC()) {
                fail("an @end without its beginning", t_[i_].line);
                return true;
            }
            closeScope();
            flush();
            return true;
        }
        if (inObjectiveC() && (s == "@optional" || s == "@required")) {
            open_.back().scope.access = s;
            ++i_;
            return true;
        }
        if (!opensObjectiveC(s) || !isWord(at(i_ + 1)) || (s == "@protocol" && (at(i_ + 2) == ";" || at(i_ + 2) == ","))) return false;
        if (inObjectiveC()) {
            fail("an @end is missing", t_[i_].line);
            return true;
        }
        Open open;
        open.condition = condition();
        open.scope.what = Scope::What::Class;
        open.scope.name = s + " " + at(i_ + 1);
        open.scope.access = "@required";
        size_t k = i_ + 2;
        while (k < t_.size()) {
            if (at(k) == ":" && isWord(at(k + 1))) {
                k += 2;
            } else if (at(k) == "(" || at(k) == "<") {
                const bool category = at(k) == "(";
                const size_t from = k;
                int depth = 0;
                for (; k < t_.size(); ++k) {
                    const std::string& c = at(k);
                    if (c == "(" || c == "<") ++depth;
                    if (c == ")" || c == ">") --depth;
                    if (c == ">>") depth -= 2;
                    if (depth <= 0) break;
                }
                ++k;
                if (category) {
                    Ids ids;
                    for (size_t n = from; n < k && n < t_.size(); ++n) ids.push_back(t_[n].id);
                    open.scope.name += " " + join(ids);
                }
            } else {
                break;
            }
        }
        k = std::min(k, t_.size());
        current_.insert(current_.end(), t_.begin() + static_cast<std::ptrdiff_t>(i_), t_.begin() + static_cast<std::ptrdiff_t>(k));
        open.head = std::move(current_);
        current_.clear();
        open_.push_back(std::move(open));
        i_ = k;
        return true;
    }

    bool openNamespace() {
        size_t k = i_;
        Open open;
        open.condition = condition();
        if (at(k) == "extern" && at(k + 1).rfind("\"C", 0) == 0 && at(k + 2) == "{") {
            open.scope.what = Scope::What::Language;
            open.scope.name = at(k + 1);
            k += 2;
        } else if (at(k) == "export" && at(k + 1) == "{") {
            open.scope.what = Scope::What::Language;
            open.scope.name = "export";
            ++k;
        } else {
            if (at(k) == "export") ++k;
            if (at(k) == "inline") ++k, open.scope.isInline = true;
            if (at(k) != "namespace") return false;
            ++k;
            std::string name;
            while (k < t_.size() && (isWord(at(k)) || at(k) == "::" || at(k) == "[" || at(k) == "(")) {
                if (at(k) == "[" || at(k) == "(") {
                    int depth = 0;
                    do {
                        if (opens(at(k))) ++depth;
                        if (closes(at(k))) --depth;
                        open.scope.words += at(k++);
                    } while (k < t_.size() && depth > 0);
                    continue;
                }
                if (at(k) == "inline" || (isWord(at(k + 1)) && at(k) != "::")) {
                    open.scope.words += at(k++) + " ";
                    continue;
                }
                name += at(k++);
            }
            if (at(k) != "{") return false;
            open.scope.name = name.empty() ? "{unnamed}" : name;
        }
        open_.push_back(std::move(open));
        i_ = k + 1;
        return true;
    }

    bool accessLabel() {
        if (open_.empty() || open_.back().scope.what != Scope::What::Class) return false;
        const std::string& s = at(i_);
        if (!oneOf(s, {"public", "private", "protected", "signals", "Q_SIGNALS"})) return false;
        size_t k = i_ + 1;
        std::string label = s;
        while (isWord(at(k))) label += " " + at(k++);
        if (at(k) != ":") return false;
        open_.back().scope.access = label + ":";
        i_ = k + 1;
        return true;
    }

    void closeScope() {
        if (atTop()) return fail("a closing bracket without its opening one", t_[i_].line);
        const size_t depth = open_.size();
        Open open = std::move(open_.back());
        open_.pop_back();
        // #ifdef A  }  #endif   ends a scope that was open before the #ifdef. Without A the code behind it stands inside.
        const bool language = open.scope.what == Scope::What::Language;
        const auto within = std::find_if(conditions_.begin(), conditions_.end(), [&](const Condition& c) { return !c.text.empty() && c.open.size() >= depth && !(language && (trueInCpp(c.text) || open.scope.name.find(" under '") != std::string::npos)); });
        if (within != conditions_.end() && open.scope.name[0] != '@') {
            Piece end;
            end.kind = Kind::Other;
            end.name = "the end of " + (open.scope.name == "{unnamed}" ? "an unnamed scope" : open.scope.name) + " under " + within->text;
            end.file = file_.path;
            end.tokens = {t_[i_]};
            end.ids = {t_[i_].id, intern(open.scope.name)};
            end.line = t_[i_].line;
            end.condition = condition();
            for (const Open& around : open_) end.scopes.push_back(around.scope);
            file_.pieces.push_back(std::move(end));
        }
        if ((t_[i_].text() == "@end") != (open.scope.name[0] == '@')) return fail(open.scope.name[0] == '@' ? "an @end is missing" : "an @end without its beginning", t_[i_].line);
        if (open.scope.what == Scope::What::Class) {
            // the head goes on after the body: } name;
            current_ = std::move(open.head);
            current_.push_back(t_[i_]);
            condition_ = open.condition;
            isClass_ = true;
            className_ = open.scope.name;
        }
        ++i_;
    }

    void flush() {
        Piece piece;
        piece.file = file_.path;
        piece.tokens = std::move(current_);
        current_.clear();
        piece.ids.reserve(piece.tokens.size());
        for (const Token& token : piece.tokens) piece.ids.push_back(token.id);
        piece.line = piece.tokens.empty() ? lastLine() : piece.tokens[0].line;
        piece.condition = condition_;
        for (const Open& open : open_) piece.scopes.push_back(open.scope);
        const bool wasClass = isClass_;
        isClass_ = false;
        if (piece.tokens.empty()) return;
        if (inObjectiveC() && piece.tokens.size() == 2 && piece.tokens[0].text() == "{") return;  // no instance variables
        // C code between two methods means the same as outside. A macro may stand for a method, so it stays inside.
        for (size_t i = 0; i < piece.scopes.size(); ++i) {
            if (piece.scopes[i].name.rfind("@implementation", 0) != 0) continue;
            const std::string& first = piece.tokens[0].text();
            const std::string& last = piece.tokens.back().text();
            const bool inside = i + 1 == piece.scopes.size() && (std::string("-+{@").find(first[0]) != std::string::npos || isShouting(first) || (!isDirective(first) && last != ";" && last != "}"));
            if (!inside) piece.scopes.erase(piece.scopes.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
        const size_t many = piece.tokens.size();
        for (size_t i = 0; i < many && !macros_.empty(); ++i)
            if (const auto it = macros_.find(piece.tokens[i].text()); it != macros_.end() && (i == 0 || i + 2 >= many)) piece.pragmas.insert(piece.pragmas.end(), it->second.begin(), it->second.end());
        if (wasClass) {
            piece.kind = Kind::Class;
            piece.name = className_;
        } else if (piece.tokens.size() == 1 && !piece.pragmas.empty()) {
            piece.kind = Kind::Directive;
            piece.name = piece.tokens[0].text();
            const std::string framed = "_" + piece.name + "_";
            piece.alone = atTop() && std::any_of(kFrames.begin(), kFrames.end(), [&](const char* part) { return framed.find(part) != std::string::npos; });
        } else {
            const std::string& last = piece.tokens.back().text();
            describe(piece);
            const std::string& word = piece.tokens[0].text();
            const auto has = [&](const char* part) { return ("_" + word + "_").find(part) != std::string::npos; };
            const bool call = piece.tokens.size() > 2 && last == ")" && piece.tokens[1].text() == "(" && isWord(word);
            const bool list = call && inRow(word);
            if (!list || listed_.empty()) listed_ = list ? word : std::string();
            const bool macro = isShouting(word) || (piece.tokens.size() == 4 && registers(word)) || list;
            const bool frame = atTop() && std::any_of(kFrames.begin(), kFrames.end(), has);
            const bool ended = macro && frame && piece.tokens.size() == 2 && last == ";";  // X_BEGIN_DECLARATIONS;
            if (macro && (ended || (last != ";" && last != "}")) && piece.kind != Kind::Define) {
                piece.kind = Kind::MacroLine;
                piece.name = callName(piece.ids);
                piece.head = {};
                piece.alone = ended || standsAlone(word) || (piece.tokens.size() == 1 && frame && framesFile());
                piece.closes = piece.tokens.size() > 1 && has("_END_");
                size_t next = i_;
                while (isDirective(at(next))) ++next;
                const bool opensTable = isShouting(at(next)) && ("_" + at(next)).find("_BEGIN_") != std::string::npos;
                piece.complete = at(next) == "}" || at(next) == "namespace" || opensTable || (next >= t_.size() && atTop() && isMainFile(file_.path));
            }
        }
        if (!tailOf_.empty()) {  // FEATURE(a,  #if X  1)  #else  2)  #endif   the second end is a piece of its own
            piece.kind = Kind::Other;
            piece.name = "end of " + tailOf_ + " after #else";
            piece.head = {};
            tailOf_.clear();
        }
        // Also for   struct S { ... }  #include "pack_end.h"   where the header has the semicolon.
        for (size_t i = 0; i < many && !includes_.empty(); ++i)
            if (const auto it = isDirective(piece.tokens[i].text()) ? includes_.find(piece.tokens[i].text()) : includes_.end(); it != includes_.end())
                for (const auto& [name, left] : it->second) {
                    Left& all = piece.leaves[name];
                    all.steps.insert(all.steps.end(), left.steps.begin(), left.steps.end());
                    all.from = left.from;
                }
        file_.pieces.push_back(std::move(piece));
    }

    void linkMacroLines() {
        std::vector<Piece>& all = file_.pieces;
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i].kind != Kind::MacroLine || all[i].alone) continue;
            if (i + 1 < all.size() && all[i + 1].scopes.size() == all[i].scopes.size()) all[i].follower = static_cast<int>(i) + 1;
        }
    }

    // Whether any line can say something about this pragma. Most files have none for most of them, and following one takes time.
    bool speaksOf(const std::string& name) {
        if (!lookedForPragmas_) {
            lookedForPragmas_ = true;
            for (const Piece& p : file_.pieces) {
                if (p.kind == Kind::Include || (p.kind == Kind::Directive && p.name.rfind("#pragma ", 0) == 0)) pragmaLines_ += p.name + "\n";
                for (const std::string& line : p.pragmas) pragmaLines_ += line + "\n";
                for (const auto& [left, steps] : p.leaves) leftNames_.insert(left);
            }
        }
        const auto is = [&](const char* start) { return name.rfind(start, 0) == 0; };
        const std::string word = is("GCC ") ? "GCC " : is("clang section") ? "clang section" : is("clang attribute") ? "clang attribute" : is("omp ") ? "declare target" : name;
        return pragmaLines_.find(word) != std::string::npos || leftNames_.count(name) || file_.entered.all.count(name);
    }

    // A state with very many conditions, without them:   1 under '#if' or 2 under '#if'.   Headers that include each other in several ways
    // hand the same line on again and again, each time with one more condition, and the text would double with every header.
    static std::string shorterState(std::string state, const std::string& between) {
        if (state.size() < 4000) return state;
        const std::string under = " under '";
        std::vector<std::string> values;
        std::string value;
        bool conditional = false;
        for (size_t i = 0; i <= state.size();) {
            if (state.compare(i, under.size(), under) == 0) {
                i = std::min(state.find('\'', i + under.size()), state.size() - 1) + 1;
                conditional = true;
            } else if (i == state.size() || state.compare(i, between.size(), between) == 0) {
                if (conditional) value += " under '#if'";
                if (std::find(values.begin(), values.end(), value) == values.end()) values.push_back(value);
                value.clear();
                conditional = false;
                i += between.size();
            } else {
                value += state[i++];
            }
        }
        std::string all;
        for (const std::string& v : values) all += (all.empty() ? "" : between) + v;
        return all;
    }

    // Follows the lines of one pragma with a state. askOf gives push, push,VALUE, pop, a value, or nothing when a piece is no
    // such line. Lines under an #if count with their condition. An #if and its #else may each have such a line, and both are one step.
    // addsUp: a value does not end the ones before it. name: of the pragma, for what headers leave behind.
    template <typename AskOf, typename Tell>
    void followPragma(const std::string& name, AskOf askOf, Tell tell, bool addsUp = false) {
        if (!speaksOf(name)) return;
        const auto entered = file_.entered.all.find(name);
        const std::string start = entered == file_.entered.all.end() ? std::string() : entered->second;
        std::string now = start;
        std::vector<std::string> outer;
        const std::string* last = nullptr;  // the condition of the line before, when nothing but directives came after it
        std::string beforeLast;
        // For the file that includes this one: the pops without a push, and then a level for each push without a pop.
        struct Level {
            std::string value;
            bool set = false;
        };
        std::vector<Level> levels(1);
        levels[0].value = start;
        size_t pops = 0;
        bool eitherWay = false;  // one branch of an #if has a push and the other a pop, so it depends on a macro
        std::string lastAsk;
        std::string from = file_.path;
        bool emptyPop = false;  // the line before was a pop without a push
        const auto follow = [&](const std::string& ask, const std::string& where) {
            const bool other = last && !where.empty() && !last->empty() && where != *last;  // the other branch
            const std::string condition = where.empty() ? "" : " under '" + where + "'";
            const auto set = [&](const std::string& value) {
                if (addsUp) {
                    if (value.empty() && condition.empty()) now.clear();
                    else now = shorterState(now + (now.empty() ? "" : ",") + (value.empty() ? "reset" : value) + condition, ",");
                    levels.back() = {now, true};
                    return;
                }
                const std::string kept = other ? now : where.empty() || value.empty() ? std::string() : beforeLast;
                now = shorterState(kept + (kept.empty() || value.empty() ? "" : " or ") + (value.empty() ? "" : value + condition), " or ");
                levels.back() = {now, true};
            };
            const std::string was = now;
            beforeLast = now;
            const auto is = [](const std::string& s, const char* word) { return s.rfind(word, 0) == 0; };
            if (other && ((is(ask, "pop") && is(lastAsk, "push")) || (is(ask, "push") && is(lastAsk, "pop")))) eitherWay = true;
            lastAsk = ask;
            const bool wasEmptyPop = std::exchange(emptyPop, false);
            if (is(ask, "pop")) {
                if (!other && levels.size() > 1) {
                    levels.pop_back();
                } else if (!other) {
                    ++pops;
                    levels.back() = {};
                    emptyPop = outer.empty() && !now.empty();
                }
                if (!other && !outer.empty()) {
                    now = outer.back();
                    outer.pop_back();
                }
            } else if (is(ask, "push")) {
                if (!other) outer.push_back(was);
                if (!other) levels.push_back({now, false});
                if (const size_t comma = ask.rfind(','); comma != std::string::npos) set(ask.substr(comma + 1));
            } else if (ask.empty() && other && wasEmptyPop) {  // pack(1) ...  #ifdef _AIX  pack(pop)  #else  pack()  #endif
                --pops;
                now.clear();
                levels.back() = {now, true};
            } else {
                set(ask);
            }
            last = &where;
        };
        for (Piece& p : file_.pieces) {
            if (const std::optional<std::string> line = askOf(p)) {
                follow(*line, p.condition);
                from = file_.path;
            } else {
                if (!preprocessorLine(p)) last = nullptr;
                tell(p, now);
                if (p.kind == Kind::Include && !now.empty()) p.around[name] = now;
            }
            for (const std::string& pragma : p.pragmas) {
                Piece written;
                written.kind = Kind::Directive;
                written.name = pragma;
                if (const std::optional<std::string> line = askOf(written)) follow(*line, p.condition);
            }
            if (const auto left = p.leaves.find(name); left != p.leaves.end()) {
                for (const std::string& step : left->second.steps) {
                    // Two headers can include the same third one. It has a guard then, and its options count once.
                    if (addsUp && !step.empty() && ("," + now + ",").find("," + step + (p.condition.empty() ? "" : " under '" + p.condition + "'") + ",") != std::string::npos) continue;
                    follow(step, p.condition);
                }
                from = left->second.from;
            }
        }
        if (eitherWay || (pops == 0 && levels.size() == 1 && !levels[0].set)) return;
        // One header that leaves a push open can come in on many ways, and each way counts here. Nobody writes so many, and the numbers would
        // grow with each header, up to all memory.
        if (pops + levels.size() > 100) return;
        file_.leaves[name].from = from;
        std::vector<std::string>& steps = file_.leaves[name].steps;
        steps.assign(pops, "pop");
        for (size_t i = 0; i < levels.size(); ++i) {
            if (i > 0) steps.push_back("push");
            if (!levels[i].set) continue;
            const std::string& outside = i > 0 ? levels[i - 1].value : start;
            const bool more = addsUp && levels[i].value.rfind(outside, 0) == 0;
            std::string value = more ? levels[i].value.substr(outside.size()) : levels[i].value;
            if (more && value.rfind(',', 0) == 0) value.erase(0, 1);
            steps.push_back(std::move(value));
        }
    }

    // #pragma pack(push, 1)  struct A { ... };  #pragma pack(pop)     The layout of A follows these lines, not only its own text.
    void findPacking() {
        followPragma(
            "pack",
            [](const Piece& p) -> std::optional<std::string> {
                if (p.kind == Kind::Directive && p.name.rfind("#pragma pack", 0) == 0) {
                    std::string ask = withoutBrackets(p.name.substr(12));
                    if (ask.rfind("__p", 0) == 0) ask.erase(0, 2);  // __push and __pop of Watcom
                    if (ask == "0" || ask == "push,0") ask.pop_back();  // what holds without a line
                    // pack(push, before)   gives this place a name, and the number stays. A macro can be a number.
                    if (const std::string last = ask.substr(ask.rfind(',') + 1); ask.rfind("push,", 0) == 0 && std::islower(static_cast<unsigned char>(last[0]))) return "push";
                    return ask == "show" ? std::nullopt : std::optional(ask);
                }
                if (p.kind != Kind::Include || p.leaves.count("pack")) return std::nullopt;  // a file of the repository says what it does
                const std::string header = p.name.substr(p.name.find_last_of("/<\" ", p.name.size() - 2) + 1);
                if (header.rfind("poppack.h", 0) == 0) return "pop";
                if (header.rfind("pshpack", 0) == 0) return "push," + header.substr(7, 1);
                return std::nullopt;
            },
            [](Piece& p, const std::string& now) {
                if (!now.empty() && hasLayout(p)) p.packing = now;
            });
    }

    // A class, or a function with a class in it.
    static bool hasLayout(const Piece& p) {
        if (p.kind == Kind::Function)
            for (size_t i = 0; i + 2 < p.ids.size(); ++i)
                if (classKey(textOf(p.ids[i])) && (textOf(p.ids[i + 1]) == "{" || textOf(p.ids[i + 2]) == "{")) return true;
        return p.kind == Kind::Class;
    }

    // Log log;   Log log = make();   std::string s = "x";   run code when the program starts,   int n = 1;   const char* s = "x";   do not.
    static bool madeAtStart(const Piece& p) {
        if (p.kind != Kind::Variable || p.inClass()) return false;
        bool plain = false, isExtern = false, value = false, call = false;
        int angles = 0;
        for (size_t i = 0; i < p.ids.size(); ++i) {
            const std::string& word = textOf(p.ids[i]);
            if (word == "constexpr" || word == "constinit") return false;
            if (word == "extern") isExtern = true;
            if (!value && (word == "=" || word == "{" || word == "(")) value = true;
            if (value) call = call || word == "(" || word == "new";
            else if (word == "<") ++angles;
            else if (word == ">") --angles;
            else if (word == ">>") angles -= 2;
            else if (angles == 0) plain = plain || oneOf(word, {"*", "int", "char", "bool", "float", "double", "long", "short", "unsigned", "signed", "size_t", "wchar_t"});
        }
        return isExtern && !value ? false : !plain || call;
    }

    // "\xc3\xa4" or "\\u00e4", which a compiler writes in one character set or another. L"" and u8"" have their own.
    static bool foreignText(const Piece& p) {
        return p.kind != Kind::Define && std::any_of(p.ids.begin(), p.ids.end(), [](int id) {
                   const std::string& text = textOf(id);
                   if (text[0] != '"' && text[0] != '\'' && text.rfind("R\"", 0) != 0) return false;
                   return std::any_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) > 127; }) || text.find("\\u") != std::string::npos || text.find("\\U") != std::string::npos;
               });
    }

    // #pragma omp declare simd   says something about the function after it, and   #pragma weak f   about the one with this name.
    void findNeighbours() {
        const auto starts = [](const std::string& text, std::initializer_list<const char*> list) { return std::any_of(list.begin(), list.end(), [&](const char* word) { return text.rfind(word, 0) == 0; }); };
        std::map<std::string, std::string> next;  // kind -> the lines
        std::map<std::string, std::map<std::string, std::string>> named;  // name -> kind -> the lines
        std::string nextCondition;
        for (Piece& p : file_.pieces) {
            if (p.kind == Kind::Directive && p.name.rfind("#pragma ", 0) == 0) {
                const std::string text = p.name.substr(8);
                const size_t end = std::min(text.find_first_of(" (="), text.size()), after = std::min(text.find_first_not_of(' ', end), text.size());
                const std::string word = text.substr(0, end);
                const bool names = oneOf(word, {"weak", "alloc_text", "init", "fini", "INIT", "FINI", "startup", "exit", "redefine_extname", "does_not_return", "interrupt", "INTERRUPT", "INTERRUPT_PRIORITY", "CODE_SECTION",
                                                "DATA_SECTION", "DATA_ALIGN", "LOCATION", "NOINIT", "PERSISTENT", "RETAIN", "WEAK", "FUNCTION_OPTIONS"}) || word.rfind("FUNC_", 0) == 0 || starts(text, {"acc routine(", "acc routine ("});
                const bool follows = starts(text, {"omp declare simd", "omp declare variant"}) || (!names && starts(text, {"acc routine"})) || oneOf(text, {"interrupt", "INTERRUPT", "always_inline", "noprolog", "TRAP_PROC"}) ||
                                     (after < text.size() && text[after] == '=' && oneOf(word, {"optimize", "inline", "location", "type_attribute", "object_attribute", "required", "data_alignment", "vector", "swi_number"}));
                const std::string kind = starts(text, {"omp declare", "acc routine"}) ? text.substr(0, text.find_first_of(" (", text.find(' ') + 1)) : word;
                const std::string about = text.substr(std::min(text.find_first_not_of(' ', kind.size()), text.size()));
                if (follows) {
                    std::string& lines = next[kind];
                    lines += (lines.empty() ? "" : ", ") + about;
                    nextCondition = p.condition;
                } else if (names) {
                    // A list can be split like the code: alloc_text(PAGE, f, g)   says   PAGE   about each of them.
                    const bool list = oneOf(word, {"alloc_text", "init", "fini", "INIT", "FINI"});
                    const std::string said = !list ? about : word == "alloc_text" ? withoutBrackets(about.substr(0, about.find(','))) : std::string();
                    std::string name;
                    for (const char c : about + " ") {
                        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
                            name += c;
                        } else if (!name.empty()) {
                            std::string& lines = named[std::exchange(name, "")][kind];
                            lines += (lines.empty() ? "" : ", ") + said;
                        }
                    }
                }
                continue;
            }
            if (preprocessorLine(p)) continue;
            if (p.kind == Kind::Function || p.kind == Kind::Declaration || p.kind == Kind::Variable)
                for (const auto& [kind, lines] : next) p.settings[kind] = lines + (nextCondition == p.condition ? "" : " under '" + nextCondition + "'");
            next.clear();
        }
        if (named.empty()) return;
        for (Piece& p : file_.pieces) {
            if (p.inClass() || (p.kind != Kind::Function && p.kind != Kind::Declaration && p.kind != Kind::Variable)) continue;
            const auto lines = named.find(p.name.substr(p.name.rfind(':') + 1));
            if (lines == named.end()) continue;
            for (const auto& [kind, line] : lines->second)
                if (p.kind != Kind::Declaration || oneOf(kind, {"weak", "WEAK", "acc routine"})) p.settings[kind] = line;  // the others ask for the code
        }
    }

    // The same for pragmas that change the code of functions, or who can see a name.
    void findSettings() {
        const auto rest = [](const Piece& p, const char* start) -> std::optional<std::string> {
            if (p.kind != Kind::Directive || p.name.rfind(start, 0) != 0) return std::nullopt;
            return withoutBrackets(p.name.substr(std::string(start).size()));
        };
        // Lines that are common to all states of GCC.
        const auto options = [&](const Piece& p) -> std::optional<std::string> {
            if (p.name == "#pragma GCC push_options") return "push";
            if (p.name == "#pragma GCC pop_options") return "pop";
            if (p.name == "#pragma GCC reset_options") return "";
            return std::nullopt;
        };
        // on and DEFAULT are what holds without such a line.
        const auto unless = [](const std::optional<std::string>& value, const char* usual) { return value == usual ? std::optional(std::string()) : value; };
        const auto has = [](const Ids& ids, const char* word) { return std::find(ids.begin(), ids.end(), intern(word)) != ids.end(); };
        // A segment for data is for variables with a value, for bss, for constants, or for the code. Variables inside functions count too.
        const auto stored = [&](const Piece& p, const std::string& kind) {
            if (p.kind == Kind::Function) return kind == "code" || has(p.head.rest, "static");
            if (kind == "code" || p.kind != Kind::Variable || p.inClass()) return false;
            const bool value = has(p.ids, "=") || has(p.ids, "{") || has(p.ids, "(");
            if (has(p.ids, "extern") && !value) return false;
            return kind == "data" ? value : kind == "const" ? has(p.ids, "const") || has(p.ids, "constexpr") : true;
        };
        std::function<bool(const Piece&)> about;  // the pieces that the pragma says something about, when they are not simply all functions
        const auto follow = [&](const std::string& name, auto askOf, bool addsUp = false) {
            followPragma(name, askOf, [&](Piece& p, const std::string& now) {
                if (about) {
                    if (!now.empty() && about(p)) p.settings[name] = now;
                    return;
                }
                const bool code = p.kind == Kind::Function;
                const bool seen = !p.scopes.empty() && p.inClass() ? false : code || p.kind == Kind::Variable || p.kind == Kind::Class || p.kind == Kind::Declaration;
                const bool any = name.rfind("clang attribute", 0) == 0;  // apply_to can name everything
                if (!now.empty() && (any || (name == "GCC visibility" || name == "omp declare target" ? seen : code))) p.settings[name] = now;
            }, addsUp);
        };
        if (file_.entered.all.empty() && std::none_of(file_.pieces.begin(), file_.pieces.end(), [](const Piece& p) { return !p.pragmas.empty() || !p.leaves.empty() || (p.kind == Kind::Directive && p.name.rfind("#pragma ", 0) == 0); })) return;
        follow("GCC visibility", [&](const Piece& p) -> std::optional<std::string> {
            const auto ask = rest(p, "#pragma GCC visibility");
            return ask && ask->rfind("push", 0) == 0 ? "push," + ask->substr(4) : ask;
        });
        follow("GCC optimize", [&](const Piece& p) { return options(p) ? options(p) : rest(p, "#pragma GCC optimize"); }, true);
        follow("GCC target", [&](const Piece& p) { return options(p) ? options(p) : rest(p, "#pragma GCC target"); }, true);
        // #pragma clang attribute push(...)   or   NAME.push(...)   which only NAME.pop ends
        const std::string attribute = "clang attribute";
        const auto owner = [&](const Piece& p) -> std::optional<std::string> {
            if (p.kind != Kind::Directive || p.name.rfind("#pragma " + attribute, 0) != 0) return std::nullopt;
            const std::string ask = p.name.substr(8 + attribute.size());
            const size_t end = ask.find_first_of(".(");
            return end != std::string::npos && ask[end] == '.' ? ask.substr(0, end + 1) : std::string();
        };
        std::set<std::string> owners;
        for (const Piece& p : file_.pieces)
            if (const auto name = owner(p)) owners.insert(*name);
        for (const Piece& p : file_.pieces)
            for (const auto& [name, left] : p.leaves)
                if (name.rfind(attribute, 0) == 0) owners.insert(name.substr(attribute.size()));
        for (const auto& [name, state] : file_.entered.all)
            if (name.rfind(attribute, 0) == 0) owners.insert(name.substr(attribute.size()));
        for (const std::string& name : owners) {
            follow(attribute + name, [&](const Piece& p) -> std::optional<std::string> {
                if (owner(p) != name) return std::nullopt;
                const auto ask = rest(p, ("#pragma " + attribute + name).c_str());
                return ask && ask->rfind("push", 0) == 0 && ask->size() > 4 ? "push," + ask->substr(4) : ask;
            }, true);
        }
        follow("clang optimize", [&](const Piece& p) { return unless(rest(p, "#pragma clang optimize"), "on"); });
        follow("optimize", [&](const Piece& p) -> std::optional<std::string> {
            const auto ask = rest(p, "#pragma optimize");
            if (ask && ask->rfind('=', 0) == 0) return std::nullopt;
            return ask && ask->ends_with(",on") ? std::string() : ask;
        });
        findNeighbours();
        // Managed code and the rest in C++/CLI.
        follow("managed", [&](const Piece& p) -> std::optional<std::string> {
            if (p.name == "#pragma unmanaged") return "off";
            auto ask = rest(p, "#pragma managed");
            if (ask && ask->ends_with("on")) ask->resize(ask->size() - 2);
            return ask;
        });
        follow("fenv_access", [&](const Piece& p) { return unless(rest(p, "#pragma fenv_access"), "off"); });
        follow("fp_contract", [&](const Piece& p) { return unless(rest(p, "#pragma fp_contract"), "on"); });
        follow("omp declare target", [&](const Piece& p) -> std::optional<std::string> {
            if (p.name.rfind("#pragma omp end declare target", 0) == 0) return "pop";
            const bool begin = p.name.rfind("#pragma omp begin declare target", 0) == 0;
            if (!begin && p.name != "#pragma omp declare target") return std::nullopt;
            return "push," + (begin && p.name.size() > 33 ? p.name.substr(33) : std::string("on"));
        });
        follow("STDC FP_CONTRACT", [&](const Piece& p) { return unless(rest(p, "#pragma STDC FP_CONTRACT"), "DEFAULT"); });
        follow("STDC FENV_ACCESS", [&](const Piece& p) { return unless(rest(p, "#pragma STDC FENV_ACCESS"), "DEFAULT"); });
        follow("float_control", [&](const Piece& p) -> std::optional<std::string> {
            auto ask = rest(p, "#pragma float_control");
            if (!ask || *ask == "push" || *ask == "pop") return ask;
            const bool push = ask->ends_with(",push");
            if (push) ask->resize(ask->size() - 5);
            std::replace(ask->begin(), ask->end(), ',', ' ');
            return push ? "push," + *ask : *ask;
        });
        // #pragma runtime_checks("s", off)   for one of the letters s, c and u, or "" for all three
        const auto checks = file_.entered.all.find("runtime_checks");
        std::string checksOff = checks == file_.entered.all.end() ? std::string() : checks->second.substr(0, checks->second.find(' '));
        follow("runtime_checks", [&](const Piece& p) -> std::optional<std::string> {
            const auto ask = rest(p, "#pragma runtime_checks");
            if (!ask) return std::nullopt;
            const std::string which = ask->rfind("\"\"", 0) == 0 ? "csu" : ask->substr(0, ask->find(','));
            std::string off;
            for (const char c : std::string("csu"))
                if (which.find(c) != std::string::npos ? ask->ends_with(",off") : checksOff.find(c) != std::string::npos) off += c;
            checksOff = off;
            return off.empty() ? off : off + " off";
        });
        // #pragma clang fp contract(fast) reassociate(on)   each option holds until a line names it again
        std::map<std::string, std::string> fpOptions;
        follow("clang fp", [&](const Piece& p) -> std::optional<std::string> {
            const std::string start = "#pragma clang fp";
            if (p.kind != Kind::Directive || p.name.rfind(start, 0) != 0) return std::nullopt;
            std::string word, name;
            for (const char c : p.name.substr(start.size())) {
                if (c == ' ') continue;
                if (c == '(') name = std::exchange(word, "");
                else if (c == ')') fpOptions[name] = std::exchange(word, "");
                else word += c;
            }
            std::string all;
            for (const auto& [option, value] : fpOptions) all += (all.empty() ? "" : " ") + option + "(" + value + ")";
            return all;
        });
        // #pragma data_seg(push, NAME, ".shared", "CLASS")   and   #pragma clang section bss=".x" data=".y"
        const auto quoted = [](const std::string& text, size_t from) {
            const size_t open = text.find('"', from), close = open == std::string::npos ? open : text.find('"', open + 1);
            return close == std::string::npos ? std::string() : text.substr(open, close - open + 1);
        };
        for (const std::string segment : {"data", "bss", "const", "code"}) {
            about = [&](const Piece& p) { return stored(p, segment); };
            follow(segment + "_seg", [&](const Piece& p) -> std::optional<std::string> {
                const auto ask = rest(p, ("#pragma " + segment + "_seg").c_str());
                if (!ask) return std::nullopt;
                const std::string name = quoted(*ask, 0), value = name == "\"\"" ? std::string() : name;
                if (ask->rfind("pop", 0) == 0) return "pop";
                return ask->rfind("push", 0) == 0 ? "push" + (name.empty() ? std::string() : "," + value) : value;
            });
        }
        const std::pair<const char*, const char*> sections[] = {{"data", "data"}, {"bss", "bss"}, {"rodata", "const"}, {"text", "code"}};
        for (const auto& [word, kind] : sections) {
            about = [&, stores = kind](const Piece& p) { return stored(p, stores); };
            follow(std::string("clang section ") + word, [&, start = std::string(" ") + word + "="](const Piece& p) -> std::optional<std::string> {
                if (p.kind != Kind::Directive || p.name.rfind("#pragma clang section", 0) != 0) return std::nullopt;
                std::string plain;  // without spaces around =
                for (const char c : p.name) {
                    if (c == '=' || (c == ' ' && !plain.empty() && plain.back() == '='))
                        while (!plain.empty() && plain.back() == ' ') plain.pop_back();
                    if (c != ' ' || plain.empty() || plain.back() != '=') plain += c;
                }
                const size_t at = plain.find(start);
                if (at == std::string::npos) return std::nullopt;
                const std::string name = quoted(plain, at);
                return name == "\"\"" ? std::string() : name;
            });
        }
        about = madeAtStart;
        follow("init_seg", [&](const Piece& p) { return rest(p, "#pragma init_seg"); });
        about = foreignText;
        follow("execution_character_set", [&](const Piece& p) { return rest(p, "#pragma execution_character_set"); });
        // #pragma options align=packed   of Apple. Each line can be taken back with align=reset.
        about = hasLayout;
        follow("options align", [&](const Piece& p) -> std::optional<std::string> {
            auto ask = rest(p, "#pragma options align");
            if (!ask) return std::nullopt;
            std::erase(*ask, '=');
            return *ask == "reset" ? "pop" : "push," + *ask;
        });
    }

    static std::string withoutBrackets(const std::string& s) {
        std::string out;
        for (const char c : s)
            if (c != ' ' && c != '(' && c != ')') out += c;
        return out;
    }

    static constexpr std::array<const char*, 4> kFrames = {"_BEGIN_", "_END_", "_PUSH_", "_POP_"};

    static bool preprocessorLine(const Piece& p) { return p.kind == Kind::Directive || p.kind == Kind::Include || p.kind == Kind::Define; }

    static constexpr size_t kNoGuard = static_cast<size_t>(-1);

    SourceFile& file_;
    std::vector<Token> t_;
    bool emptyElse_;
    const PragmaMacros& macros_;
    const LeavingIncludes& includes_;
    bool lookedForPragmas_ = false;
    std::string pragmaLines_;  // of the file, and its #include lines
    std::set<std::string> leftNames_;  // pragmas that its headers leave open
    std::map<std::string, int> weight_;
    size_t i_ = 0;
    size_t guardIf_ = kNoGuard;
    std::set<size_t> innerGuards_;  // #ifndef lines of guards around a part of the file
    std::set<size_t> checks_;  // #if and #else lines whose other branch only has an #error
    std::vector<Open> open_;
    const size_t outside_;  // the first ones of open_ stand around the #include line of this file
    std::vector<Condition> conditions_;
    std::string listed_;  // the macro of the line before, when this may be the next one of its list
    std::vector<char> brackets_;
    std::vector<Token> current_;
    std::string condition_;
    bool isClass_ = false;
    std::string className_;
    std::string tailOf_;
};

std::string joinScopes(const std::vector<Scope>& scopes, Scope::What what) {
    std::string all;
    for (const Scope& scope : scopes) {
        if (scope.what != what || (what == Scope::What::Namespace && scope.name == "{unnamed}")) continue;
        if (!all.empty()) all += "::";
        all += scope.name;
    }
    return all;
}

}  // namespace

const char* kindName(Kind kind) {
    switch (kind) {
        case Kind::Function: return "function";
        case Kind::Declaration: return "declaration";
        case Kind::Variable: return "variable";
        case Kind::Class: return "class";
        case Kind::ForwardClass: return "class declaration";
        case Kind::Enum: return "enum";
        case Kind::Using: return "using";
        case Kind::Include: return "include";
        case Kind::Define: return "macro";
        case Kind::Directive: return "directive";
        case Kind::MacroLine: return "macro line";
        case Kind::Other: break;
    }
    return "code";
}

std::string Piece::spaces() const { return joinScopes(scopes, Scope::What::Namespace); }
bool Piece::unnamedSpace() const {
    return std::any_of(scopes.begin(), scopes.end(), [](const Scope& s) { return s.what == Scope::What::Namespace && s.name == "{unnamed}"; });
}
std::string Piece::classes() const { return joinScopes(scopes, Scope::What::Class); }
bool Piece::inClass() const { return !scopes.empty() && scopes.back().what == Scope::What::Class; }
std::string Piece::access() const {
    // public: and private: mean nothing to a friend or a static_assert
    if (!inClass() || ids.empty() || textOf(ids[0]) == "friend" || textOf(ids[0]) == "static_assert") return {};
    return scopes.back().access;
}

size_t SourceFile::startOf(int line) const { return line < 1 || static_cast<size_t>(line) > lines.size() ? std::string::npos : lines[static_cast<size_t>(line) - 1]; }

std::string SourceFile::lineText(int line) const {
    const size_t from = startOf(line);
    if (from == std::string::npos) return {};
    size_t end = text.find('\n', from);
    if (end == std::string::npos) end = text.size();
    std::string s = text.substr(from, end - from);
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    const size_t first = s.find_first_not_of(" \t");
    return first == std::string::npos ? std::string() : s.substr(first);
}

bool isMainFile(const std::string& path) {
    const size_t dot = path.rfind('.');
    const std::string ext = dot == std::string::npos ? std::string() : path.substr(dot);
    return oneOf(ext, {".c", ".cc", ".cpp", ".cxx", ".c++", ".cppm", ".ixx", ".cu", ".m", ".mm", ".ino"});
}

namespace {

// "a" "b"   is   "ab".  Only for strings without a prefix, and not when the first one ends in \x1 or \1, which could go on.
void joinStrings(std::vector<Token>& tokens) {
    const auto plain = [](const std::string& s) { return s.size() > 1 && s[0] == '"' && s.back() == '"'; };
    const auto open = [](const std::string& s) {
        size_t i = s.size() - 1;
        while (i > 1 && std::isxdigit(static_cast<unsigned char>(s[i - 1]))) --i;
        if (i > 1 && s[i - 1] == 'x') --i;
        return i > 1 && i < s.size() - 1 && s[i - 1] == '\\';
    };
    size_t kept = 0;
    for (size_t i = 0; i < tokens.size(); ++i) {
        const std::string& s = tokens[i].text();
        if (kept > 0 && plain(s) && plain(tokens[kept - 1].text()) && !open(tokens[kept - 1].text())) {
            const std::string& before = tokens[kept - 1].text();
            tokens[kept - 1].id = intern(before.substr(0, before.size() - 1) + s.substr(1));
            continue;
        }
        tokens[kept++] = tokens[i];
    }
    tokens.resize(kept);
}

}  // namespace

SourceFile readSource(std::string path, std::string text, const PragmaMacros& macros, const LeavingIncludes& includes, Entered entered, const std::vector<Scope>& inside) {
    SourceFile file;
    if (!macros.empty() || !includes.empty()) file.readWith = std::make_shared<const std::pair<PragmaMacros, LeavingIncludes>>(macros, includes);
    file.entered = std::move(entered);
    file.path = std::move(path);
    file.text = std::move(text);
    file.lines.push_back(0);
    for (size_t at = file.text.find('\n'); at != std::string::npos; at = file.text.find('\n', at + 1)) file.lines.push_back(at + 1);
    LexResult lexed = lex(file.text);
    file.comments = std::move(lexed.comments);
    file.error = lexed.error;
    file.errorLine = lexed.errorLine;
    joinStrings(lexed.tokens);
    file.allTokens.reserve(lexed.tokens.size());
    for (const Token& token : lexed.tokens) file.allTokens.push_back(token.id);
    if (!file.error.empty()) return file;
    file.whole = true;
    Splitter(file, lexed.tokens, false, macros, includes, inside).run();
    if (file.error.empty()) return file;
    // #ifdef A  switch (x) {  #else  ...  #endif  ...  #ifdef A  }  #endif
    SourceFile again = file;
    again.pieces.clear();
    again.innerGuards.clear();
    again.lastAccess.clear();
    again.error.clear();
    again.errorLine = 0;
    Splitter(again, std::move(lexed.tokens), true, macros, includes, inside).run();
    if (again.error.empty()) return again;
    return file;
}

SourceFile readAgain(const SourceFile& file, const std::vector<Scope>& inside) {
    return file.readWith ? readSource(file.path, file.text, file.readWith->first, file.readWith->second, file.entered, inside) : readSource(file.path, file.text, {}, {}, file.entered, inside);
}

bool maybePragma(const std::string& word) {
    if (word.size() < 4 || !isWord(word) || word.find('_') == std::string::npos) return false;
    std::string low;
    for (const char c : word) low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const auto has = [&](const char* part) { return low.find(part) != std::string::npos; };
    if (!has("pragma") && !has("pack") && !isShouting(word)) return false;
    const auto parts = {"pack", "push", "pop", "begin", "end", "start", "stop", "pragma", "restore", "optimi", "region", "contract", "precise", "visib", "fastmath", "checks", "_on", "_off"};
    return std::any_of(parts.begin(), parts.end(), has);
}

void maybePragmas(const SourceFile& file, std::set<std::string>& words) {
    const auto look = [&](const std::string& word) {
        if (maybePragma(word)) words.insert(word);
    };
    for (const Piece& p : file.pieces) {
        if (p.kind == Kind::Directive || p.kind == Kind::Define || p.kind == Kind::Include || p.ids.empty()) continue;
        look(textOf(p.ids[0]));
        look(textOf(p.ids.back()));
        if (p.ids.size() > 1) look(textOf(p.ids[p.ids.size() - 2]));  // } PACK_END;
    }
}

void readPragmaMacros(const std::string& text, const std::set<std::string>& words, PragmaMacros& macros) {
    for (const Token& token : lex(text).tokens) {
        const std::string& line = token.text();
        if (line.rfind("#define ", 0) != 0) continue;
        const size_t end = line.find(' ', 8);
        const std::string name = line.substr(8, end == std::string::npos ? end : end - 8);
        if (end == std::string::npos || !words.count(name) || macros.count(name)) continue;
        const LexResult body = lex(line.substr(end + 1));
        std::vector<std::string> pragmas;
        Ids ids;
        int depth = 0;
        for (const Token& part : body.tokens) {
            ids.push_back(part.id);
            if (opens(part.text())) ++depth;
            if (!closes(part.text()) || --depth > 0) continue;
            pragmas.push_back(pragmaIn(ids));
            ids.clear();
        }
        if (body.error.empty() && ids.empty() && !pragmas.empty() && std::none_of(pragmas.begin(), pragmas.end(), [](const std::string& pragma) { return pragma.empty(); })) macros[name] = std::move(pragmas);
    }
}

namespace {

std::vector<std::string> includeLinesOf(const std::set<int>& ids) {
    std::vector<std::string> lines;
    for (const int id : ids)
        if (textOf(id).rfind("#include ", 0) == 0 || textOf(id).rfind("#import ", 0) == 0) lines.push_back(textOf(id));
    return lines;
}

}  // namespace

std::vector<std::string> includeLines(const SourceFile& file) { return includeLinesOf({file.allTokens.begin(), file.allTokens.end()}); }

std::vector<std::string> includeLines(const std::string& text) {
    std::set<int> ids;
    for (const Token& token : lex(text).tokens) ids.insert(token.id);
    return includeLinesOf(ids);
}

std::string join(const Ids& ids) {
    std::string out;
    for (size_t i = 0; i < ids.size(); ++i) {
        const std::string& s = textOf(ids[i]);
        const std::string& p = i ? textOf(ids[i - 1]) : kNone;
        if (i && p == "operator" && !isWord(s)) {
            out += s;
            continue;
        }
        const bool words = i && (isWord(p) || p.back() == '"' || (p[0] >= '0' && p[0] <= '9')) && (isWord(s) || (s[0] >= '0' && s[0] <= '9') || s[0] == '"');
        const bool spaced = i && (words || p == "," || (p == ">>" && isWord(s)) || oneOf(s, {"=", "{", "}", "&&", "||", "==", "!=", "?", "+", "-", "<<", ":"}) ||
                                  oneOf(p, {"=", "{", "}", "&&", "||", "==", "!=", ";", "?", "+", "<<", ":", ">"}) || (p == ")" && isWord(s)));
        if (spaced && s != ";" && s != ")" && s != "," && s != "::" && !(p == ">" && (s == "(" || s == ">")) && p != "::" ) out += ' ';
        out += s;
    }
    return out;
}

}  // namespace rsmo
