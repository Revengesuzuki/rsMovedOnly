// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "compare.h"

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "align.h"
#include "stdheaders.h"

namespace rsmo {

namespace {

struct Ref {
    const SourceFile* file = nullptr;
    const Piece* piece = nullptr;
    int partner = -1;
};

struct Side {
    std::vector<Ref> refs;
    std::map<const Piece*, int> index;
};

using Key = std::string;

void append(Key& key, const Ids& ids) {
    for (int id : ids) key.append(reinterpret_cast<const char*>(&id), sizeof id);
    key += '\n';
}

Key tokenKey(const Piece& p) {
    Key key(1, static_cast<char>('a' + static_cast<int>(p.kind)));
    append(key, p.ids);
    return key;
}

// extern "C" around the piece. It means nothing for macros, members and types that are no function types.
std::string languages(const Piece& p) {
    std::string all;
    if (p.inClass() || p.kind == Kind::Enum || p.kind == Kind::Class || p.kind == Kind::ForwardClass || p.kind == Kind::Define || p.kind == Kind::Directive) return all;
    if (p.kind == Kind::Using && std::none_of(p.ids.begin(), p.ids.end(), [](int id) { return textOf(id) == "("; })) return all;  // but a function type has a language
    for (const Scope& scope : p.scopes)
        if (scope.what == Scope::What::Language) all += scope.name + " ";
    return all;
}

Place placeOf(const Ref& ref) { return {ref.piece->file, ref.piece->line}; }

// REGISTER(foo);
bool callsMacro(const Piece& p) { return p.kind == Kind::Declaration && !p.inClass() && p.head.ok && p.head.type.empty() && p.head.qualifier.empty() && isShouting(textOf(p.ids[0])); }

std::string label(const Piece& p) {
    std::string name = p.name;
    const std::string outer = p.classes();
    if (outer.rfind('@', 0) == 0 && p.kind != Kind::Directive && p.kind != Kind::Using) name += " of " + outer;
    else if (!outer.empty() && p.kind != Kind::Directive && p.kind != Kind::Using) name = outer + "::" + name;
    if (p.kind == Kind::Using || p.kind == Kind::Directive || p.kind == Kind::Include) return "'" + p.name + "'";
    return std::string(kindName(callsMacro(p) ? Kind::MacroLine : p.kind)) + " " + name;
}

std::string shorten(std::string s, size_t limit = 160) {
    if (s.size() > limit) s = s.substr(0, limit) + " ...";
    return s;
}

// ---- token differences ----------------------------------------------------

Edit editAt(const Ref& a, const Ref& b, const Run& r) {
    const auto& ot = a.piece->tokens;
    const auto& nt = b.piece->tokens;
    const size_t oi = std::min(r.a0, ot.size() - 1);
    const size_t ni = std::min(r.b0, nt.size() - 1);
    const auto code = [](const Ids& ids, size_t from, size_t to) {
        return shorten(join(Ids(ids.begin() + static_cast<std::ptrdiff_t>(from), ids.begin() + static_cast<std::ptrdiff_t>(to))));
    };
    Edit e;
    e.oldAt = {a.piece->file, ot[oi].line};
    e.newAt = {b.piece->file, nt[ni].line};
    e.oldLine = shorten(a.file->lineText(ot[oi].line));
    e.newLine = shorten(b.file->lineText(nt[ni].line));
    e.oldCode = code(a.piece->ids, r.a0, r.a1);
    e.newCode = code(b.piece->ids, r.b0, r.b1);
    return e;
}

// A preprocessor line is one token. These are the words in it, and the line of each one.
struct Words {
    Ids ids;
    std::vector<int> lines;
};

Words wordsOf(const SourceFile& file, const Token& directive) {
    Words words;
    const size_t start = std::min(file.startOf(directive.line), file.text.size());
    const size_t from = file.text.find_first_not_of(" \t", start);
    if (from != std::string::npos && file.text[from] == '#') {
        const LexResult read = lexDirective(std::string_view(file.text).substr(from));
        for (const Token& token : read.tokens) {
            words.ids.push_back(token.id);
            words.lines.push_back(directive.line + token.line - 1);
        }
        if (read.error.empty()) return words;
    }
    // #error don't   has no words in the sense of C
    words = {};
    const std::string& text = directive.text();
    for (size_t i = 0; i < text.size();) {
        const size_t end = std::min(text.find(' ', i), text.size());
        if (end > i) words.ids.push_back(intern(std::string_view(text).substr(i, end - i)));
        i = end + 1;
    }
    words.lines.assign(words.ids.size(), directive.line);
    return words;
}

// The words that differ between two preprocessor lines, or nothing when only the space in "F(x)" and "F (x)" does.
std::vector<Edit> editsInside(const Ref& a, const Token& x, const Ref& b, const Token& y) {
    const Words was = wordsOf(*a.file, x), now = wordsOf(*b.file, y);
    const auto side = [](const Ref& ref, const Words& words, size_t from, size_t to, Place& at, std::string& line, std::string& code) {
        const auto text = [&](size_t start, size_t end) { return shorten(join(Ids(words.ids.begin() + static_cast<std::ptrdiff_t>(start), words.ids.begin() + static_cast<std::ptrdiff_t>(end)))); };
        at = {ref.piece->file, words.lines[std::min(from, words.lines.size() - 1)]};
        code = text(from, to);
        line = ref.file->lineText(at.line);
        if (line.size() <= 160) return;
        const size_t start = from - std::min<size_t>(from, 12);  // a list of settings on one line: the words around the spot
        line = (start > 0 ? "... " : "") + text(start, std::min(from + 12, words.ids.size())) + " ...";
    };
    std::vector<Edit> edits;
    for (const Run& r : tidy(differences(was.ids, now.ids))) {
        Edit e;
        side(a, was, r.a0, r.a1, e.oldAt, e.oldLine, e.oldCode);
        side(b, now, r.b0, r.b1, e.newAt, e.newLine, e.newCode);
        edits.push_back(std::move(e));
    }
    return edits;
}

std::vector<Edit> editsBetween(const Ref& a, const Ref& b) {
    std::vector<Edit> edits;
    for (const Run& r : tidy(differences(a.piece->ids, b.piece->ids))) {
        const bool single = r.a1 == r.a0 + 1 && r.b1 == r.b0 + 1 && isDirective(textOf(a.piece->ids[r.a0])) && isDirective(textOf(b.piece->ids[r.b0]));
        std::vector<Edit> inside = single ? editsInside(a, a.piece->tokens[r.a0], b, b.piece->tokens[r.b0]) : std::vector<Edit>();
        if (inside.empty()) edits.push_back(editAt(a, b, r));
        else edits.insert(edits.end(), std::make_move_iterator(inside.begin()), std::make_move_iterator(inside.end()));
    }
    return edits;
}

double similarity(const Ids& a, const Ids& b) {
    std::unordered_map<int, int> count;
    for (int id : a) ++count[id];
    int common = 0;
    for (int id : b)
        if (auto it = count.find(id); it != count.end() && it->second > 0) --it->second, ++common;
    return 2.0 * common / static_cast<double>(a.size() + b.size());
}

// ---- functions and their declarations -------------------------------------

bool isFunction(const Piece& p) { return p.head.ok && (p.kind == Kind::Function || p.kind == Kind::Declaration); }

std::string lastClass(const Piece& p) {
    if (!p.head.qualifier.empty()) {
        const std::string q = join(p.head.qualifier);
        const size_t at = q.rfind("::");
        return at == std::string::npos ? q : q.substr(at + 2);
    }
    return p.inClass() ? p.scopes.back().name : std::string();
}

std::string fullPath(const Piece& p) {
    std::string path = p.spaces();
    auto add = [&](const std::string& part) {
        if (part.empty()) return;
        if (!path.empty()) path += "::";
        path += part;
    };
    add(p.classes());
    if (p.head.ok) add(join(p.head.qualifier));
    return path;
}

// The return type, without the class name an out-of-class definition has to spell out.
Ids bareType(const Piece& p) {
    const std::string cls = lastClass(p);
    if (cls.empty()) return p.head.type;
    Ids out;
    const Ids& t = p.head.type;
    for (size_t i = 0; i < t.size(); ++i) {
        if (i + 1 < t.size() && textOf(t[i]) == cls && textOf(t[i + 1]) == "::") {
            ++i;
            continue;
        }
        out.push_back(t[i]);
    }
    return out;
}

// How deep in < > the next token stands. A > in brackets is an operator.
void countAngles(const std::string& s, int& depth, int& brackets) {
    if (s == "(" || s == "[" || s == "{") ++brackets;
    else if (s == ")" || s == "]" || s == "}") --brackets;
    else if (brackets > 0) return;
    else if (s == "<") ++depth;
    else if (s == ">") --depth;
    else if (s == ">>") depth -= 2;
}

// The end of  <...>  that starts here.
size_t anglesEnd(const Ids& ids, size_t i) {
    for (int depth = 0, brackets = 0; i < ids.size(); ++i) {
        countAngles(textOf(ids[i]), depth, brackets);
        if (depth <= 0) return i + 1;
    }
    return ids.size();
}

// template <class T, int N = 3>   as a definition outside of the class writes it, and the arguments  T, N
struct TemplateLine {
    Ids text, arguments;
};

TemplateLine templateLine(const Ids& ids) {
    TemplateLine line;
    const int comma = intern(",");
    int depth = 0, brackets = 0, name = -1;
    bool pack = false, skips = false;
    size_t i = 0;
    for (; i < ids.size(); ++i) {
        const std::string& s = textOf(ids[i]);
        const int before = depth;
        countAngles(s, depth, brackets);
        const bool ends = before > 0 && depth <= 0, here = depth == 1 && brackets == 0;
        if (ends && s == ">>" && !skips) line.text.push_back(intern(">"));  // the end of the last parameter, and of the line
        if (ends || (here && s == ",")) {
            if (name != -1) {
                if (!line.arguments.empty()) line.arguments.push_back(comma);
                line.arguments.push_back(name);
                if (pack) line.arguments.push_back(intern("..."));
            }
            name = -1;
            pack = skips = false;
        } else if (here && s == "=") {
            skips = true;
        } else if (here && !skips) {
            if (isWord(s)) name = ids[i];
            else if (s == "...") pack = true;
        }
        if (!skips) line.text.push_back(s == "class" ? intern("typename") : ends ? intern(">") : ids[i]);
        if (ends) break;
    }
    for (++i; i < ids.size(); ++i) line.text.push_back(ids[i]);  // requires ...
    return line;
}

// template <class T> template <class U>   is two lines
std::vector<Ids> templateLines(const Ids& ids) {
    std::vector<Ids> lines;
    for (size_t i = 0; i < ids.size();) {
        if (textOf(ids[i]) == "template" && i + 1 < ids.size() && textOf(ids[i + 1]) == "<") {
            const size_t end = anglesEnd(ids, i + 1);
            lines.emplace_back(ids.begin() + static_cast<std::ptrdiff_t>(i), ids.begin() + static_cast<std::ptrdiff_t>(end));
            i = end;
        } else if (lines.empty()) {
            return {};
        } else {
            lines.back().push_back(ids[i++]);
        }
    }
    return lines;
}

// A::B<T>::C   is  A, B<T>, C
std::vector<Ids> pathParts(const Ids& ids) {
    std::vector<Ids> parts(1);
    for (size_t i = 0; i < ids.size();) {
        const std::string& s = textOf(ids[i]);
        const size_t end = s == "<" ? anglesEnd(ids, i) : i + 1;
        if (s == "::") parts.emplace_back();
        else parts.back().insert(parts.back().end(), ids.begin() + static_cast<std::ptrdiff_t>(i), ids.begin() + static_cast<std::ptrdiff_t>(end));
        i = end;
    }
    return parts;
}

// What a function is, apart from linkage words, extras and the body. The second piece is the one whose head counts.
Key functionKey(const Piece& p, const Piece& spelled, const std::string& path) {
    Key key = path + "\n";
    append(key, spelled.head.templ);
    append(key, bareType(spelled));
    append(key, p.head.name);
    for (const Ids& param : p.head.params) append(key, param);
    key += "|";
    append(key, p.head.trail);
    return key;
}

Key variableKey(const Piece& p) {  // without static, inline, extern
    const auto& ids = p.ids;
    const bool declares = std::find(ids.begin(), ids.end(), intern("extern")) != ids.end() && std::find(ids.begin(), ids.end(), intern("=")) == ids.end();
    Key key = p.spaces() + "\n" + p.classes() + (declares ? "\nextern\n" : "\n");
    Ids kept;
    for (int id : ids) {
        const std::string& s = textOf(id);
        if (kept.empty() && (s == "static" || s == "inline" || s == "extern")) continue;
        kept.push_back(id);
    }
    append(key, kept);
    return key;
}

// const int x   from   extern const int x;   and from   const int x = 5;
Key variableDeclKey(const Piece& p) {
    Key key = p.spaces() + "\n" + p.classes() + "\n";
    Ids ids;
    for (int id : p.ids) {
        const std::string& s = textOf(id);
        if (ids.empty() && (s == "static" || s == "inline" || s == "extern")) continue;
        if (s == "=" || s == ";" || s == "{" || (s == "(" && !ids.empty() && textOf(ids.back()) == p.name)) break;
        ids.push_back(id);
    }
    append(key, ids);
    return key;
}

bool hasWord(const Piece& p, const char* word) { return std::find(p.ids.begin(), p.ids.end(), intern(word)) != p.ids.end(); }

const std::unordered_set<std::string> kBuiltin = {"void", "bool", "char", "short", "int", "long", "float", "double", "signed", "unsigned", "auto", "wchar_t", "char8_t", "char16_t", "char32_t", "size_t"};

// The words a declaration and its definition share between them: defaults, virtual, macros behind the head.
struct Entity {
    std::map<int, std::string> extras;
    std::set<std::string> conditions;
    std::set<std::string> defined;  // the conditions of the definitions alone
    bool inC = false;               // defined in a .c file

    // The function itself stands under the same #if on both sides, so an #if around a declaration changes nothing.
    bool definedLike(const Entity& other) const {
        return std::any_of(defined.begin(), defined.end(), [&](const std::string& c) { return other.defined.count(c) > 0; });
    }
};

using Entities = std::unordered_map<Key, Entity>;

// ---- includes -------------------------------------------------------------

bool pathEndsWith(std::string_view path, std::string_view tail) {
    if (tail.empty() || path.size() < tail.size() || path.compare(path.size() - tail.size(), tail.size(), tail) != 0) return false;
    return path.size() == tail.size() || path[path.size() - tail.size() - 1] == '/';
}

// x.pb.h is written by a tool from x.proto. Nothing for a name that does not say so.
std::string writtenFrom(const std::string& name) {
    static const std::pair<std::string, std::string> kinds[] = {{".grpc.pb.h", ".proto"}, {".pb.h", ".proto"}, {"_generated.h", ".fbs"}, {"_ispc.h", ".ispc"}, {".capnp.h", ".capnp"},
                                                                {".mojom.h", ".mojom"},     {".mojom-forward.h", ".mojom"}, {".mojom-shared.h", ".mojom"}, {".mojom-blink.h", ".mojom"},
                                                                {".mojom-blink-forward.h", ".mojom"}, {".mojom-test-utils.h", ".mojom"}, {".generated.h", ".h"}};
    // qapi/qapi-commands-dump.h is written from qapi/dump.json
    const size_t file = name.rfind('/') + 1;
    for (const char* start : {"qapi-commands-", "qapi-events-", "qapi-types-", "qapi-visit-", "qapi-builtin-types-", "qapi-builtin-visit-"})
        if (name.compare(file, std::char_traits<char>::length(start), start) == 0 && name.ends_with(".h")) {
            const size_t from = file + std::char_traits<char>::length(start);
            return name.substr(0, file) + name.substr(from, name.size() - from - 2) + ".json";
        }
    // Qt writes ui_x.h from x.ui, moc_x.cpp from x.h, and x.moc from x.cpp. Some makefiles say x_moc.cpp.
    const std::string last = name.substr(file);
    if (last.size() > 5 && last.starts_with("ui_") && last.ends_with(".h")) return name.substr(0, file) + last.substr(3, last.size() - 5) + ".ui";
    if (last.size() > 8 && last.starts_with("moc_") && last.ends_with(".cpp")) return name.substr(0, file) + last.substr(4, last.size() - 8) + ".h";
    if (last.size() > 8 && last.ends_with("_moc.cpp")) return name.substr(0, name.size() - 8) + ".h";
    if (last.size() > 4 && last.ends_with(".moc")) return name.substr(0, name.size() - 4) + ".cpp";
    for (const auto& [end, source] : kinds)
        if (name.size() > end.size() && name.ends_with(end)) return name.substr(0, name.size() - end.size()) + source;
    return {};
}

// "$SomeOS: a.c,v 1.5 2020/01/01 12:00:00 me Exp $" becomes "$SomeOS$". CVS and its relatives write the rest at every commit.
std::string withoutVersionId(const std::string& text) {
    static const std::unordered_set<std::string> keywords = {"Id", "Header", "Revision", "Date", "Author", "Source", "State", "Locker", "Name", "RCSfile"};
    std::string out;
    size_t done = 0;
    for (size_t at = text.find('$'); at != std::string::npos; at = text.find('$', at)) {
        size_t k = at + 1;
        while (k < text.size() && ((text[k] >= 'a' && text[k] <= 'z') || (text[k] >= 'A' && text[k] <= 'Z') || (k > at + 1 && text[k] >= '0' && text[k] <= '9'))) ++k;
        const size_t end = text.find('$', k);
        const std::string value = end == std::string::npos ? std::string() : text.substr(k, end - k);
        if (k == at + 1 || value.rfind(": ", 0) != 0 || value.back() != ' ' || (!keywords.count(text.substr(at + 1, k - at - 1)) && value.find(",v ") == std::string::npos)) {
            ++at;
            continue;
        }
        out += text.substr(done, k - done) + "$";
        done = at = end + 1;
    }
    return out + text.substr(done);
}

// "$Id$" or "$SomeOS$" and nothing else, before CVS has filled it in.
bool bareVersionId(const std::string& text) {
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    return text.size() > 4 && text.starts_with("\"$") && text.ends_with("$\"") && std::all_of(text.begin() + 2, text.end() - 2, letter);
}

bool isHeader(const std::string& path) {
    const size_t dot = path.rfind('.');
    const std::string ext = dot == std::string::npos ? std::string() : path.substr(dot);
    return ext == ".h" || ext == ".hh" || ext == ".hpp" || ext == ".hxx" || ext == ".h++";
}

std::string stem(const std::string& path) {
    const size_t slash = path.rfind('/');
    const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    return name.substr(0, name.find('.'));
}

// ---------------------------------------------------------------------------

class Comparer {
public:
    Comparer(const std::vector<SourceFile>& before, const std::vector<SourceFile>& after, const Repository& repository) : before_(before), after_(after), repository_(repository) {}

    Report run() {
        unreadable();
        collect(before_, old_);
        collect(after_, new_);
        out_.pieces = static_cast<int>(old_.refs.size());

        findDeclared();
        findHomes();
        matchExact();
        matchLanguages();
        matchCategories();
        matchFunctions();
        matchVariables();
        matchVersionIds();
        matchErrorLines();
        matchNestedClasses();
        findRenamed();
        matchInnerIncludes();
        matchMisplaced();
        matchOtherConditions();
        comparePacking();
        compareSettings();
        compareIncluded();
        compareUnchanged();
        namespaceWords();
        staticVariables();
        includesInScopes();
        oldGuards();
        macrosOutOfReach();
        questionsOutOfReach();
        findConditions();
        words_.first = out_.differences.size();
        compareEntities();
        words_.second = out_.differences.size();
        macroNeighbours();
        softLeftovers();
        includesElsewhere();
        findUnread();
        pairLeftovers();
        guards();
        namespaces();
        dataMemberOrder();
        macroStates();
        fileLocalNames();
        meaningsInPlace();
        comments();

        out_.verdict = verdict();
        return std::move(out_);
    }

private:
    const SourceFile* find(const std::vector<SourceFile>& files, const std::string& path) const {
        auto& known = &files == &before_ ? pathsBefore_ : pathsAfter_;
        if (known.empty())
            for (const SourceFile& f : files) known.emplace(f.path, &f);
        const auto it = known.find(path);
        return it == known.end() ? nullptr : it->second;
    }

    static bool sameContent(const SourceFile& a, const SourceFile& b) { return a.whole && b.whole ? a.allTokens == b.allTokens : a.text == b.text; }

    void unreadable() {
        for (const SourceFile& f : before_)
            if (!f.error.empty()) oldUnread_.push_back(&f);
        for (const SourceFile& f : after_)
            if (!f.error.empty()) newUnread_.push_back(&f);
        // The same file under another name, or with other comments, needs no reading.
        for (const bool samePath : {true, false})
            for (size_t i = 0; i < oldUnread_.size();) {
                const SourceFile& was = *oldUnread_[i];
                const auto now = std::find_if(newUnread_.begin(), newUnread_.end(), [&](const SourceFile* f) { return (f->path == was.path) == samePath && sameContent(was, *f); });
                if (now == newUnread_.end()) {
                    ++i;
                    continue;
                }
                if (!samePath) out_.adjusted.push_back({was.path + " is now " + (*now)->path + ". It could not be read, but only comments and spaces in it can differ", {was.path, 1}, {(*now)->path, 1}, {}});
                newUnread_.erase(now);
                oldUnread_.erase(oldUnread_.begin() + static_cast<std::ptrdiff_t>(i));
            }
        for (const SourceFile* f : oldUnread_) out_.unreadable.push_back({f->error, {f->path, f->errorLine}, {}, {}});
        for (const SourceFile* f : newUnread_) out_.unreadable.push_back({f->error, {}, {f->path, f->errorLine}, {}});
    }

    static bool stands(const Ids& code, const std::vector<const SourceFile*>& files) {
        return std::any_of(files.begin(), files.end(), [&](const SourceFile* f) { return std::search(f->allTokens.begin(), f->allTokens.end(), code.begin(), code.end()) != f->allTokens.end(); });
    }

    // A piece that is missing on one side of the readable files, but stands in an unreadable one there.
    void findUnread() {
        for (const bool isNew : {false, true})
            for (Ref& r : (isNew ? new_ : old_).refs) {
                if (r.partner != -1 || !stands(r.piece->ids, isNew ? oldUnread_ : newUnread_)) continue;
                r.partner = kExplained;
                ++out_.unread;
            }
    }

    // Whether the piece at this place has no counterpart, whatever the unreadable files of the other side mean.
    // Only for pieces that need an exact copy: the body of a function, an enum and a macro.
    bool certain(const Place& place, bool isNew) const {
        const auto& others = isNew ? oldUnread_ : newUnread_;
        if (place.line == 0 || std::any_of(others.begin(), others.end(), [](const SourceFile* f) { return !f->whole; })) return false;
        bool any = false;
        for (const Ref& r : (isNew ? new_ : old_).refs) {
            const Piece& p = *r.piece;
            if (p.line != place.line || p.file != place.file) continue;
            any = true;
            if (p.kind != Kind::Function && p.kind != Kind::Enum && p.kind != Kind::Define) return false;
            // The path of an include and a version id may change on the way.
            if (std::any_of(p.ids.begin(), p.ids.end(), [](int id) { return textOf(id).rfind("#include", 0) == 0 || textOf(id).rfind("#import", 0) == 0 || withoutVersionId(textOf(id)) != textOf(id); })) return false;
            Ids code = p.ids;
            if (p.kind == Kind::Function && p.head.ok) code = p.head.rest;  // the head may differ in ways that are accepted
            else if (p.kind == Kind::Function && (textOf(p.ids[0]) == "-" || textOf(p.ids[0]) == "+")) code.erase(code.begin(), std::find(code.begin(), code.end(), intern("{")));
            else if (p.kind == Kind::Function) return false;
            if (stands(code, others) || !stands(code, {r.file})) return false;
        }
        return any;
    }

    Verdict verdict() const {
        if (out_.unreadable.empty()) return out_.differences.empty() ? Verdict::Yes : Verdict::No;
        for (size_t i = 0; i < out_.differences.size(); ++i) {
            if (i >= words_.first && i < words_.second) continue;  // a declaration in an unreadable file may have these words
            if (certain(out_.differences[i].oldAt, false) || certain(out_.differences[i].newAt, true)) return Verdict::No;
        }
        return Verdict::CannotTell;
    }

    static void collect(const std::vector<SourceFile>& files, Side& side) {
        for (const SourceFile& f : files) {
            if (!f.error.empty()) continue;
            for (const Piece& p : f.pieces) {
                side.index[&p] = static_cast<int>(side.refs.size());
                side.refs.push_back({&f, &p, -1});
            }
        }
    }

    template <class KeyOf, class Hit>
    void match(KeyOf keyOf, Hit hit) {
        std::unordered_map<Key, std::vector<int>> waiting;
        for (int j = static_cast<int>(new_.refs.size()); j-- > 0;) {
            if (new_.refs[static_cast<size_t>(j)].partner >= 0) continue;
            const Key key = keyOf(*new_.refs[static_cast<size_t>(j)].piece);
            if (!key.empty()) waiting[key].push_back(j);
        }
        for (size_t i = 0; i < old_.refs.size(); ++i) {
            Ref& a = old_.refs[i];
            if (a.partner >= 0) continue;
            const Key key = keyOf(*a.piece);
            if (key.empty()) continue;
            auto it = waiting.find(key);
            if (it == waiting.end() || it->second.empty()) continue;
            const int j = it->second.back();
            it->second.pop_back();
            a.partner = j;
            new_.refs[static_cast<size_t>(j)].partner = static_cast<int>(i);
            hit(a, new_.refs[static_cast<size_t>(j)]);
        }
    }

    // The namespaces a file opens for all its code, and one of them inside another.
    static std::vector<std::string> openedBy(const SourceFile& f) {
        std::vector<std::string> names;
        for (const Piece& p : f.pieces)
            if (!p.opened.empty() && p.scopes.empty()) names.push_back(p.opened);
        const size_t n = names.size();
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                if (i != j) names.push_back(names[i] + "::" + names[j]);
        return names;
    }

    // ref stands in namespace "is" of a file that opens the rest of "wanted".
    bool opens(const Ref& ref, const std::string& wanted, const std::string& is) const {
        if (!is.empty() || wanted.empty()) return false;
        const auto& names = opened_.at(ref.file);
        return std::find(names.begin(), names.end(), wanted) != names.end();
    }

    // void X::f() in the global namespace is N::X::f when the file says "using namespace N" and N::X::f is known.
    void findHomes() {
        std::unordered_set<std::string> known;
        for (const Side* side : {&old_, &new_})
            for (const Ref& r : side->refs) {
                if (!opened_.count(r.file)) opened_[r.file] = openedBy(*r.file);
                if (isFunction(*r.piece)) known.insert(fullPath(*r.piece) + "\n" + join(r.piece->head.name));
            }
        for (const Side* side : {&old_, &new_})
            for (const Ref& r : side->refs) {
                if (!isFunction(*r.piece) || !r.piece->spaces().empty() || declared_.count(r.piece)) continue;
                const std::string path = fullPath(*r.piece);
                for (const std::string& space : opened_.at(r.file)) {
                    const std::string longer = path.empty() ? space : space + "::" + path;
                    if (known.count(longer + "\n" + join(r.piece->head.name))) homes_[r.piece] = longer;
                }
            }
    }

    // template <class T> typename A<T>::Row A<T>::f() { }   and   Base::State B::f() { }   are written   Row f();   and   State f();   in the class.
    // A compiler has compared the two, so the definition counts like its declaration.
    void findDeclared() {
        for (const Side* side : {&old_, &new_}) {
            std::unordered_map<std::string, std::vector<const Piece*>> classes, declared;
            std::vector<const Ref*> outside;
            for (const Ref& r : side->refs) {
                const Piece& p = *r.piece;
                if (p.kind == Kind::Class) classes[fullPath(p) + (fullPath(p).empty() ? "" : "::") + p.name].push_back(&p);
                else if (p.kind == Kind::Declaration && p.head.ok && p.inClass() && p.head.qualifier.empty() && !p.head.extras.count(intern("friend"))) declared[fullPath(p) + "\n" + join(p.head.name)].push_back(&p);
                else if (p.kind == Kind::Function && p.head.ok && !p.head.qualifier.empty()) outside.push_back(&r);
            }
            if (declared.empty()) continue;
            for (const Ref* r : outside) {
                std::vector<std::string> starts = {r->piece->spaces()};
                if (starts[0].empty())
                    for (const std::string& space : openedBy(*r->file)) starts.push_back(space);
                for (const std::string& start : starts)
                    if (const Piece* d = declaredAs(*r->piece, start, classes, declared)) {
                        declared_[r->piece] = d;
                        homes_[r->piece] = fullPath(*d);
                        break;
                    }
            }
        }
        // When only the declaration on this side has the macro, the definition fits the other side better as it is.
        for (const bool isNew : {false, true}) {
            std::unordered_set<Key> theirs;
            for (const Ref& r : (isNew ? old_ : new_).refs)
                if (r.piece->kind == Kind::Function && r.piece->head.ok) theirs.insert(functionKey(*r.piece));
            for (const Ref& r : (isNew ? new_ : old_).refs) {
                const auto it = declared_.find(r.piece);
                if (it != declared_.end() && it->second->head.type.size() > r.piece->head.type.size() && !theirs.count(functionKey(*r.piece))) declared_.erase(it);
            }
        }
    }

    using ByPath = std::unordered_map<std::string, std::vector<const Piece*>>;

    // The template line in front of a class.
    static TemplateLine classLine(const Piece& c) {
        if (c.ids.empty() || textOf(c.ids[0]) != "template") return {};
        const auto from = c.ids.begin() + static_cast<std::ptrdiff_t>(anglesEnd(c.ids, 1));
        return templateLine(Ids(c.ids.begin(), std::find_if(from, c.ids.end(), [](int id) { return textOf(id) == "class" || textOf(id) == "struct"; })));
    }

    static const Piece* declaredAs(const Piece& p, std::string path, const ByPath& classes, const ByPath& declared) {
        std::vector<Ids> lines = templateLines(p.head.templ);
        size_t used = 0;
        const Piece* inner = nullptr;
        std::string names = "::" + path + "::";  // without <T>
        for (const Ids& part : pathParts(p.head.qualifier)) {
            if (part.empty()) return nullptr;
            const std::string outer = path + (path.empty() ? "" : "::");
            const auto look = [&](const std::string& name) {
                const auto known = classes.find(outer + name);
                return known == classes.end() ? nullptr : known->second.front();
            };
            names += textOf(part[0]) + "::";
            inner = look(join(part));  // struct A, or a struct A<T*> of its own
            path = outer + join(part);
            const bool open = !inner && part.size() > 1;
            if (open) {
                inner = look(textOf(part[0]));
                path = outer + textOf(part[0]);
                if (!inner) return nullptr;
            }
            if (part.size() == 1 || textOf(inner->ids[0]) != "template") continue;
            const TemplateLine line = classLine(*inner);
            const auto& all = classes.at(path);  // there can be one for #if and one for #else
            if (std::any_of(all.begin(), all.end(), [&](const Piece* c) { return classLine(*c).text != line.text; })) return nullptr;
            if (!open && line.arguments.empty()) continue;  // template <> struct A<int>
            if (used == lines.size() || line.text != templateLine(lines[used++]).text || (open && line.arguments != Ids(part.begin() + 2, part.end() - 1))) return nullptr;
        }
        if (!inner) return nullptr;
        const auto known = declared.find(path + "\n" + join(p.head.name));
        if (known == declared.end()) return nullptr;
        Ids own;
        for (; used < lines.size(); ++used) {
            const Ids text = templateLine(lines[used]).text;
            own.insert(own.end(), text.begin(), text.end());
        }
        const Piece* found = nullptr;
        for (const Piece* d : known->second) {
            Ids theirs;
            for (const Ids& line : templateLines(d->head.templ)) {
                const Ids text = templateLine(line).text;
                theirs.insert(theirs.end(), text.begin(), text.end());
            }
            if (d->head.params != p.head.params || d->head.trail != p.head.trail || theirs != own) continue;
            if (found && (found->head.type != d->head.type || found->head.templ != d->head.templ)) return nullptr;
            found = d;
        }
        if (!found) return nullptr;
        const Ids mine = typeInside(p.head.type, *inner, names), theirs = typeInside(found->head.type, *inner, names);
        // Q_INVOKABLE void f();   and   void A::f() { }
        size_t macros = 0;
        while (theirs.size() > mine.size() + macros && isShouting(textOf(theirs[macros]))) ++macros;
        const bool typed = !mine.empty() || macros == 0 || found->name == inner->name;
        return typed && std::equal(theirs.begin() + static_cast<std::ptrdiff_t>(macros), theirs.end(), mine.begin(), mine.end()) ? found : nullptr;
    }

    // A type without the names that only code outside of the class has to write: typename, the class, the ones around it and its bases.
    static Ids typeInside(const Ids& type, const Piece& c, const std::string& own) {
        const auto plain = [](const std::vector<Ids>& parts) {
            std::string all;
            for (const Ids& part : parts) all += "::" + (part.empty() ? "" : textOf(part[0]));
            return all + "::";
        };
        std::vector<std::string> bases;
        const auto colon = std::find(c.ids.begin(), c.ids.end(), intern(":"));
        Ids base;
        for (auto it = colon; it != c.ids.end();) {
            const std::string& s = textOf(*it);
            const auto next = s == "<" ? c.ids.begin() + static_cast<std::ptrdiff_t>(anglesEnd(c.ids, static_cast<size_t>(it - c.ids.begin()))) : it + 1;
            if (s == "," || s == "{") {
                bases.push_back(plain(pathParts(base)));
                base.clear();
            } else if (it != colon && s != "public" && s != "protected" && s != "private" && s != "virtual") {
                base.insert(base.end(), it, next);
            }
            it = next;
        }
        const std::string name = c.name.substr(0, c.name.find('<'));
        Ids kept;
        for (size_t i = 0; i < type.size();) {
            const std::string& s = textOf(type[i]);
            if (s == "typename") {
                ++i;
                continue;
            }
            if (!isWord(s)) {
                kept.push_back(type[i++]);
                continue;
            }
            std::string names = "::";  // all A<T>::B:: from here
            size_t at = i, last = i;
            while (at < type.size() && isWord(textOf(type[at]))) {
                size_t end = at + 1;
                if (end < type.size() && textOf(type[end]) == "<") end = anglesEnd(type, end);
                if (end >= type.size() || textOf(type[end]) != "::") break;
                names += textOf(type[at]) + "::";
                at = last = end + 1;
            }
            const bool known = last > i && (own.find(names) != std::string::npos || std::any_of(bases.begin(), bases.end(), [&](const std::string& b) { return b.find(names) != std::string::npos; }));
            if (known) i = last;
            else if (last > i) kept.insert(kept.end(), type.begin() + static_cast<std::ptrdiff_t>(i), type.begin() + static_cast<std::ptrdiff_t>(last)), i = last;
            if (i >= type.size()) break;
            kept.push_back(type[i]);
            // A<T>   is   A   inside of it
            const bool itself = textOf(type[i]) == name && i + 1 < type.size() && textOf(type[i + 1]) == "<";
            i = itself ? anglesEnd(type, i + 1) : i + 1;
        }
        return kept;
    }

    const Piece& spelled(const Piece& p) const {
        const auto it = declared_.find(&p);
        return it == declared_.end() ? p : *it->second;
    }

    Key functionKey(const Piece& p) const { return rsmo::functionKey(p, spelled(p), home(p)); }

    std::string home(const Piece& p) const {
        const auto it = homes_.find(&p);
        return it == homes_.end() ? fullPath(p) : it->second;
    }

    static bool preprocessor(const Piece& p) { return p.kind == Kind::Include || p.kind == Kind::Define || p.kind == Kind::Directive; }
    static bool counts(const Piece& p) { return p.kind != Kind::Include; }

    void matchExact() {
        auto place = [](const Piece& p) { return p.classes() + "\n" + p.access() + "\n" + p.condition + "\n" + languages(p) + "\n"; };
        auto unnamed = [](const Piece& p) { return p.unnamedSpace() ? "u\n" : "\n"; };
        match([&](const Piece& p) { return p.file + "\n" + p.spaces() + unnamed(p) + place(p) + tokenKey(p); }, [](Ref&, Ref&) {});
        match([&](const Piece& p) { return p.spaces() + unnamed(p) + place(p) + tokenKey(p); },
              [&](Ref& a, Ref&) { if (counts(*a.piece)) ++out_.moved; });
        match([&](const Piece& p) { return p.spaces() + "\n" + place(p) + tokenKey(p); },
              [&](Ref& a, Ref& b) {
                  if (counts(*a.piece) && a.piece->file != b.piece->file) ++out_.moved;
                  if (preprocessor(*a.piece)) return;
                  out_.adjusted.push_back({label(*b.piece) + (b.piece->unnamedSpace() ? " is now inside" : " left") + " the unnamed namespace", placeOf(a), placeOf(b), {}});
              });
        match([&](const Piece& p) { return place(p) + tokenKey(p); },
              [&](Ref& a, Ref& b) {
                  if (counts(*a.piece)) ++out_.moved;
                  if (preprocessor(*a.piece)) return;
                  const bool sameHome = isFunction(*a.piece) && home(*a.piece) == home(*b.piece);
                  if (sameHome || opens(a, b.piece->spaces(), a.piece->spaces()) || opens(b, a.piece->spaces(), b.piece->spaces())) {
                      const std::string space = b.piece->spaces();
                      out_.adjusted.push_back({label(*b.piece) + " is now written in " + (space.empty() ? "the global namespace" : "namespace " + space) + ", which the file already used", placeOf(a), placeOf(b), {}});
                      return;
                  }
                  ++namespaceChanges_[{a.piece->spaces(), b.piece->spaces()}].count;
                  auto& change = namespaceChanges_[{a.piece->spaces(), b.piece->spaces()}];
                  if (change.count == 1) change.first = {label(*a.piece), placeOf(a), placeOf(b), {}};
              });
    }

    // extern "C" came or went, in a repository that has no C++ or around the declaration of a function in a .c file.
    // A C++ file that still used it without extern "C" would not link.
    void matchLanguages() {
        std::set<std::string> was, now;  // functions in .c files, where one name is one function
        for (const bool isNew : {false, true})
            for (const Ref& r : (isNew ? new_ : old_).refs)
                if (r.piece->kind == Kind::Function && r.piece->file.ends_with(".c")) (isNew ? now : was).insert(r.piece->name);
        match([&](const Piece& p) { return preprocessor(p) ? Key() : p.spaces() + (p.unnamedSpace() ? "u\n" : "\n") + p.classes() + "\n" + p.access() + "\n" + p.condition + "\n" + tokenKey(p); },
              [&](Ref& a, Ref& b) {
                  const bool inC = a.piece->kind == Kind::Declaration && was.count(a.piece->name) && now.count(a.piece->name);
                  if (!inC && !onlyC()) {
                      a.partner = b.partner = -1;
                      return;
                  }
                  if (a.piece->file != b.piece->file) ++out_.moved;
                  const bool leaves = languages(*b.piece).empty();
                  (leaves ? out_.notes : out_.adjusted).push_back({label(*b.piece) + (leaves ? " left" : " is now inside") + " extern \"C\", which means nothing for C" + (inC ? " and its function is in a .c file" : ""), placeOf(a), placeOf(b), {}});
              });
    }

    bool onlyC() {
        if (!onlyC_) onlyC_ = repository_.hasCpp && !repository_.hasCpp();
        return *onlyC_;
    }

    // "@implementation A (B)" is { "@implementation", "A", "(B)" }
    struct ObjectiveC {
        std::string kind, name, category;
    };
    static ObjectiveC objectiveC(const std::string& scope) {
        const size_t a = scope.find(' ');
        if (scope[0] != '@' || a == std::string::npos) return {};
        const size_t b = scope.find(' ', a + 1);
        return {scope.substr(0, a), scope.substr(a + 1, b == std::string::npos ? b : b - a - 1), b == std::string::npos ? std::string() : scope.substr(b + 1)};
    }

    // Both methods of a property, or the one of a readonly property, have bodies. "bodies" has them as "class\nname".
    static bool writtenOut(const Piece& p, const std::string& cls, const std::map<std::string, int>& bodies) {
        std::string get = p.name.substr(p.name.rfind(' ') + 1), set;
        if (get.empty()) return false;
        set = "set" + get + ":";
        if (set[3] >= 'a' && set[3] <= 'z') set[3] = static_cast<char>(set[3] - 32);
        const char* sign = "-";
        bool readonly = false;
        for (size_t i = 1; i < p.ids.size() && textOf(p.ids[1]) == "(" && textOf(p.ids[i]) != ")"; ++i) {
            const std::string& word = textOf(p.ids[i]);
            if (word == "readonly") readonly = true;
            if (word == "class") sign = "+";
            if (i + 2 >= p.ids.size() || textOf(p.ids[i + 1]) != "=") continue;
            if (word == "getter") get = textOf(p.ids[i + 2]);
            if (word == "setter") set = textOf(p.ids[i + 2]) + ":";
        }
        const auto has = [&](const std::string& name) { return bodies.count(cls + "\n" + sign + name) > 0; };
        return has(get) && (readonly || has(set));
    }

    // A method that went to another category of its class. The runtime puts them all into one class.
    void matchCategories() {
        const auto method = [](const Piece& p) {
            if (!p.inClass()) return false;
            const std::string& first = textOf(p.ids[0]);
            return (first == "-" || first == "+") && p.name != "+load" && p.name != "+initialize";
        };
        // Two categories with the same method: which one runs depends on the order of loading.
        std::map<std::string, int> bodies[2];
        const auto known = [](const Piece& p) { return objectiveC(p.classes()).name + "\n" + p.name; };
        for (const bool isNew : {false, true})
            for (const Ref& r : (isNew ? new_ : old_).refs)
                if (r.piece->kind == Kind::Function && r.piece->inClass()) ++bodies[isNew][known(*r.piece)];
        struct Change {
            int count = 0;
            Finding first;
        };
        std::map<std::pair<std::string, std::string>, Change> changes;
        match(
            [&](const Piece& p) -> Key {
                const ObjectiveC at = objectiveC(p.classes());
                if (at.kind != "@implementation" && at.kind != "@interface") return {};
                // In a category the compiler makes no variable and no methods for a property.
                const bool property = textOf(p.ids[0]) == "@property" && (at.category.empty() || at.category == "()" || (writtenOut(p, at.name, bodies[0]) && writtenOut(p, at.name, bodies[1])));
                if (!method(p) && !property) return {};
                return at.kind + at.name + "\n" + p.condition + "\n" + tokenKey(p);
            },
            [&](Ref& a, Ref& b) {
                if (a.piece->kind == Kind::Function && (bodies[0][known(*a.piece)] > 1 || bodies[1][known(*b.piece)] > 1)) {
                    a.partner = b.partner = -1;
                    return;
                }
                if (a.piece->file != b.piece->file) ++out_.moved;
                Change& change = changes[{a.piece->classes(), b.piece->classes()}];
                if (++change.count == 1) change.first = {label(*a.piece), placeOf(a), placeOf(b), {}};
            });
        std::set<std::pair<std::string, std::string>> left, entered;  // class and category
        const auto shell = [](const std::string& scope) {
            const ObjectiveC at = objectiveC(scope);
            return std::pair(at.name, at.category);
        };
        for (auto& [names, change] : changes) {
            left.insert(shell(names.first));
            entered.insert(shell(names.second));
            Finding x = std::move(change.first);
            if (change.count > 1) x.title += " and " + std::to_string(change.count - 1) + " more";
            x.title += (change.count > 1 ? " are now in " : " is now in ") + names.second + ", the class is the same";
            (names.second[2] == 'm' ? out_.notes : out_.adjusted).push_back(std::move(x));
        }
        // The empty shell of such a category. With a protocol behind its name it says more than that.
        for (const bool isNew : {false, true})
            for (Ref& r : (isNew ? new_ : old_).refs) {
                const Piece& p = *r.piece;
                if (r.partner != -1 || p.kind != Kind::Class || objectiveC(p.name).category.empty() || !(isNew ? entered : left).count(shell(p.name)) || hasWord(p, "<")) continue;
                r.partner = kExplained;
                Finding x{p.name + (isNew ? " added" : " removed"), {}, {}, {}};
                (isNew ? x.newAt : x.oldAt) = placeOf(r);
                out_.adjusted.push_back(std::move(x));
            }
    }

    void matchFunctions() {
        match(
            [&](const Piece& p) -> Key {
                if (p.kind != Kind::Function || !p.head.ok) return {};
                Key key = p.condition + "\n" + functionKey(p);
                append(key, p.head.rest);
                return key;
            },
            [&](Ref& a, Ref& b) {
                if (a.piece->inClass() && b.piece->inClass() && a.piece->access() != b.piece->access()) {
                    a.partner = b.partner = -1;
                    return;
                }
                if (a.piece->file != b.piece->file) ++out_.moved;
                adjusted("head of " + label(*b.piece) + " fits its new place", a, b);
            });
    }

    void matchVariables() {
        match(
            [&](const Piece& p) -> Key {
                if (p.kind != Kind::Variable || p.inClass()) return {};
                return p.condition + "\n" + variableKey(p);
            },
            [&](Ref& a, Ref& b) {
                // The name of a variable changes with extern "C" in a namespace, and for Visual C++ everywhere.
                const std::string was = languages(*a.piece), now = languages(*b.piece);
                if ((was.find("\"C\"") == std::string::npos) != (now.find("\"C\"") == std::string::npos) && !isPrivate(*a.piece) && !onlyC() && !declaredAsC(*a.piece) && !(declaredInC(old_, *a.piece) && declaredInC(new_, *b.piece))) {
                    a.partner = b.partner = -1;
                    return;
                }
                if (a.piece->file != b.piece->file) ++out_.moved;
                adjusted(label(*b.piece) + " has other linkage words", a, b);
            });
    }

    // No other file sees a static variable, or a constant without extern.
    static bool isPrivate(const Piece& p) {
        const auto has = [&](const char* word) { return std::any_of(p.ids.begin(), p.ids.end(), [&](int id) { return textOf(id) == word; }); };
        const std::string& first = textOf(p.ids[0]);
        return first == "static" || (!has("extern") && (first == "constexpr" || (first == "const" && !has("*"))));
    }

    // By its name alone, because a macro like LIB_API in front of the declaration looks like a part of the type.
    static bool declaredInC(const Side& side, const Piece& p) {
        return std::any_of(side.refs.begin(), side.refs.end(), [&](const Ref& r) {
            const Piece& q = *r.piece;
            const bool same = p.kind == Kind::Variable ? q.kind == p.kind && q.name == p.name : q.kind == Kind::Declaration && q.head.ok && q.head.name == p.head.name;
            return same && languages(q).find("\"C\"") != std::string::npos;
        });
    }

    // class A { class B { ... }; };   and   class A { class B; }; class A::B { ... };
    void matchNestedClasses() {
        const auto path = [](const Piece& p) { return p.classes().empty() ? p.name : p.classes() + "::" + p.name; };
        match(
            [&](const Piece& p) -> Key {
                if (p.kind != Kind::Class || path(p).find("::") == std::string::npos) return {};
                Key key = p.condition + "\n" + p.spaces() + "\n" + path(p) + "\n";
                const std::string own = path(p);
                const std::string outer = own.substr(0, own.rfind("::") + 2);
                Ids ids;
                bool head = true;
                for (size_t i = 0; i < p.ids.size(); ++i) {
                    if (textOf(p.ids[i]) == ":" || textOf(p.ids[i]) == "{") head = false;
                    if (!head) {  // : public A::Base   is   : public Base   inside A
                        std::string spelled;
                        size_t k = i;
                        while (spelled.size() < outer.size() && k < p.ids.size() && (i == 0 || textOf(p.ids[i - 1]) != "::")) spelled += textOf(p.ids[k++]);
                        if (spelled == outer) i = k;
                    }
                    if (head && i + 1 < p.ids.size() && textOf(p.ids[i + 1]) == "::") ++i;
                    else if (i < p.ids.size()) ids.push_back(p.ids[i]);
                }
                append(key, ids);
                return key;
            },
            [&](Ref& a, Ref& b) {
                const bool leaves = a.piece->inClass();
                const Piece& inner = leaves ? *a.piece : *b.piece;
                const Side& outside = leaves ? new_ : old_;
                const bool declared = std::any_of(outside.refs.begin(), outside.refs.end(), [&](const Ref& r) {
                    return r.piece->kind == Kind::ForwardClass && r.piece->name == inner.name && r.piece->spaces() == inner.spaces() && r.piece->classes() == inner.classes() && r.piece->access() == inner.access();
                });
                if (a.piece->inClass() == b.piece->inClass() || !declared) {
                    a.partner = b.partner = -1;
                    return;
                }
                if (a.piece->file != b.piece->file) ++out_.moved;
                out_.adjusted.push_back({"class " + path(*b.piece) + (leaves ? " is now written outside its class" : " is now written inside its class"), placeOf(a), placeOf(b), {}});
            });
    }

    // The piece with its version control ids cut short, or nothing when it has none.
    static Key plainId(const Piece& p) {
        Ids ids = p.ids;
        bool any = false;
        for (int& id : ids) {
            const std::string& s = textOf(id);
            if (s.find('$') == std::string::npos) continue;
            const std::string plain = withoutVersionId(s);
            any = any || plain != s || bareVersionId(s);
            id = intern(plain);
        }
        if (!any) return {};
        Key key = p.spaces() + "\n" + p.classes() + "\n" + p.condition + "\n" + static_cast<char>('a' + static_cast<int>(p.kind));
        append(key, ids);
        return key;
    }

    // __RCSID("$SomeOS: a.c,v 1.5 ... $"): the text is another one after every commit, and nobody typed it.
    void matchVersionIds() {
        const auto hit = [&](Ref& a, Ref& b) { out_.adjusted.push_back({label(*b.piece) + " has another version control id", placeOf(a), placeOf(b), {}}); };
        match([](const Piece& p) { const Key key = plainId(p); return key.empty() ? key : p.file + "\n" + key; }, hit);
        match([&](const Piece& p) { return find(before_, p.file) && find(after_, p.file) ? Key() : plainId(p); }, hit);
        // A new file starts with such a line of its own, and it goes away with the file.
        std::unordered_set<Key> was, now;
        for (const Ref& r : old_.refs) was.insert(plainId(*r.piece));
        for (const Ref& r : new_.refs) now.insert(plainId(*r.piece));
        for (const bool isNew : {true, false})
            for (Ref& r : (isNew ? new_ : old_).refs) {
                const Key key = r.partner == -1 ? plainId(*r.piece) : Key();
                if (key.empty() || isFunction(*r.piece) || !(isNew ? was : now).count(key) || find(isNew ? before_ : after_, r.piece->file)) continue;
                r.partner = kExplained;
                Finding x{label(*r.piece) + (isNew ? " added" : " removed") + ", it is the version control id of the file", {}, {}, {}};
                (isNew ? x.newAt : x.oldAt) = placeOf(r);
                out_.adjusted.push_back(std::move(x));
            }
    }

    // #ifndef INSIDE_OLD_H   #error "do not include old.h"   in a header that is called new.h now.
    // Such a line never becomes code. The text may differ in the name of the header, the #if in one macro.
    void matchErrorLines() {
        const auto words = [](const std::string& text) {
            std::vector<std::string> all(1);
            const auto part = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '/' || c == '-'; };
            for (const char c : text) {
                if (!all.back().empty() && (!part(c) || !part(all.back()[0]))) all.emplace_back();
                all.back() += c;
            }
            for (std::string& word : all)
                while (word.size() > 1 && word.back() == '.') word.pop_back();
            return all;
        };
        const auto isError = [](const Ref& r) { return r.partner == -1 && r.piece->kind == Kind::Directive && r.piece->name.rfind("#error ", 0) == 0; };
        for (size_t i = 0; i < old_.refs.size(); ++i) {
            Ref& a = old_.refs[i];
            if (!isError(a) || find(after_, a.piece->file)) continue;
            for (size_t j = 0; j < new_.refs.size(); ++j) {
                Ref& b = new_.refs[j];
                if (!isError(b) || find(before_, b.piece->file) || !isHeader(b.piece->file)) continue;
                const auto x = words(a.piece->name), y = words(b.piece->name);
                bool named = false;
                const auto same = [&](const std::string& p, const std::string& q) {
                    const bool other = p != q && canMean(p, a.piece->file) && canMean(q, b.piece->file);
                    named = named || other;
                    return p == q || other;
                };
                if (x.size() != y.size() || !std::equal(x.begin(), x.end(), y.begin(), same) || !named) continue;
                const auto was = words(a.piece->condition), now = words(b.piece->condition);
                std::set<std::pair<std::string, std::string>> others;
                for (size_t k = 0; k < was.size() && was.size() == now.size(); ++k)
                    if (was[k] != now[k]) others.insert({was[k], now[k]});
                const auto macro = [](const std::string& word) { return isWord(word) && word.rfind("if", 0) != 0; };  // not ifdef for ifndef
                if (was.size() != now.size() || others.size() > 1 || !std::all_of(others.begin(), others.end(), [&](const auto& pair) { return macro(pair.first) && macro(pair.second); })) continue;
                a.partner = static_cast<int>(j);
                b.partner = static_cast<int>(i);
                out_.notes.push_back({label(*b.piece) + " has the new name of the header" + (others.empty() ? "" : ", under another #if"), placeOf(a), placeOf(b), {}});
                break;
            }
        }
    }

    void adjusted(std::string title, const Ref& a, const Ref& b) {
        Finding x{std::move(title), placeOf(a), placeOf(b), editsBetween(a, b)};
        out_.adjusted.push_back(std::move(x));
    }

    // The #if lines that were around p and are not around q in its other file, when that is the only change to them.
    static std::string leftBehind(const Piece& p, const Piece& q) {
        if (p.file == q.file) return {};
        const auto split = [](const std::string& all) {
            std::vector<std::string> parts;
            for (size_t at = 0; at < all.size();) {
                const size_t end = std::min(all.find(" / #", at), all.size());
                parts.push_back(all.substr(at, end - at));
                at = end + 3;
            }
            return parts;
        };
        const std::vector<std::string> was = split(p.condition), now = split(q.condition);
        std::string left;
        size_t k = 0;
        for (const std::string& part : was) {
            if (k < now.size() && now[k] == part) ++k;
            else left += (left.empty() ? "" : " / ") + part;
        }
        return k == now.size() ? left : std::string();
    }

    // Same code, but the class, the access label or the #if around it is another one.
    void matchMisplaced() {
        match([&](const Piece& p) -> Key { return p.kind == Kind::Include ? p.file + "\n" + tokenKey(p) : Key(); },
              [&](Ref& a, Ref& b) {
                  const Piece &p = *a.piece, &q = *b.piece;
                  if (p.condition != q.condition) out_.differences.push_back({label(q) + " " + otherCondition(p, q), placeOf(a), placeOf(b), {}});
              });
        match([&](const Piece& p) -> Key { return p.kind == Kind::Include ? Key() : tokenKey(p); },
              [&](Ref& a, Ref& b) {
                  const Piece& p = *a.piece;
                  const Piece& q = *b.piece;
                  std::string why;
                  if (p.classes() != q.classes()) {
                      why = "now belongs to " + (q.classes().empty() ? "no class" : "class " + q.classes()) + ", was in " + (p.classes().empty() ? "no class" : p.classes());
                  } else if (p.access() != q.access()) {
                      why = "access changed from " + p.access() + " to " + q.access();
                  } else if (p.condition != q.condition) {
                      why = otherCondition(p, q);
                  } else {
                      why = "is now inside " + (languages(q).empty() ? "no language block" : languages(q));
                  }
                  out_.differences.push_back({label(q) + " " + why, placeOf(a), placeOf(b), {}});
              });
    }

    // The same for a function whose static or X:: changed with the place.
    void matchOtherConditions() {
        match(
            [&](const Piece& p) -> Key {
                if (p.kind != Kind::Function || !p.head.ok) return {};
                Key key = functionKey(p);
                append(key, p.head.rest);
                return key;
            },
            [&](Ref& a, Ref& b) { out_.differences.push_back({label(*b.piece) + " " + otherCondition(*a.piece, *b.piece), placeOf(a), placeOf(b), {}}); });
    }

    // Where to look for a state that no line of the file itself asks for: the last header before the piece that leaves the pragma open.
    static const Piece* leftBy(const std::vector<SourceFile>& files, const Piece& piece, const std::string& pragma) {
        const auto file = std::find_if(files.begin(), files.end(), [&](const SourceFile& f) { return f.path == piece.file; });
        const Piece* last = nullptr;
        std::vector<const Piece*> outer;  // for each push
        if (file == files.end()) return nullptr;
        for (const Piece& p : file->pieces) {
            if (p.line >= piece.line) break;
            if (p.leaves.count(pragma)) last = &p;
            if (p.kind != Kind::Directive || p.name.rfind("#pragma " + pragma, 0) != 0) continue;
            if (p.name.find("pop") != std::string::npos && !outer.empty()) {
                last = outer.back();
                outer.pop_back();
                continue;
            }
            if (p.name.find("push") != std::string::npos) outer.push_back(last);
            last = nullptr;
        }
        return last;
    }

    // The file with the line that a state comes from, when no line between the start of the piece's file and the piece says anything about it.
    // The file includes this one, or includes one that does.
    static std::string enteredFrom(const std::vector<SourceFile>& files, const Piece& piece, const std::string& pragma) {
        const auto file = std::find_if(files.begin(), files.end(), [&](const SourceFile& f) { return f.path == piece.file; });
        if (file == files.end()) return {};
        const auto from = file->entered.from.find(pragma);
        if (from == file->entered.from.end()) return {};
        for (const Piece& p : file->pieces) {
            if (p.line >= piece.line) break;
            if (p.leaves.count(pragma) || (p.kind == Kind::Directive && p.name.rfind("#pragma " + pragma, 0) == 0)) return {};
            for (const std::string& line : p.pragmas)
                if (line.rfind("#pragma " + pragma, 0) == 0) return {};
        }
        return from->second;
    }

    // Some of the files that include this one have the state in front of the line, and others do not.
    static bool sometimes(const std::vector<SourceFile>& files, const Piece& piece, const std::string& pragma, const std::optional<std::string>& state) {
        const auto file = std::find_if(files.begin(), files.end(), [&](const SourceFile& f) { return f.path == piece.file; });
        if (file == files.end()) return false;
        const auto some = file->entered.some.find(pragma);
        return some != file->entered.some.end() && some->second.count(state.value_or("")) > 0;
    }

    // Whether the file without the state can get the same header through another one. OpenPragmas is silent when a name can mean two files.
    bool throughOthers(const Piece& a, const Piece& b, const std::string& pragma, bool stateBefore) {
        const Piece* from = leftBy(stateBefore ? before_ : after_, stateBefore ? a : b, pragma);
        const SourceFile* other = find(stateBefore ? after_ : before_, stateBefore ? b.file : a.file);
        if (!from || !other || std::any_of(other->pieces.begin(), other->pieces.end(), [&](const Piece& p) { return p.leaves.count(pragma) > 0; })) return false;
        const World* world = readWorld();
        if (!world) return false;
        const IncludeGraph& graph = stateBefore ? *world->after : *world->before;
        const auto [readers, fresh] = readersOf_.try_emplace({from->name, stateBefore});
        if (fresh) {
            std::set<std::string> paths;
            for (const std::string& name : includeNames(*from))
                for (size_t i = 0; i < graph.size(); ++i)
                    if (canMean(name, graph.file(i).path)) paths.insert(graph.file(i).path);
            readers->second = graph.reading(paths, false);
        }
        const auto at = graph.find(other->path);
        return at && readers->second[*at];
    }

    static std::vector<std::string> includeNames(const Piece& p) {
        std::vector<std::string> names;
        for (const Token& token : p.tokens)
            if (std::string name = isDirective(token.text()) ? includeName(token.text()) : std::string(); !name.empty()) names.push_back(std::move(name));
        return names;
    }

    // The header that the state comes from, when the file does not name it itself and the state holds only under an #if. Or nothing.
    static std::string maybeFarAway(const std::vector<SourceFile>& files, const Piece& p, const std::string& pragma, const std::optional<std::string>& value) {
        const bool conditional = value && value->find(" under '") != std::string::npos;
        if (std::string file = conditional ? enteredFrom(files, p, pragma) : std::string(); !file.empty()) return file;
        const Piece* from = conditional ? leftBy(files, p, pragma) : nullptr;
        const std::vector<std::string> names = from ? includeNames(*from) : std::vector<std::string>();
        return names.empty() || canMean(names.back(), from->leaves.at(pragma).from) ? std::string() : from->leaves.at(pragma).from;
    }

    // State of a pragma at a piece, for people.
    static std::string stateAt(const std::vector<SourceFile>& files, const Piece& p, const std::string& pragma, const std::optional<std::string>& value) {
        if (!value) return "no #pragma " + pragma;
        if (const std::string file = enteredFrom(files, p, pragma); !file.empty()) return "#pragma " + pragma + " " + *value + " from " + file + ", which includes " + p.file;
        const Piece* from = leftBy(files, p, pragma);
        const std::vector<std::string> names = from ? includeNames(*from) : std::vector<std::string>();
        if (names.empty()) return "#pragma " + pragma + " " + *value;
        const std::string header = from->leaves.at(pragma).from;
        return "#pragma " + pragma + " " + *value + " from " + (canMean(names.back(), header) ? "" : header + " through ") + names.back();
    }

    // A header can ask for ten compilers before the line. When both sides have such a list, only the place where they part says something.
    static std::optional<std::string> brief(const std::optional<std::string>& value, const std::optional<std::string>& other) {
        if (!value || value->size() <= 160) return value;
        const size_t same = other ? static_cast<size_t>(std::mismatch(value->begin(), value->end(), other->begin(), other->end()).first - value->begin()) : 0;
        const size_t from = same < 100 ? 0 : same - 40;
        return (from ? "..." : "") + value->substr(from, 157) + (value->size() > from + 157 ? "..." : "");
    }

    void otherState(const Ref& a, const Ref& b, const std::string& pragma, const std::optional<std::string>& was, const std::optional<std::string>& now, std::set<std::string>* said = nullptr) {
        std::string what = " stands under " + stateAt(after_, *b.piece, pragma, brief(now, was)) + ", was under " + stateAt(before_, *a.piece, pragma, brief(was, now));
        if (said && !said->insert(a.piece->file + "\n" + b.piece->file + "\n" + what).second) return;
        const bool maybeSame = was.has_value() != now.has_value() && throughOthers(*a.piece, *b.piece, pragma, was.has_value());
        std::string header = maybeFarAway(before_, *a.piece, pragma, was);
        if (header.empty()) header = maybeFarAway(after_, *b.piece, pragma, now);
        const bool far = !header.empty();
        if (!maybeSame && far && !saidFar_.insert(pragma + "\n" + header).second) return;  // half of the files may have it
        if (maybeSame) what += ". " + (now ? a.piece->file : b.piece->file) + " can get that header through another one, and then it is the same";
        const bool someBefore = sometimes(before_, *a.piece, pragma, now), someAfter = sometimes(after_, *b.piece, pragma, was);
        if (!maybeSame && (someBefore || someAfter)) what += ". Some of the files that include " + (someAfter ? b.piece->file : a.piece->file) + " have such a line, and others do not";
        (maybeSame || someBefore || someAfter || far ? out_.notes : out_.differences).push_back({label(*b.piece) + what, placeOf(a), placeOf(b), {}});
    }

    // #pragma pack around a class is part of its layout.
    void comparePacking() {
        for (const Ref& a : old_.refs) {
            if (a.partner < 0) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            if (a.piece->packing == b.piece->packing) continue;
            const auto of = [](const Piece& p) { return p.packing.empty() ? std::nullopt : std::optional(p.packing); };
            otherState(a, b, "pack", of(*a.piece), of(*b.piece));
        }
    }

    // GCC visibility, GCC optimize, float_control and other pragmas with a state. Once for all code that went the same way.
    void compareSettings() {
        std::set<std::string> said;
        for (const Ref& a : old_.refs) {
            if (a.partner < 0) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            if (a.piece->settings == b.piece->settings) continue;
            std::set<std::string> names;
            for (const Piece* p : {a.piece, b.piece})
                for (const auto& [name, value] : p->settings) names.insert(name);
            for (const std::string& name : names) {
                const auto of = [&](const Piece& p) { return p.settings.count(name) ? std::optional(p.settings.at(name)) : std::nullopt; };
                if (of(*a.piece) != of(*b.piece)) otherState(a, b, name, of(*a.piece), of(*b.piece), &said);
            }
        }
    }

    // Whether a pragma in front of the #include of this header says something about a class or a function in it.
    bool concerns(const std::string& path, const std::string& pragma, const std::optional<std::string>& was, const std::optional<std::string>& now) const {
        const SourceFile* changed = find(after_, path);
        const std::string text = changed ? changed->text : repository_.text ? repository_.text(path) : std::string();
        const auto with = [&](const std::optional<std::string>& state) {
            Entered entered;
            if (state) entered.all[pragma] = *state;
            return repository_.readUnder ? repository_.readUnder(path, text, std::move(entered)) : readSource(path, text, {}, {}, std::move(entered));
        };
        const SourceFile a = with(was), b = with(now);
        for (size_t i = 0; i < a.pieces.size() && i < b.pieces.size(); ++i)
            for (const std::string& name : {std::string("pack"), pragma}) {
                const auto of = [&](const Piece& p) {
                    if (name == "pack") return p.packing.empty() ? std::nullopt : std::optional(p.packing);
                    return p.settings.count(name) ? std::optional(p.settings.at(name)) : std::nullopt;
                };
                // Own lines under an #if, with the code under the same one, ask for the same again.
                if (of(a.pieces[i]) != of(b.pieces[i]) && !onlyConditions(of(a.pieces[i]), of(b.pieces[i]))) return true;
            }
        return false;
    }

    // #pragma pack(push, 1)  #include "types.h"  #pragma pack(pop)     The classes in types.h follow the lines around the #include.
    void compareIncluded() {
        for (const Ref& a : old_.refs) {
            if (a.partner < 0 || a.piece->kind != Kind::Include) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            if (a.piece->around == b.piece->around || a.piece->file != b.piece->file || !a.piece->leaves.empty()) continue;
            std::set<std::string> names;
            for (const Piece* p : {a.piece, b.piece})
                for (const auto& [name, value] : p->around) names.insert(name);
            std::vector<std::string> files;
            for (const std::string& name : names) {
                const auto of = [&](const Piece& p) { return p.around.count(name) ? std::optional(p.around.at(name)) : std::nullopt; };
                const auto was = of(*a.piece), now = of(*b.piece);
                if (was == now || !enteredFrom(before_, *a.piece, name).empty() || !enteredFrom(after_, *b.piece, name).empty()) continue;
                if (files.empty()) files = filesNamed(b.piece->file, includeName(b.piece->name));
                if (files.size() != 1 || !concerns(files[0], name, was, now)) continue;
                saidIncluded_.insert(name + "\n" + files[0]);
                std::string header = maybeFarAway(before_, *a.piece, name, was);
                if (header.empty()) header = maybeFarAway(after_, *b.piece, name, now);
                if (!header.empty() && !saidFar_.insert(name + "\n" + header).second) continue;
                (header.empty() ? out_.differences : out_.notes)
                    .push_back({label(*b.piece) + " stands under " + stateAt(after_, *b.piece, name, brief(now, was)) + ", was under " + stateAt(before_, *a.piece, name, brief(was, now)), placeOf(a), placeOf(b), {}});
            }
        }
    }

    // 1 under '#ifdef A' or 1 under '#ifdef B'   and   1 under '#ifdef A'   ask for the same when they ask for something.
    static bool onlyConditions(const std::optional<std::string>& a, const std::optional<std::string>& b) {
        const auto values = [](const std::string& state) {
            std::set<std::string> found;
            std::string value;
            for (size_t i = 0; i <= state.size(); ++i) {
                const bool ends = i == state.size() || state.compare(i, 4, " or ") == 0, under = state.compare(i, 8, " under '") == 0;
                if (under) i = std::min(state.find('\'', i + 8), state.size() - 1);
                else if (ends) found.insert(std::exchange(value, {})), i += 3;
                else value += state[i];
            }
            return found;
        };
        return a && b && values(*a) == values(*b);
    }

    // a.c has #pragma pack(push, 1) in front of  #include "types.h",  and the  #include "more.h"  in types.h goes to b.c. Nothing in more.h changed.
    void compareUnchanged() {
        std::set<std::string> said;
        for (const auto& [path, before] : repository_.enteredBefore) {
            const auto other = repository_.enteredAfter.find(path);
            if (other == repository_.enteredAfter.end() || !before.sure || !other->second.sure) continue;
            const Entered& after = other->second;
            std::set<std::string> names;
            for (const Entered* side : {&before, &after})
                for (const auto& [name, value] : side->all) names.insert(name);
            for (const std::string& name : names) {
                const auto of = [&](const Entered& side) { return side.all.count(name) ? std::optional(side.all.at(name)) : std::nullopt; };
                const auto was = of(before), now = of(after);
                if (was == now || onlyConditions(was, now) || before.some.count(name) || after.some.count(name) || saidIncluded_.count(name + "\n" + path) || !concerns(path, name, was, now)) continue;
                const auto state = [&](const Entered& side, const std::optional<std::string>& value) {
                    return value ? "#pragma " + name + " " + *value + " from " + side.from.at(name) : "no #pragma " + name;
                };
                const bool conditional = (was && was->find(" under '") != std::string::npos) || (now && now->find(" under '") != std::string::npos);
                const std::string how = "stands under " + state(after, brief(now, was)) + ", was under " + state(before, brief(was, now));
                if (!said.insert(how).second) continue;  // once for all headers that went the same way
                (conditional ? out_.notes : out_.differences).push_back({path + " did not change, but it " + how, {path, 1}, {path, 1}, {}});
            }
        }
    }

    // inline int next() { static int n; return ++n; }   has one n in the program. As a static function in a header it has one in each file.
    void staticVariables() {
        const int word = intern("static");
        const auto inEachFile = [&](const Piece& p) {
            const bool local = p.unnamedSpace() || std::find(p.head.linkage.begin(), p.head.linkage.end(), "static") != p.head.linkage.end();
            return local && !p.inClass() && !isMainFile(p.file);
        };
        for (const Ref& a : old_.refs) {
            if (a.partner < 0 || a.piece->kind != Kind::Function || std::find(a.piece->head.rest.begin(), a.piece->head.rest.end(), word) == a.piece->head.rest.end()) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            if (inEachFile(*a.piece) == inEachFile(*b.piece)) continue;
            const std::string what = label(*b.piece) + " has a static variable, and " + (inEachFile(*b.piece) ? "each file that includes " + b.piece->file + " gets one of its own now" : "all files share one now");
            const bool words = a.piece->head.linkage != b.piece->head.linkage && !isMainFile(a.piece->file) && !isMainFile(b.piece->file);
            (words ? out_.differences : out_.notes).push_back({what, placeOf(a), placeOf(b), {}});
        }
    }

    // Whether a text has this name as a word of its own.
    static bool hasName(const std::string& text, const std::string& name) {
        const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
        for (size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + 1))
            if ((at == 0 || !part(text[at - 1])) && (at + name.size() == text.size() || !part(text[at + name.size()]))) return true;
        return false;
    }

    // Whether a piece depends on the name of an include guard.
    bool asksForGuard(const Piece& p, const std::string& name) const {
        const auto inside = [&](int id) { return textOf(id)[0] == '#' && textOf(id).rfind("#error", 0) != 0 && textOf(id).rfind("#include", 0) != 0 && hasName(textOf(id), name); };
        if (std::any_of(p.ids.begin(), p.ids.end(), inside)) return true;
        if (!hasName(p.condition, name)) return false;
        // #ifndef A_H   #include "a.h"   #endif   only saves the time to open a header that has a guard itself, or nothing but includes.
        if (p.kind != Kind::Include || !(" / " + p.condition + " / ").ends_with(" / #ifndef " + name + " / ")) return true;
        const std::vector<std::string> files = filesNamed(p.file, includeName(p.name));
        const SourceFile* header = files.size() == 1 ? find(after_, files[0]) : nullptr;
        const bool twice = header && (header->guarded || (header->error.empty() && std::all_of(header->pieces.begin(), header->pieces.end(), [](const Piece& q) { return q.kind == Kind::Include; })));
        return !twice;
    }

    // Whether a file has this include guard, around all of it or around a part. A file that was put together from many headers has all of theirs.
    static bool hasGuard(const SourceFile& f, const std::string& name) {
        if (f.guardName == name) return true;
        std::istringstream lines(f.text);
        bool asked = false;  // the line before was  #ifndef NAME
        for (std::string line; std::getline(lines, line);) {
            std::string plain;
            for (const char c : line.substr(0, line.find("//")))
                if (c != ' ' && c != '\t' && c != '\r') plain += c;
            if (plain.empty()) continue;
            if (asked && plain.rfind("#define" + name, 0) == 0 && hasName(line, name)) return true;
            asked = plain == "#ifndef" + name || plain == "#if!defined(" + name + ")" || plain == "#if!defined" + name;
        }
        return false;
    }

    static std::string sharesGuard(const std::string& path, const std::string& name, const std::string& header) {
        return path + " has the guard " + name + " too, which " + header + " had. A file that includes both now gets the code of both";
    }

    // namespace n {  #include "x.h"  }   and the line stands outside of n now, or in a class. All code of x.h got another name.
    // The code of a header that is in the change was compared with its namespaces.
    void includesInScopes() {
        const auto scopeOf = [](const Piece& p) { return p.spaces() + (p.unnamedSpace() ? "{}" : "") + (p.classes().empty() ? "" : "::" + p.classes()); };
        std::map<std::string, std::map<std::string, const Ref*>> was, now;  // the line -> its scopes
        for (const Ref& r : old_.refs)
            if (r.piece->kind == Kind::Include) was[r.piece->name].emplace(scopeOf(*r.piece), &r);
        for (const Ref& r : new_.refs)
            if (r.piece->kind == Kind::Include) now[r.piece->name].emplace(scopeOf(*r.piece), &r);
        for (const auto& [line, scopes] : was) {
            const auto to = now.find(line);
            if (to == now.end()) continue;
            const auto gone = std::find_if(scopes.begin(), scopes.end(), [&](const auto& s) { return !to->second.count(s.first); });
            const auto fresh = std::find_if(to->second.begin(), to->second.end(), [&](const auto& s) { return !scopes.count(s.first); });
            if (gone == scopes.end() || fresh == to->second.end()) continue;
            const std::string name = includeName(line);
            if (std::any_of(after_.begin(), after_.end(), [&](const SourceFile& f) { return !name.empty() && canMean(name, f.path); })) continue;
            const auto show = [](const std::string& s) { return s.empty() ? std::string("no namespace") : s; };
            out_.differences.push_back({"'" + line + "' stands in " + show(fresh->first) + ", was in " + show(gone->first), placeOf(*gone->second), placeOf(*fresh->second), {}});
        }
    }

    // #ifdef OLD_H in another file, when the header has a new name and a new guard.
    void oldGuards() {
        std::map<std::string, std::string> gone;  // guard -> its header
        std::set<std::string> twice;              // another file has the same guard, so nobody knows which of the two is meant
        for (const SourceFile& f : before_) {
            const std::string& name = f.guardName;
            if (name.empty() || std::any_of(after_.begin(), after_.end(), [&](const SourceFile& g) { return g.guardName == name; })) continue;
            const SourceFile* same = find(after_, f.path);
            if (same && !same->error.empty()) continue;
            gone.emplace(name, f.path);
            std::set<std::string> said;  // files with an answer
            for (const SourceFile& g : after_)
                if (hasGuard(g, name)) said.insert(g.path);
            if (!said.empty()) twice.insert(name);
            for (const std::string& path : said)
                if (!isMainFile(path)) out_.notes.push_back({sharesGuard(path, name, f.path), {f.path, 1}, {path, 1}, {}});
            for (const Ref& r : new_.refs) {
                if (!asksForGuard(*r.piece, name) || !said.insert(r.piece->file).second) continue;
                (twice.count(name) ? out_.notes : out_.differences).push_back({r.piece->file + " asks for " + name + ", the old include guard of " + f.path, {f.path, 1}, placeOf(r), {}});
            }
        }
        if (gone.empty() || !repository_.withWords) return;
        std::vector<std::string> names;
        for (const auto& [name, path] : gone) names.push_back(name);
        const auto unchanged = repository_.withWords(names);
        if (!unchanged) {
            const auto& [name, path] = *gone.begin();
            const std::string more = gone.size() == 1 ? "" : " and " + std::to_string(gone.size() - 1) + " more like it";
            out_.notes.push_back({name + ", the include guard of " + path + ", is gone" + more + ". A partial clone cannot tell whether unchanged files ask for it", {path, 1}, {}, {}});
            return;
        }
        std::vector<SourceFile> files;
        for (const UnchangedFile& f : *unchanged) files.push_back(readSource(f.path, f.text));
        for (const std::string& name : names)
            if (std::any_of(files.begin(), files.end(), [&](const SourceFile& f) { return hasGuard(f, name); })) twice.insert(name);
        for (size_t i = 0; i < files.size(); ++i) {
            const SourceFile& f = files[i];
            const bool isSource = (*unchanged)[i].isSource;
            std::vector<Finding> sure, unsure, shared;
            for (const auto& [name, path] : gone) {
                if (hasGuard(f, name)) {
                    if (isSource && !isMainFile(f.path)) shared.push_back({sharesGuard(f.path, name, path), {path, 1}, {f.path, 1}, {}});
                    continue;
                }
                int line = 0;
                if (isSource && f.error.empty()) {
                    for (const Piece& p : f.pieces)
                        if (line == 0 && asksForGuard(p, name)) line = p.line;
                } else {
                    line = lineThatAsks(f.text, name);
                }
                if (line == 0) continue;
                (isSource && !twice.count(name) ? sure : unsure).push_back({f.path + (isSource ? " did not change and asks for " : " is not read by this tool and asks for ") + name + ", the old include guard of " + path, {path, 1}, {f.path, line}, {}});
            }
            // One file can ask for the guards of many headers.
            for (auto* found : {&sure, &unsure, &shared}) {
                if (found->empty()) continue;
                Finding x = (*found)[0];
                if (found->size() > 1) x.title += (found == &shared ? ". The same for " : ", and for ") + std::to_string(found->size() - 1) + " more";
                (found == &sure ? out_.differences : out_.notes).push_back(std::move(x));
            }
        }
    }

    // Where a macro is defined.
    struct Homes {
        std::map<std::string, int> was, now;       // file -> line
        std::set<std::string> usualWas, usualNow;  // files with  #ifndef X   #define X ...   which ask themselves before they define it
    };

    static bool isUsual(const Piece& p) { return (" / " + p.condition).ends_with(" / #ifndef " + p.name); }

    // The macros that are defined in other files of the change now.
    std::map<std::string, Homes> movedMacros() const {
        std::map<std::string, Homes> macros;
        std::set<std::string> dropped;  // #undef X   makes it a helper for a few lines
        const auto look = [&](const std::vector<SourceFile>& files, std::map<std::string, int> Homes::*side, std::set<std::string> Homes::*usual) {
            for (const SourceFile& f : files) {
                for (const Piece& p : f.pieces) {
                    if (p.kind == Kind::Directive && p.name.rfind("#undef ", 0) == 0) dropped.insert(p.name.substr(7));
                    if (p.kind != Kind::Define) continue;
                    Homes& homes = macros[p.name];
                    (homes.*side).try_emplace(f.path, p.line);
                    if (isUsual(p)) (homes.*usual).insert(f.path);
                }
            }
        };
        look(before_, &Homes::was, &Homes::usualWas);
        look(after_, &Homes::now, &Homes::usualNow);
        const auto same = [](const auto& a, const auto& b) { return a.first == b.first; };
        std::erase_if(macros, [&](const auto& m) {
            const Homes& h = m.second;
            return h.was.empty() || h.now.empty() || dropped.count(m.first) || std::equal(h.was.begin(), h.was.end(), h.now.begin(), h.now.end(), same);
        });
        return macros;
    }

    // Who includes whom on both sides.
    struct World {
        std::vector<FileLines> all, old;  // all files of the new side, and the changed ones of the old side
        std::set<std::string> unwritten;  // a config.h that some file includes and that is not there
        std::optional<IncludeGraph> before, after;
    };
    static std::string lastPartOf(const std::string& path) { return path.substr(path.rfind('/') + 1); }
    const World* readWorld() {
        if (askedForWorld_) return world_.before ? &world_ : nullptr;
        askedForWorld_ = true;
        auto all = repository_.directives ? repository_.directives() : std::nullopt;
        if (!all) return nullptr;
        world_.all = std::move(*all);
        for (const SourceFile& f : before_) world_.old.push_back(linesOf(f.path, f.text));
        std::set<std::string> touched;  // by the change, and not read as code
        for (const Repository::Template& t : repository_.templates) {
            const std::string written = templateOf(t.path);
            if (find(before_, written) || find(after_, written) || !touched.insert(written).second || !t.oldText) continue;
            world_.old.push_back({written, {}, {}});
        }
        // A config.h that is not in the repository is written by the build, so it counts as a file too.
        std::set<std::string> names, missing;
        for (const FileLines& f : world_.all) names.insert(lastPartOf(f.path));
        for (const auto* files : {&world_.all, &world_.old})
            for (const FileLines& f : *files)
                for (const std::string& include : f.includes) {
                    const std::string last = lastPartOf(include);
                    if ((last.ends_with("config.h") || last.ends_with("config.hpp")) && !names.count(last)) missing.insert(include.substr(include.find_first_not_of("./")));
                }
        for (const std::string& path : missing) world_.all.push_back({path, {}, {}});
        world_.unwritten = std::move(missing);
        std::vector<const FileLines*> was, now;
        for (const FileLines& f : world_.old) was.push_back(&f);
        for (const FileLines& f : world_.all) {
            now.push_back(&f);
            if (!find(before_, f.path) && !find(after_, f.path) && !touched.count(f.path)) was.push_back(&f);
        }
        world_.before.emplace(was);
        world_.after.emplace(now);
        return &world_;
    }

    // #ifdef X in a file that got X from a header until now and does not get it any more, or the other way round. A compiler says nothing.
    void macrosOutOfReach() {
        std::map<std::string, Homes> macros = movedMacros();
        if (macros.empty()) return;
        const World* world = readWorld();
        if (!world) return;
        const std::vector<FileLines>*all = &world->all, &old = world->old;
        const auto questions = [&](const std::vector<FileLines>& files) {
            std::map<std::string, std::map<std::string, int>> found;  // macro -> file -> line
            for (const FileLines& f : files)
                for (const FileLines::Ask& ask : f.asks)
                    for (const std::string& name : ask.names)
                        if (macros.count(name)) found[name].try_emplace(f.path, ask.line);
            return found;
        };
        // A question that came to its file with this change is no part of this. It may have come with the #define.
        auto asking = questions(*all);
        auto asked = questions(old);
        for (auto& [name, files] : asking) {
            const auto& before = asked[name];
            std::erase_if(files, [&](const auto& f) { return find(after_, f.first) && !before.count(f.first); });
        }
        std::erase_if(asking, [](const auto& a) { return a.second.empty(); });
        if (asking.empty()) return;

        const IncludeGraph &before = *world->before, &after = *world->after;

        struct Reach {
            std::vector<char> had, mayHaveHad, has, mayHave;
        };
        std::map<std::pair<std::set<std::string>, std::set<std::string>>, Reach> known;  // many macros can go the same way
        const auto reachOf = [&](const Homes& homes, const std::string& asks) -> const Reach& {
            std::set<std::string> a, b;
            for (const auto& [path, line] : homes.was) a.insert(path);
            for (const auto& [path, line] : homes.now) b.insert(path);
            if (homes.usualWas.count(asks) && homes.usualNow.count(asks)) a.erase(asks), b.erase(asks);  // it asks whether others have it
            const auto [it, fresh] = known.try_emplace({a, b});
            if (fresh) it->second = {before.reading(a, true), before.reading(a, false), after.reading(b, true), after.reading(b, false)};
            return it->second;
        };
        // The first file that a compiler starts with, that reads the file with the question on both sides, and that lost the macro or got it.
        const auto changed = [&](const Reach& reach, const std::vector<char>* readBefore, const std::vector<char>* readNow) -> std::pair<const FileLines*, bool> {
            for (size_t i = 0; i < after.size(); ++i) {
                const auto k = before.find(after.file(i).path);
                if (!k || !after.isRoot(i) || (readNow && (!(*readNow)[i] || !(*readBefore)[*k]))) continue;
                if (reach.had[*k] && !reach.mayHave[i]) return {&after.file(i), false};
                if (reach.has[i] && !reach.mayHaveHad[*k]) return {&after.file(i), true};
            }
            return {nullptr, false};
        };
        std::map<std::string, std::pair<std::vector<char>, std::vector<char>>> readers;  // of a file with a question
        const auto answerFor = [&](const Homes& homes, const std::string& file) -> std::pair<const FileLines*, bool> {
            if (homes.usualNow.count(file) && !homes.usualWas.count(file)) return {nullptr, false};  // the question came with the #define
            const auto [it, fresh] = readers.try_emplace(file);
            if (fresh) it->second = {before.reading({file}, true), after.reading({file}, true)};
            return changed(reachOf(homes, file), &it->second.first, &it->second.second);
        };
        std::vector<std::string> names;
        for (const auto& [name, files] : asking) {
            const Homes& homes = macros.at(name);
            if (homes.usualNow.empty() && !changed(reachOf(homes, {}), nullptr, nullptr).first) continue;  // every file that had it has it
            if (std::any_of(files.begin(), files.end(), [&](const auto& f) { return answerFor(homes, f.first).first != nullptr; })) names.push_back(name);
        }
        if (names.empty()) return;
        // Files that did not change can define it too.
        if (const auto unchanged = repository_.withWords ? repository_.withWords(names) : std::nullopt)
            for (const UnchangedFile& f : *unchanged) {
                if (!f.isSource) continue;
                for (const Piece& p : readSource(f.path, f.text).pieces) {
                    if (p.kind != Kind::Define || std::find(names.begin(), names.end(), p.name) == names.end()) continue;
                    Homes& homes = macros[p.name];
                    homes.was.emplace(f.path, p.line);
                    homes.now.emplace(f.path, p.line);
                    if (isUsual(p)) homes.usualWas.insert(f.path), homes.usualNow.insert(f.path);
                }
            }
        std::map<std::string, std::vector<Finding>> found;  // one file can ask for many
        for (const std::string& name : names) {
            const Homes& homes = macros.at(name);
            const auto onlyIn = [](const std::map<std::string, int>& a, const std::map<std::string, int>& b) {
                const auto it = std::find_if(a.begin(), a.end(), [&](const auto& x) { return !b.count(x.first); });
                return it == a.end() ? *a.begin() : *it;
            };
            const auto [from, fromLine] = onlyIn(homes.was, homes.now);
            const auto [to, toLine] = onlyIn(homes.now, homes.was);
            for (const auto& [file, line] : asking.at(name)) {
                const auto [root, gets] = answerFor(homes, file);
                if (!root) continue;
                const std::string who = root->path == file ? "it" : root->path + ", which reads this file,";
                found[file].push_back({file + " asks for " + name + ", which went from " + from + " to " + to + ", and " + who + (gets ? " gets it only now" : " does not get it any more"), {from, fromLine}, {file, line}, {}});
            }
        }
        for (auto& [file, list] : found) {
            if (list.size() > 1) list[0].title += ". The same for " + std::to_string(list.size() - 1) + " more";
            out_.notes.push_back(std::move(list[0]));
        }
    }

    // The macros that the #if lines of a piece ask for, around it and in it. true: the value counts, and not only whether there is one.
    static void questionsOf(const Piece& p, std::map<std::string, bool>& names) {
        const auto read = [&](const std::string& text) {
            bool directive = false, whether = false;
            for (size_t i = 0; i < text.size();) {
                const char c = text[i];
                if (c == '#') directive = true;
                if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') {
                    ++i;
                    continue;
                }
                size_t end = i;
                while (end < text.size() && (std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_')) ++end;
                const std::string word = text.substr(i, end - i);
                const bool called = end < text.size() && text[end] == '(';
                i = end;
                if (directive) {
                    whether = word.ends_with("def");
                    directive = false;
                } else if (word == "defined") {
                    whether = true;
                } else if (!std::isdigit(static_cast<unsigned char>(word[0]))) {
                    if (whether) names.try_emplace(word, false);
                    else if (!called) names[word] = true;  // F(x) without F stops the compiler
                    whether = false;
                }
            }
        };
        read(p.condition);
        for (const int id : p.ids) {
            const std::string& t = textOf(id);
            if (t[0] == '#' && (t.rfind("#if", 0) == 0 || t.rfind("#elif", 0) == 0)) read(t);
        }
        if (p.kind == Kind::Define) names.erase(p.name);
    }

    // Code with #ifdef X in it goes to a file that does not get X, or gets another one. A compiler says nothing here either.
    void questionsOutOfReach() {
        struct Question {
            const Ref *was, *now;
            bool value = false;
        };
        std::map<std::pair<std::string, std::string>, std::map<std::string, Question>> asked;  // from, to -> macro
        std::set<std::string> all;
        for (const Ref& a : old_.refs) {
            if (a.partner < 0) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            if (a.piece->file == b.piece->file) continue;
            std::map<std::string, bool> names, still;
            questionsOf(*a.piece, names);
            if (names.empty()) continue;
            questionsOf(*b.piece, still);
            for (const auto& [name, value] : names) {
                if (!still.count(name) || name == a.file->guardName || name == b.file->guardName) continue;
                all.insert(name);
                Question& q = asked[{a.piece->file, b.piece->file}].try_emplace(name, Question{&a, &b}).first->second;
                q.value = q.value || value;
            }
        }
        if (all.empty() || !repository_.definitions) return;
        const World* world = readWorld();
        if (!world) return;
        const IncludeGraph &before = *world->before, &after = *world->after;

        struct Defined {
            std::map<std::string, std::vector<Definition>> was, now;  // file -> its lines
            bool helper = false;                         // #undef X   makes it one for a few lines
        };
        std::map<std::string, Defined> macros;
        const auto add = [&](const Definition& d, bool old, bool now) {
            Defined& m = macros[d.name];
            if (d.undefines) m.helper = true;
            const std::string written = templateOf(d.path), path = written.empty() ? d.path : written;
            if (old) m.was[path].push_back(d);
            if (now) m.now[path].push_back(d);
        };
        const auto touched = [&](const std::string& path) {
            return find(before_, path) || find(after_, path) || std::any_of(repository_.templates.begin(), repository_.templates.end(), [&](const auto& t) { return t.path == path; });
        };
        for (const Definition& d : repository_.definitions({all.begin(), all.end()})) add(d, !touched(d.path), true);
        for (const Repository::Template& t : repository_.templates)
            for (const Definition& d : definitionsOf(t.path, t.oldText.value_or("")))
                if (all.count(d.name)) add(d, true, false);
        for (const SourceFile& f : before_)
            for (const Definition& d : definitionsOf(f.path, f.text))
                if (all.count(d.name)) add(d, true, false);

        struct Reach {
            std::vector<char> sure, maybe;
        };
        std::map<std::pair<bool, std::set<std::string>>, Reach> known;
        const auto reach = [&](bool old, std::set<std::string> paths) -> const Reach& {
            const auto [it, fresh] = known.try_emplace({old, std::move(paths)});
            const IncludeGraph& graph = old ? before : after;
            if (fresh) it->second = {graph.reading(it->first.second, true), graph.reading(it->first.second, false)};
            return it->second;
        };
        const auto rootsOf = [&](bool old, const std::string& file, bool sure) {
            const IncludeGraph& graph = old ? before : after;
            const Reach& r = reach(old, {file});
            std::vector<size_t> roots;
            for (size_t i = 0; i < graph.size(); ++i)
                if ((sure ? r.sure : r.maybe)[i] && graph.isRoot(i)) roots.push_back(i);
            return roots;
        };
        const auto paths = [](const std::map<std::string, std::vector<Definition>>& some) {
            std::set<std::string> found;
            for (const auto& [path, lines] : some) found.insert(path);
            return found;
        };
        // The definitions that some of these files can have.
        const auto usable = [&](bool old, const std::map<std::string, std::vector<Definition>>& some, const std::vector<size_t>& roots, bool sure) {
            std::vector<const Definition*> found;
            for (const auto& [path, lines] : some) {
                const Reach& r = reach(old, {path});
                if (std::none_of(roots.begin(), roots.end(), [&](size_t i) { return (sure ? r.sure : r.maybe)[i]; })) continue;
                for (const Definition& d : lines) found.push_back(&d);
            }
            return found;
        };
        for (const auto& [files, questions] : asked) {
            const auto& [from, to] = files;
            const std::vector<size_t> oldRoots = rootsOf(true, from, true), anyOldRoots = rootsOf(true, from, false), newRoots = rootsOf(false, to, true);
            if (oldRoots.empty() || newRoots.empty()) continue;
            std::vector<Finding> found;
            for (const auto& [name, q] : questions) {
                const Defined& m = macros[name];
                if (m.was.empty() && m.now.empty() && (name.rfind("HAVE_", 0) == 0 || name.rfind("SIZEOF_", 0) == 0)) {
                    // Names that configure scripts write.
                    for (const std::string& path : world->unwritten) {
                        const Reach &was = reach(true, {path}), &now = reach(false, {path});
                        const auto root = std::find_if(newRoots.begin(), newRoots.end(), [&](size_t i) { return !now.maybe[i]; });
                        if (root == newRoots.end() || !std::all_of(oldRoots.begin(), oldRoots.end(), [&](size_t i) { return was.sure[i]; })) continue;
                        const std::string& reader = after.file(*root).path;
                        found.push_back({to + " asks for " + name + " now, which no file of the repository defines. " + path + " is not in it either, so the build may write it. " + from + " has it, " + reader + (reader == to ? "" : ", which reads this file,") + " does not", placeOf(*q.was), placeOf(*q.now), {}});
                        break;
                    }
                    continue;
                }
                if (m.helper || (m.was.empty() && m.now.empty())) continue;
                const Reach &was = reach(true, paths(m.was)), &now = reach(false, paths(m.now));
                const bool had = std::all_of(oldRoots.begin(), oldRoots.end(), [&](size_t i) { return was.sure[i]; });
                const bool mayHaveHad = std::any_of(anyOldRoots.begin(), anyOldRoots.end(), [&](size_t i) { return was.maybe[i]; });
                const auto first = [&](auto test) {
                    const auto own = after.find(to);
                    if (own && std::find(newRoots.begin(), newRoots.end(), *own) != newRoots.end() && test(*own)) return own;
                    const auto it = std::find_if(newRoots.begin(), newRoots.end(), test);
                    return it == newRoots.end() ? std::nullopt : std::optional(*it);
                };
                const auto source = [](const Definition& d, const std::string& file) { return d.path == file ? file + " defines" : file + " has from " + d.path; };
                const auto reader = [&](size_t root) { return after.file(root).path == to ? to : after.file(root).path + ", which reads this file,"; };
                const auto say = [&](std::string title, const Definition& d) { found.push_back({std::move(title), {d.path, d.line}, placeOf(*q.now), {}}); };
                if (had) {
                    const Definition& d = *usable(true, m.was, oldRoots, true).front();
                    if (const auto root = first([&](size_t i) { return !now.maybe[i]; })) {
                        say(to + " asks for " + name + " now, which " + source(d, from) + ". " + (m.now.empty() ? "No file defines it any more" : reader(*root) + " does not get it"), d);
                        continue;
                    }
                    if (!q.value) continue;
                    const auto other = first([&](size_t i) { return now.sure[i]; });
                    if (!other) continue;
                    const auto olds = usable(true, m.was, anyOldRoots, false), news = usable(false, m.now, {*other}, false);
                    const bool same = std::any_of(olds.begin(), olds.end(), [&](const Definition* x) { return std::any_of(news.begin(), news.end(), [&](const Definition* y) { return x->value == y->value; }); });
                    if (!same) say(to + " asks for the value of " + name + " now, which " + source(d, from) + ". " + reader(*other) + " has another one from " + news.front()->path, d);
                } else if (!mayHaveHad) {
                    const auto root = first([&](size_t i) { return now.sure[i]; });
                    if (!root) continue;
                    const Definition& d = *usable(false, m.now, {*root}, true).front();
                    say(to + " asks for " + name + " now, which " + from + " did not have. " + reader(*root) + " gets it from " + d.path, d);
                }
            }
            if (found.empty()) continue;
            if (found.size() > 1) found[0].title += ". The same for " + std::to_string(found.size() - 1) + " more";
            out_.notes.push_back(std::move(found[0]));
        }
    }

    // The first line that starts with #if or #elif and has the name, in a file that was not taken apart.
    static int lineThatAsks(const std::string& text, const std::string& name) {
        std::istringstream lines(text);
        int number = 1;
        for (std::string line; std::getline(lines, line); ++number) {
            const size_t mark = line.find_first_not_of(" \t");
            if (mark == std::string::npos || line[mark] != '#') continue;
            const size_t word = line.find_first_not_of(" \t", mark + 1);
            if (word != std::string::npos && (line.compare(word, 2, "if") == 0 || line.compare(word, 4, "elif") == 0) && hasName(line, name)) return number;
        }
        return 0;
    }

    // inline namespace a   became   namespace a, or the namespace has other attributes.
    void namespaceWords() {
        std::set<std::string> inlined;  // written so somewhere on the new side, which is enough for all other places
        for (const Ref& r : new_.refs)
            for (const Scope& scope : r.piece->scopes)
                if (scope.isInline) inlined.insert(scope.name);
        std::set<std::string> said;
        for (const Ref& a : old_.refs) {
            if (a.partner < 0) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            const auto spaces = [](const Piece& p) {
                std::vector<const Scope*> all;
                for (const Scope& scope : p.scopes)
                    if (scope.what == Scope::What::Namespace) all.push_back(&scope);
                return all;
            };
            const auto was = spaces(*a.piece), now = spaces(*b.piece);
            for (size_t i = 0; i < was.size() && was.size() == now.size(); ++i) {
                const Scope &x = *was[i], &y = *now[i];
                const bool plain = x.isInline == y.isInline || (x.isInline && inlined.count(x.name));
                if (x.name != y.name || (plain && x.words == y.words) || !said.insert(x.name).second) continue;
                out_.differences.push_back({"namespace " + x.name + (plain ? " has other words at its name" : y.isInline ? " is inline now" : " is no longer inline"), placeOf(a), placeOf(b), {}});
            }
        }
    }

    static std::string stands(const Piece& now, const Piece& was) {
        const auto name = [](const std::string& condition) { return condition.empty() ? "no #if" : "'" + condition + "'"; };
        return "stands under " + name(now.condition) + ", was under " + name(was.condition);
    }

    // Says so, and counts the pieces that only left an #if behind.
    std::string otherCondition(const Piece& p, const Piece& q) {
        if (const std::string left = leftBehind(p, q); !left.empty()) {
            auto& all = out_.leftConditions;
            auto it = std::find_if(all.begin(), all.end(), [&](const auto& x) { return x.condition == left && x.file == q.file; });
            if (it == all.end()) it = all.insert(all.end(), {left, q.file, 0, {}, {}});
            ++it->pieces;
        }
        return stands(q, p);
    }

    void findConditions() {
        for (Report::LeftCondition& left : out_.leftConditions)
            for (const Ref& r : new_.refs) {
                if (r.piece->kind != Kind::Include) continue;
                const std::vector<std::string> files = filesNamed(r.piece->file, includeName(r.piece->name));
                if (std::find(files.begin(), files.end(), left.file) == files.end()) continue;
                if ((" / " + r.piece->condition + " / ").find(" / " + left.condition + " / ") != std::string::npos) left.included.push_back(placeOf(r));
                else left.includedElse.push_back({placeOf(r), r.piece->condition});
            }
    }

    // How often the same piece stands in the same scope of the same file. Twice is never part of a move.
    using Crowd = std::unordered_map<Key, int>;
    static Key crowdKey(const Piece& p) { return p.file + "\n" + p.spaces() + "\n" + p.classes() + "\n" + p.condition + "\n" + tokenKey(p); }
    static Crowd crowdOf(const Side& side) {
        Crowd crowd;
        for (const Ref& ref : side.refs) ++crowd[crowdKey(*ref.piece)];
        return crowd;
    }

    Entities entitiesOf(const Side& side) {
        Entities all;
        for (const Ref& ref : side.refs) {
            if (!isFunction(*ref.piece)) continue;
            Entity& e = all[functionKey(*ref.piece)];
            const Piece& p = *ref.piece;
            auto extra = [&](const std::string& text) { e.extras[intern(text)] = text; };
            e.extras.insert(p.head.extras.begin(), p.head.extras.end());
            if (p.inClass()) extra("access " + p.access());
            if (linkedAsC(p) && !onlyC()) extra("extern \"C\"");
            e.conditions.insert(p.condition);
            if (p.kind == Kind::Function) e.defined.insert(p.condition);
            if (p.kind == Kind::Function && p.file.ends_with(".c")) e.inC = true;
        }
        return all;
    }

    // REGISTER(foo);   is a macro, and   Registrar r(foo);   makes an object when foo is no type. A second one is more code.
    static bool unclear(const Piece& p) {
        if (p.kind != Kind::Declaration || p.inClass() || std::find(p.head.linkage.begin(), p.head.linkage.end(), "extern") != p.head.linkage.end()) return false;
        const auto is = [](const Ids& ids, const char* word) { return ids.size() == 1 && textOf(ids[0]) == word; };
        if (p.head.type.empty() || is(p.head.templ, "template")) return true;  // template int f<int>(int);   makes code
        if (std::any_of(p.head.extras.begin(), p.head.extras.end(), [](const auto& extra) { return extra.second.find("alias") != std::string::npos; })) return true;  // and so does an alias
        if (is(p.head.type, "void") || !p.head.trail.empty() || p.head.params.empty()) return false;
        const bool plain = plainType(p.head.type);
        bool anyType = false;
        for (const Ids& param : p.head.params) {
            const Param looks = looksLike(param, plain);
            if (looks == Param::Value) return true;
            anyType = anyType || looks == Param::Type;
        }
        return !anyType;
    }

    // int, uint32_t, T* and T&: nobody makes an object with a life of its own from them.
    static bool plainType(const Ids& type) {
        const std::string& last = textOf(type.back());
        return kBuiltin.count(last) || last.ends_with("_t") || last == "*" || last == "&";
    }

    enum class Param { Type, Value, Either };

    // Between the brackets of   T name(...);   stand the parameters of a function or the values for an object.
    static Param looksLike(const Ids& param, bool plain) {
        static const std::unordered_set<std::string> typeWords = {"const", "volatile", "struct", "class", "union", "enum", "typename", "..."};
        static const std::unordered_set<std::string> values = {"nullptr", "true", "false", "this", "new", "sizeof", "alignof", "NULL"};
        if (param.empty()) return Param::Either;  // f(int a, );
        const std::string& first = textOf(param[0]);
        if (values.count(first) || (!isWord(first) && first != "::" && first != "..." && !(first == "[" && param.size() > 1 && textOf(param[1]) == "["))) return Param::Value;
        int depth = 0;  // in <>, () and []
        for (size_t i = 0; i < param.size(); ++i) {
            const std::string& s = textOf(param[i]);
            const std::string& next = i + 1 < param.size() ? textOf(param[i + 1]) : first;
            if (depth == 0 && (typeWords.count(s) || kBuiltin.count(s))) return Param::Type;
            if (depth == (s == ">" ? 1 : s == ">>" ? 2 : 0) && i + 1 < param.size() && (isWord(s) || s[0] == '>') && isWord(next)) return Param::Type;  // T name, T<int> name
            if (s == "(" && next == "*") return Param::Type;  // T (*name)(int)
            if (s == "<" || s == "(" || s == "[") ++depth;
            else if (s == ">" || s == ")" || s == "]") --depth;
            else if (s == ">>") depth -= 2;
            else if (depth == 0 && (s == "*" || s == "&" || s == "&&")) return i + 1 == param.size() || plain ? Param::Type : Param::Either;  // T* or a * b
            else if (depth == 0 && s != "::" && !isWord(s)) return Param::Value;
        }
        return Param::Either;
    }

    // extern "C" decides the name that other files see. A static function has none, and neither has a method.
    static bool linkedAsC(const Piece& p) {
        return languages(p).find("\"C\"") != std::string::npos && p.head.qualifier.empty() && std::find(p.head.linkage.begin(), p.head.linkage.end(), "static") == p.head.linkage.end();
    }

    // Whether a file that did not change declares this name inside of extern "C". Then all of its code links like that.
    // One question to git for all names, because a change can have thousands of them.
    bool declaredAsC(const Piece& p) const {
        const std::string name = p.kind == Kind::Variable ? p.name : join(p.head.name);
        if (!askedForC_ && repository_.withWords) {
            askedForC_ = true;
            if (auto files = repository_.withWords({"\"C\""}))
                for (UnchangedFile& f : *files)
                    if (f.isSource) withC_.push_back({std::move(f), std::nullopt});
        }
        for (auto& [f, names] : withC_) {
            if (f.text.find(p.kind == Kind::Variable ? p.name : textOf(p.head.name.back())) == std::string::npos) continue;
            if (!names) {
                names.emplace();
                for (const Piece& q : readSource(f.path, f.text).pieces) {
                    if ((q.kind != Kind::Function && q.kind != Kind::Variable && q.kind != Kind::Declaration) || languages(q).find("\"C\"") == std::string::npos) continue;
                    names->insert({q.kind, q.kind == Kind::Variable ? q.name : join(q.head.name)});
                }
            }
            if (names->count({p.kind, name}) || names->count({Kind::Declaration, name})) return true;
        }
        return false;
    }

    mutable bool askedForC_ = false;
    mutable std::vector<std::pair<UnchangedFile, std::optional<std::set<std::pair<Kind, std::string>>>>> withC_;

    // A declaration may appear or go when code moves. What the function is may not change.
    void compareEntities() {
        const Entities before = entitiesOf(old_);
        const Entities after = entitiesOf(new_);
        const Crowd oldCrowd = crowdOf(old_), newCrowd = crowdOf(new_);
        std::set<Key> reported;
        auto judge = [&](Ref& ref, const Entities& mine, const Entities& theirs, bool isNew) {
            const Piece& p = *ref.piece;
            if (!isFunction(p)) return;
            const Key key = functionKey(p);
            auto other = theirs.find(key);
            if (other == theirs.end()) return;  // stays a leftover
            const Entity& oldE = isNew ? other->second : mine.at(key);
            Entity newE = isNew ? mine.at(key) : other->second;
            // A function in a .c file got its line in a header that C++ may include too.
            if (oldE.inC && newE.inC && !oldE.extras.count(intern("extern \"C\""))) newE.extras.erase(intern("extern \"C\""));
            if (oldE.extras != newE.extras && reported.insert(key).second) {
                auto say = [&](const std::string& what) {
                    if (what.ends_with("'extern \"C\"'") && ((declaredInC(old_, p) && declaredInC(new_, p)) || declaredAsC(p))) return;
                    out_.differences.push_back({label(p) + what, isNew ? Place() : placeOf(ref), isNew ? placeOf(ref) : Place(), {}});
                };
                std::string wasAccess, nowAccess;
                for (const auto& [id, text] : oldE.extras) {
                    if (newE.extras.count(id)) continue;
                    if (text.rfind("access ", 0) == 0) wasAccess = text.substr(7);
                    else say(" lost '" + text + "'");
                }
                for (const auto& [id, text] : newE.extras) {
                    if (oldE.extras.count(id)) continue;
                    if (text.rfind("access ", 0) == 0) nowAccess = text.substr(7);
                    else say(" gained '" + text + "'");
                }
                if (!wasAccess.empty() && !nowAccess.empty()) say(" access changed from " + wasAccess + " to " + nowAccess);
                else if (!wasAccess.empty()) say(" is no longer declared in its class, where it was " + wasAccess);
                else if (!nowAccess.empty()) say(" is now declared in a class as " + nowAccess);
            }
            if (unclear(p) && (oldE.defined.empty() || newE.defined.empty())) return;
            if (p.kind == Kind::Declaration && ref.partner == -1 && (other->second.conditions.count(p.condition) || oldE.definedLike(newE)) && (isNew ? newCrowd : oldCrowd).at(crowdKey(p)) == 1) {
                ref.partner = kExplained;
                Finding x{label(p) + (isNew ? " added" : " removed"), {}, {}, {}};
                (isNew ? x.newAt : x.oldAt) = placeOf(ref);
                out_.adjusted.push_back(std::move(x));
            }
        };
        for (Ref& ref : old_.refs)
            if (ref.partner == -1 || headChanged(ref, new_)) judge(ref, before, after, false);
        for (Ref& ref : new_.refs)
            if (ref.partner == -1) judge(ref, after, before, true);
        otherwiseNamed(before, after, oldCrowd, newCrowd);
    }

    // A declaration came or went, and its parameters have other names than those of the function, which is on both sides.
    // Names that are gone do not matter. A new declaration may leave names out, but another name may be a slip.
    void otherwiseNamed(const Entities& before, const Entities& after, const Crowd& oldCrowd, const Crowd& newCrowd) {
        std::unordered_map<Key, std::vector<const Piece*>> functions[2];
        const auto nameOf = [&](const Piece& p) { return home(p) + "::" + join(p.head.name) + "/" + std::to_string(p.head.params.size()); };
        for (const bool isNew : {false, true})
            for (const Ref& r : (isNew ? new_ : old_).refs)
                if (isFunction(*r.piece)) functions[isNew][nameOf(*r.piece)].push_back(r.piece);
        for (const bool isNew : {false, true})
            for (Ref& ref : (isNew ? new_ : old_).refs) {
                const Piece& p = *ref.piece;
                if (ref.partner != -1 || p.kind != Kind::Declaration || !isFunction(p) || p.inClass() || (isNew ? newCrowd : oldCrowd).at(crowdKey(p)) > 1) continue;
                if (!isNew && writtenTwice(p)) {
                    ref.partner = kExplained;
                    out_.adjusted.push_back({label(p) + " removed, the function in the same file is enough", placeOf(ref), {}, {}});
                    continue;
                }
                const auto theirs = functions[!isNew].find(nameOf(p));
                if (theirs == functions[!isNew].end()) continue;
                std::set<std::string> known;  // defaults, macros and the like that the function had on the other side
                bool there = false;
                for (const Piece* q : theirs->second) {
                    if (!otherNames(p, *q, false) && functionKey(p) != functionKey(*q)) continue;
                    for (const auto& [id, text] : q->head.extras) known.insert(text);
                    if (languages(*q).find("\"C\"") != std::string::npos) known.insert("extern \"C\"");
                    if (q->kind != Kind::Function || (isNew && !namesNothingElse(p, *q))) continue;
                    const Key key = functionKey(*q);
                    const auto was = before.find(key), now = after.find(key);
                    there = there || (was != before.end() && now != after.end() && was->second.definedLike(now->second));
                }
                const bool sameWords = std::all_of(p.head.extras.begin(), p.head.extras.end(), [&](const auto& extra) { return known.count(extra.second) > 0; }) &&
                                       (languages(p).find("\"C\"") == std::string::npos || known.count("extern \"C\""));
                if (!there || !sameWords) continue;
                ref.partner = kExplained;
                Finding x{label(p) + (isNew ? " added" : " removed") + ", with other parameter names than the function", {}, {}, {}};
                (isNew ? x.newAt : x.oldAt) = placeOf(ref);
                out_.adjusted.push_back(std::move(x));
            }
    }

    // One name is one function in C. A compiler has compared this line with the function in the same .c file, however both are written.
    bool writtenTwice(const Piece& p) const {
        if (!p.file.ends_with(".c") || !p.scopes.empty()) return false;
        const auto body = [&](const Side& side, bool sameFile) {
            return std::any_of(side.refs.begin(), side.refs.end(), [&](const Ref& r) {
                const Piece& q = *r.piece;
                const auto has = [&](const auto& extra) { return q.head.extras.count(extra.first) > 0; };
                return q.kind == Kind::Function && q.head.name == p.head.name && (!sameFile || q.file == p.file) && std::all_of(p.head.extras.begin(), p.head.extras.end(), has);
            });
        };
        return body(old_, true) && body(new_, false);
    }

    static bool headChanged(const Ref& ref, const Side& other) {
        if (ref.partner < 0 || !ref.piece->head.ok) return false;
        const Piece& partner = *other.refs[static_cast<size_t>(ref.partner)].piece;
        return ref.piece->ids != partner.ids || (partner.kind == Kind::Function && languages(*ref.piece) != languages(partner));
    }

    // The first piece after a macro line in its scope that is not an #include, a #define or the like.
    static const Piece* codeAfter(const Ref& ref) {
        const auto& all = ref.file->pieces;
        for (int i = ref.piece->follower; i >= 0 && i < static_cast<int>(all.size()); ++i) {
            const Piece& p = all[static_cast<size_t>(i)];
            if (p.scopes.size() != ref.piece->scopes.size()) return nullptr;
            if (!preprocessor(p)) return &p;
        }
        return nullptr;
    }

    // An unknown macro line may belong to the code after it, so it has to stay in front of the same code.
    // A macro that also stands at the very end of a scope, or before a namespace, needs nothing after it.
    // So does one whose text ends with a bracket or a semicolon, like   #define DEFINE_FREE(T) void free_##T(T* p) { free(p); }
    void macroNeighbours() {
        std::unordered_set<int> whole;
        for (const Side* side : {&old_, &new_})
            for (const Ref& r : side->refs)
                if (r.piece->complete) whole.insert(r.piece->ids[0]);
        auto follower = [](const Ref& ref) -> const Piece* {
            return ref.piece->follower < 0 ? nullptr : &ref.file->pieces[static_cast<size_t>(ref.piece->follower)];
        };
        const auto stays = [&](const Ref& a, const Ref& b) {
            const Piece *x = follower(a), *y = follower(b);
            if ((!x && !y) || (x && y && x->ids == y->ids)) return true;
            // An #include that came or went in between does not separate the line from its code.
            const Piece *code = codeAfter(a), *now = codeAfter(b);
            return code && now && code->ids == now->ids;
        };
        const auto partnerOf = [&](const Ref& a) -> Ref& { return new_.refs[static_cast<size_t>(a.partner)]; };
        // Two equal lines in two files that both have a new path: each belongs to the one with the same code after it.
        std::unordered_map<Key, std::vector<size_t>> apart;
        for (size_t i = 0; i < old_.refs.size(); ++i) {
            const Ref& a = old_.refs[i];
            if (a.piece->kind == Kind::MacroLine && !a.piece->closes && a.partner >= 0 && !stays(a, partnerOf(a))) apart[a.piece->condition + "\n" + a.piece->spaces() + "\n" + tokenKey(*a.piece)].push_back(i);
        }
        for (const auto& [key, some] : apart)
            for (const size_t i : some)
                for (const size_t k : some) {
                    Ref &a = old_.refs[i], &other = old_.refs[k];
                    if (i == k || stays(a, partnerOf(a)) || stays(other, partnerOf(other)) || !stays(a, partnerOf(other))) continue;
                    std::swap(partnerOf(a).partner, partnerOf(other).partner);
                    std::swap(a.partner, other.partner);
                }
        std::vector<std::pair<int, Finding>> found;  // the macro, and what to say
        std::set<std::string> unknown;
        for (Ref& a : old_.refs) {
            if (a.piece->kind != Kind::MacroLine || a.piece->closes || a.partner < 0) continue;
            const Ref& b = partnerOf(a);
            if (stays(a, b)) continue;
            const Piece *x = follower(a), *y = follower(b);
            Finding finding{"macro line " + a.piece->name + " now stands before " + (y ? label(*y) : "nothing") + ", was before " + (x ? label(*x) : "nothing"), placeOf(a), placeOf(b), {}};
            if (!whole.count(a.piece->ids[0])) unknown.insert(textOf(a.piece->ids[0]));
            found.emplace_back(a.piece->ids[0], std::move(finding));
        }
        for (const std::string& name : endWithCode(unknown)) whole.insert(intern(name));
        for (auto& [macro, finding] : found) (whole.count(macro) ? out_.notes : out_.differences).push_back(std::move(finding));
    }

    // How the text of a #define line ends: "" for } and ;, the name of a macro for   ... NAME(x)   or   ... NAME,   and "?" for anything else.
    static std::string endOf(const std::string& define) {
        std::vector<std::string> words;
        for (const Token& token : lexDirective(define).tokens) words.push_back(token.text());
        size_t body = 3;  // # define NAME
        std::set<std::string> parameters;
        if (const size_t open = define.find_first_of(" (", 8); open != std::string::npos && define[open] == '(')
            for (; body < words.size() && words[body - 1] != ")"; ++body) parameters.insert(words[body]);
        if (words.size() <= body) return "?";
        size_t last = words.size() - 1;
        if (words[last] == "}" || words[last] == ";") return {};
        if (words[last] == ")") {
            for (int depth = 0; last > body; --last) {
                depth += words[last] == ")" ? 1 : words[last] == "(" ? -1 : 0;
                if (depth == 0) break;
            }
            if (last == body) return "?";
            --last;
        }
        const bool name = isWord(words[last]) && !parameters.count(words[last]) && (last == body || words[last - 1].back() != '#');
        return name ? words[last] : "?";
    }

    // The macros of these whose text ends with } or ; in each place that defines them, or with another macro of this kind.
    std::vector<std::string> endWithCode(const std::set<std::string>& names) const {
        if (names.empty() || !repository_.definitions || !repository_.text) return {};
        std::map<std::string, std::set<std::string>> ends;
        std::map<std::string, std::vector<std::string>> defines;  // path -> its #define lines
        std::set<std::string> next = names;
        for (int step = 0; step < 8 && !next.empty(); ++step) {
            for (const std::string& name : next) ends[name];
            std::set<std::string> files;
            for (const Definition& d : repository_.definitions({next.begin(), next.end()}))
                if (!d.undefines) files.insert(d.path);
            std::set<std::string> more;
            for (const std::string& path : files) {
                const auto [lines, fresh] = defines.try_emplace(path);
                const SourceFile* changed = fresh ? find(after_, path) : nullptr;
                if (fresh)
                    for (const Token& token : lex(changed ? changed->text : repository_.text(path)).tokens)
                        if (token.text().rfind("#define ", 0) == 0) lines->second.push_back(token.text());
                for (const std::string& line : lines->second) {
                    const std::string name = line.substr(8, line.find_first_of(" (", 8) - 8);
                    if (!next.count(name)) continue;
                    const std::string end = endOf(line);
                    ends[name].insert(end);
                    if (!end.empty() && end != "?" && !ends.count(end)) more.insert(end);
                }
            }
            next = std::move(more);
        }
        std::vector<std::string> all;
        const std::function<bool(const std::string&, int)> whole = [&](const std::string& name, int deep) {
            const auto it = ends.find(name);
            return deep < 8 && it != ends.end() && !it->second.empty() && std::all_of(it->second.begin(), it->second.end(), [&](const std::string& end) { return end.empty() || whole(end, deep + 1); });
        };
        std::copy_if(names.begin(), names.end(), std::back_inserter(all), [&](const std::string& name) { return whole(name, 0); });
        return all;
    }

    // Includes, using lines and forward declarations have to follow moved code. Only copies are accepted.
    void softLeftovers() {
        std::unordered_set<Key> oldSoft, newSoft;
        std::unordered_set<int> oldWords;
        std::unordered_set<Key> oldVars, newVars;
        for (const Ref& r : old_.refs) {
            oldSoft.insert(tokenKey(*r.piece));
            oldWords.insert(r.piece->ids.begin(), r.piece->ids.end());
            if (r.piece->kind == Kind::Variable) oldVars.insert(variableDeclKey(*r.piece));
        }
        for (const Ref& r : new_.refs) {
            newSoft.insert(tokenKey(*r.piece));
            if (r.piece->kind == Kind::Variable) newVars.insert(variableDeclKey(*r.piece));
        }

        std::unordered_set<std::string> lostCode;  // files that some code moved out of
        for (const Ref& r : old_.refs) {
            if (r.partner >= 0 && r.piece->kind != Kind::Include && new_.refs[static_cast<size_t>(r.partner)].piece->file != r.piece->file) lostCode.insert(r.piece->file);
            if (r.partner == -1 && counts(*r.piece)) lostCode.insert(r.piece->file);
        }

        includePaths();
        std::unordered_set<std::string> gotCode, gaveCode;
        std::unordered_map<std::string, std::unordered_set<std::string>> sources;  // file -> the old files its code came from
        std::unordered_map<std::string, std::unordered_set<std::string>> homes;    // file -> the namespaces its code stood in
        for (const Ref& r : new_.refs) {
            if (r.partner < 0 || !counts(*r.piece)) continue;
            const Piece& was = *old_.refs[static_cast<size_t>(r.partner)].piece;
            if (was.file == r.piece->file) continue;
            gotCode.insert(r.piece->file);
            gaveCode.insert(was.file);
            sources[r.piece->file].insert(was.file);
            homes[r.piece->file].insert(was.spaces());
        }
        std::unordered_set<std::string> gotLine;  // only a declaration of a function that is on both sides
        for (const Ref& r : new_.refs)
            if (r.partner == kExplained && r.piece->kind == Kind::Declaration) gotLine.insert(r.piece->file);
        auto concerned = [&](const std::string& file) { return gotCode.count(file) || gotLine.count(file) || lostCode.count(file) || !find(before_, file) || includesOneOf(before_, file, lostCode); };

        std::unordered_set<std::string> fresh;  // new files that code went to
        for (const std::string& file : gotCode)
            if (!find(before_, file)) fresh.insert(file);

        const Crowd oldCrowd = crowdOf(old_), newCrowd = crowdOf(new_);
        auto accept = [&](Ref& ref, bool isNew) {
            if ((isNew ? newCrowd : oldCrowd).at(crowdKey(*ref.piece)) > 1) {
                // One of two equal lines went. A second one that came is never part of a move.
                const bool module = ref.piece->name.rfind("@import ", 0) == 0;
                if (isNew && ref.piece->kind == Kind::Include && readOnce(*ref.piece)) {
                    ref.partner = kExplained;
                    out_.notes.push_back({label(*ref.piece) + " stands there more than once. The header has an include guard", {}, placeOf(ref), {}});
                    return;
                }
                if (const std::string name = includeName(ref.piece->name); isNew && isStandardHeader(name) && (ref.piece->name.back() == '>' || filesNamed(ref.piece->file, name).empty())) {
                    ref.partner = kExplained;
                    out_.adjusted.push_back({label(*ref.piece) + " stands there more than once, which means nothing for a header of the language", {}, placeOf(ref), {}});
                    return;
                }
                if (isNew && !ref.piece->leaves.empty() && gotCode.count(ref.piece->file)) {  // each class and function is compared with what this header does to it
                    ref.partner = kExplained;
                    out_.adjusted.push_back({label(*ref.piece) + " stands there once more, and it only switches a pragma", {}, placeOf(ref), {}});
                    return;
                }
                if (isNew || ref.piece->kind != Kind::Include || (!module && includeName(ref.piece->name).empty())) return;
                ref.partner = kExplained;
                if (module) out_.adjusted.push_back({label(*ref.piece) + " was there more than once", placeOf(ref), {}, {}});
                else out_.notes.push_back({label(*ref.piece) + " was there more than once. That matters when the file has no include guard", placeOf(ref), {}, {}});
                return;
            }
            ref.partner = kExplained;
            Finding x{label(*ref.piece) + (isNew ? " added" : " removed"), {}, {}, {}};
            (isNew ? x.newAt : x.oldAt) = placeOf(ref);
            out_.adjusted.push_back(std::move(x));
        };
        std::unordered_set<std::string> copies;  // lib/   when an old line has <lib/x.h> for src/deep/x.h
        const auto directory = [](const std::string& name) { return name.substr(0, name.rfind('/') + 1); };
        for (const Ref& r : old_.refs) {
            if (r.piece->kind != Kind::Include) continue;
            const std::string name = includeName(r.piece->name);
            if (name.find('/') == std::string::npos || copies.count(directory(name))) continue;
            const std::string from = copiedFrom(r.piece->file, name);
            const auto another = [&](const SourceFile& f) { return f.path != from && lastPartOf(f.path) == lastPartOf(from); };
            if (!from.empty() && std::none_of(before_.begin(), before_.end(), another)) copies.insert(directory(name));
        }
        const auto isThere = [&](const Piece& p) {
            const std::string name = includeName(p.name);
            return !filesNamed(p.file, name).empty() || writtenByBuild(name) || (copies.count(directory(name)) && !copiedFrom(p.file, name).empty());
        };
        std::string why;
        for (Ref& r : new_.refs) {
            if (r.partner != -1) continue;
            const Piece& p = *r.piece;
            if (p.kind == Kind::Include) {
                if (const Ref* same = samePlaceBefore(p, sources[p.file])) {
                    r.partner = kExplained;
                    out_.adjusted.push_back({label(p) + " is " + label(*same->piece) + " from another directory", placeOf(*same), placeOf(r), {}});
                } else if (!oldSoft.count(tokenKey(p)) && bringsCode(p)) {
                    r.partner = kExplained;
                    out_.differences.push_back({label(p) + " is new and brings the code of a file that did not change", {}, placeOf(r), {}});
                } else if (const Ref* outside = otherDirectoryBefore(p, sources[p.file], &why)) {
                    r.partner = kExplained;
                    if (Ref& was = old_.refs[static_cast<size_t>(outside - old_.refs.data())]; was.partner == -1 && was.piece->file == p.file) was.partner = kExplained;
                    out_.notes.push_back({label(p) + " was " + label(*outside->piece) + ". Neither is in the repository, " + (why[0] == 't' ? "but " : "and ") + why, placeOf(*outside), placeOf(r), {}});
                } else if (const Ref* other = otherHeaderBefore(p, sources[p.file])) {
                    out_.differences.push_back({label(p) + " is another file than " + label(*other->piece), placeOf(*other), placeOf(r), {}});
                    r.partner = kExplained;
                } else if (const Ref* only = oldSoft.count(tokenKey(p)) ? onlyUnderIf(p) : nullptr) {
                    r.partner = kExplained;
                    (knownInclude(p) || !filesNamed(p.file, includeName(p.name)).empty() ? out_.notes : out_.differences).push_back({label(p) + " " + stands(p, *only->piece), placeOf(*only), placeOf(r), {}});
                } else if (oldSoft.count(tokenKey(p)) || knownInclude(p)) {
                    accept(r, true);
                } else if (Ref* twin = otherFileBefore(p)) {
                    out_.differences.push_back({label(p) + " is another file than " + label(*twin->piece), placeOf(*twin), placeOf(r), {}});
                    r.partner = twin->partner = kExplained;
                } else if (gotCode.count(p.file) && readsNdebug(p)) {
                    r.partner = kExplained;
                    out_.notes.push_back({label(p) + " is new here, assert depends on NDEBUG", {}, placeOf(r), {}});
                } else if (const Piece* was = sources.count(p.file) ? generatedBefore(p, sources.at(p.file)) : nullptr) {
                    r.partner = kExplained;
                    out_.notes.push_back({label(p) + " was " + label(*was) + ". Neither is in the repository, so a tool may write it", {was->file, was->line}, placeOf(r), {}});
                } else if (concerned(p.file)) {
                    std::optional<bool> known = isThere(p) || namesNewFile(includeName(p.name));
                    if (!*known && repository_.includedBefore) known = repository_.includedBefore(p.name);
                    if (known && !*known && newCrowd.at(crowdKey(p)) == 1) {
                        const std::string library = libraryOf(includeName(p.name));
                        const bool system = isPosixHeader(includeName(p.name));
                        if (!system && inOwnDirectory(p)) {
                            r.partner = kExplained;
                            const std::string name = includeName(p.name);
                            out_.differences.push_back({label(p) + " was in none of the old files. The repository has the other headers of " + directory(name) + " and not this one", {}, placeOf(r), {}});
                            continue;
                        }
                        if (!system && (library.empty() || !repository_.libraryBefore || !repository_.libraryBefore(library))) continue;
                        r.partner = kExplained;
                        out_.notes.push_back({label(p) + " was in none of the old files, " + (system ? "it is a header of the system" : "but other headers of " + (library == "Q" ? "Qt" : library) + " were. What it brings is not checked"), {}, placeOf(r), {}});
                        continue;
                    }
                    if (known && (!*known || newCrowd.at(crowdKey(p)) > 1)) continue;
                    r.partner = kExplained;
                    if (known) {
                        out_.notes.push_back({label(p) + " was in none of the old files, what it brings is not checked", {}, placeOf(r), {}});
                    } else {
                        ++out_.notLookedUp;
                        out_.differences.push_back({label(p) + " was in none of the old files, and a partial clone cannot tell whether unchanged files use it", {}, placeOf(r), {}});
                    }
                } else if (!gaveCode.empty() && newCrowd.at(crowdKey(p)) == 1 && isThere(p)) {
                    r.partner = kExplained;
                    out_.notes.push_back({label(p) + " is new in " + p.file + ", where no code came or went. What it brings is not checked", {}, placeOf(r), {}});
                }
                continue;
            }
            if (copyOf(p, old_) && !changesMeaning(r, true)) accept(r, true);
            if (p.kind == Kind::Define && macroFollows(r, oldSoft, gotCode)) {
                if (!isMainFile(p.file)) {
                    r.partner = kExplained;
                    out_.notes.push_back({label(p) + " is copied into a file that others include", {}, placeOf(r), {}});
                } else {
                    accept(r, true);
                }
            }
            if (r.partner == -1 && lostCode.count(p.file) && onlyForwards(p)) {
                r.partner = kExplained;
                out_.notes.push_back({label(p) + " is new in a header that only includes others now. With -Werror it stops the build", {}, placeOf(r), {}});
            }
            if (r.partner == -1 && stopsBuild(p) && gotCode.count(p.file) && !find(before_, p.file) && newCrowd.at(crowdKey(p)) == 1 && sameLine(p)) {
                r.partner = kExplained;
                out_.notes.push_back({label(p) + " is copied into a new file, so that one stops the build too", {}, placeOf(r), {}});
            }
            if (p.kind == Kind::Directive && p.name.rfind("#undef ", 0) == 0 && !find(before_, p.file) && newCrowd.at(crowdKey(p)) == 1 && endsDefine(p)) accept(r, true);
            if (gotCode.count(p.file) && framing(p) && oldSoft.count(tokenKey(p))) accept(r, true);
            if (r.partner == -1 && saysExternC(p) && !find(before_, p.file) && (gotCode.count(p.file) || gotLine.count(p.file)) && onlyDeclaresForC(p.file)) {
                r.partner = kExplained;
                out_.adjusted.push_back({label(p) + " means extern \"C\", and the functions in this header are in .c files", {}, placeOf(r), {}});
            }
            if (declares(p) && newCrowd.at(crowdKey(p)) == 1) {
                r.partner = kExplained;
                out_.notes.push_back({label(p) + " is new, and the line that defines it is on both sides", {}, placeOf(r), {}});
            }
            if (r.partner == -1 && gotCode.count(p.file) && !find(before_, p.file) && startsFile(p, newCrowd)) {
                r.partner = kExplained;
                out_.notes.push_back({label(p) + " is copied to the top of a new file", {}, placeOf(r), {}});
            }
            // using namespace N; in a source file whose code stood inside N before
            if (!p.opened.empty() && p.scopes.empty() && isMainFile(p.file) && homes.count(p.file)) {
                const auto& was = homes.at(p.file);
                if (std::any_of(was.begin(), was.end(), [&](const std::string& space) { return ("::" + space + "::").find("::" + p.opened + "::") != std::string::npos; })) accept(r, true);
            }
            // Each program has a main of its own.
            if (p.kind == Kind::Function && p.name == "main" && p.scopes.empty() && gotCode.count(p.file) && !find(before_, p.file) && oldSoft.count(tokenKey(p)) && newCrowd.at(crowdKey(p)) == 1) {
                r.partner = kExplained;
                out_.notes.push_back({"function main is copied, so the new file is a program of its own", {}, placeOf(r), {}});
            }
            if (r.partner == -1 && gotCode.count(p.file) && !find(before_, p.file) && endsProgram(p) && newCrowd.at(crowdKey(p)) == 1 && sameLine(p)) {
                r.partner = kExplained;
                out_.notes.push_back({label(p) + " is copied to the end of a new file. By its name it is a main, so the file is a program of its own", {}, placeOf(r), {}});
            }
            if (p.kind == Kind::ForwardClass && namesOnlyAClass(p) && oldWords.count(intern(p.name))) accept(r, true);
            if (p.kind == Kind::Variable && hasWord(p, "extern") && !hasWord(p, "=") && oldVars.count(variableDeclKey(p))) accept(r, true);
        }
        for (Ref& r : new_.refs)
            if (r.partner == -1 && r.piece->kind == Kind::Directive && r.piece->name.rfind("#undef ", 0) == 0 && gotCode.count(r.piece->file) && isMainFile(r.piece->file) && !find(before_, r.piece->file) && startsDefine(r)) accept(r, true);
        // Lines that only switch warnings go with the code, or stay around the rest of it.
        for (const bool isNew : {true, false})
            for (Ref& r : (isNew ? new_ : old_).refs) {
                if (r.partner != -1 || !switchesWarnings(*r.piece) || !(isNew ? gotCode : gaveCode).count(r.piece->file) || !(isNew ? oldSoft : newSoft).count(tokenKey(*r.piece))) continue;
                r.partner = kExplained;
                Finding x{label(*r.piece) + (isNew ? " added" : " removed"), {}, {}, {}};
                (isNew ? x.newAt : x.oldAt) = placeOf(r);
                out_.adjusted.push_back(std::move(x));
            }
        std::set<std::string> emptied;
        for (Ref& r : old_.refs) {
            if (r.partner != -1) continue;
            const Piece& p = *r.piece;
            if (p.kind == Kind::ForwardClass && (!p.inClass() || namesOnlyAClass(p))) accept(r, false);
            if (p.kind == Kind::Include) {
                if (lostCode.count(p.file) || newSoft.count(tokenKey(p)) || knownInclude(p)) {
                    accept(r, false);
                } else if (find(after_, p.file) && (!gaveCode.empty() || concerned(p.file) || includesOneOf(after_, p.file, fresh))) {
                    r.partner = kExplained;
                    out_.notes.push_back({label(p) + " is gone, what it brought is not checked", placeOf(r), {}, {}});
                } else if (onlyIncluded(p.file)) {
                    r.partner = kExplained;
                    if (emptied.insert(p.file).second) out_.notes.push_back({p.file + " is gone. It had nothing but includes", placeOf(r), {}, {}});
                }
            }
            if (gaveCode.count(p.file) && unusedName(p)) accept(r, false);
            if (copyOf(p, new_) && !changesMeaning(r, false)) accept(r, false);
            if (p.kind == Kind::Directive && p.name.rfind("#undef ", 0) == 0) undefLeft(r);
            if (framing(p) && !find(after_, p.file) && newSoft.count(tokenKey(p))) accept(r, false);
            if (p.kind == Kind::Variable && hasWord(p, "extern") && !hasWord(p, "=") && newVars.count(variableDeclKey(p))) accept(r, false);
        }
    }

    // QT_BEGIN_NAMESPACE and its relatives, but not the macros that belong to one class or namespace.
    static bool framing(const Piece& p) {
        const std::string& word = textOf(p.ids[0]);
        return p.alone && word != "Q_OBJECT" && word != "Q_GADGET" && word != "Q_NAMESPACE";
    }

    // The C library and GLib have these macros. Others with such a name can mean more.
    static bool saysExternC(const Piece& p) {
        static const std::unordered_set<std::string> known = {"__BEGIN_DECLS", "__END_DECLS", "G_BEGIN_DECLS", "G_END_DECLS"};
        return p.kind == Kind::MacroLine && p.ids.size() == 1 && known.count(textOf(p.ids[0])) > 0;
    }

    // A header where extern "C" changes nothing: each function that it declares is in a .c file, and it has as many beginnings as ends.
    bool onlyDeclaresForC(const std::string& path) const {
        const SourceFile* header = find(after_, path);
        if (!header || isMainFile(path)) return false;
        std::set<std::string> inC;
        for (const Ref& r : new_.refs)
            if (r.piece->kind == Kind::Function && r.piece->file.ends_with(".c")) inC.insert(r.piece->name);
        int open = 0;
        for (const Piece& p : header->pieces) {
            if (saysExternC(p)) {
                open += textOf(p.ids[0]).find("BEGIN") != std::string::npos ? 1 : -1;
                if (open < 0 || open > 1 || !p.condition.empty()) return false;
            }
            const bool code = p.kind == Kind::Function || p.kind == Kind::Variable || p.kind == Kind::Other || p.kind == Kind::Declaration;
            if (code && !p.inClass() && (p.kind != Kind::Declaration || !inC.count(p.name))) return false;
        }
        return open == 0;
    }

    // The other side has the same using line, under no #if that this one does not have. In a class such a line is a member.
    static bool copyOf(const Piece& p, const Side& other) {
        if (p.kind != Kind::Using || p.inClass()) return false;
        return std::any_of(other.refs.begin(), other.refs.end(), [&](const Ref& r) {
            const std::string& condition = r.piece->condition;
            return r.piece->kind == p.kind && r.piece->ids == p.ids && !r.piece->inClass() && (condition.empty() || (p.condition + " / ").rfind(condition + " / ", 0) == 0);
        });
    }

    // The line can give a name in the code that stayed in this file another meaning: abs(x) with and without  using std::abs;   Then it gets a note.
    bool changesMeaning(Ref& r, bool isNew) {
        const Piece& p = *r.piece;
        const Side& side = isNew ? new_ : old_;
        const Side& other = isNew ? old_ : new_;
        const std::string name = nameOfUsing(p);
        const bool still = std::any_of(other.refs.begin(), other.refs.end(), [&](const Ref& q) { return q.piece->file == p.file && q.piece->ids == p.ids; });
        const bool matters = !still && std::any_of(side.refs.begin(), side.refs.end(), [&](const Ref& q) {
            const bool stayed = q.partner >= 0 && q.piece->file == p.file && other.refs[static_cast<size_t>(q.partner)].piece->file == p.file;
            return stayed && !preprocessor(*q.piece) && q.piece->kind != Kind::Using && (name.empty() || uses(*q.piece, name));
        });
        if (!matters) return false;
        r.partner = kExplained;
        const std::string what = label(p) + (isNew ? " is new" : " is gone") + ", and code that stayed in " + p.file + (name.empty() ? " may find other names now" : " uses " + name);
        out_.notes.push_back({what, isNew ? Place{} : placeOf(r), isNew ? placeOf(r) : Place{}, {}});
        return true;
    }

    // X in  using a::X;  using X = int;  namespace X = a;  and  typedef int X;   Nothing for  using namespace a;  and for lines that are harder to read.
    static std::string nameOfUsing(const Piece& p) {
        const size_t n = p.ids.size();
        if (n < 4) return {};
        if (hasWord(p, "=")) return textOf(p.ids[1]);
        if (hasWord(p, "namespace") || hasWord(p, "(") || hasWord(p, "[")) return {};
        int depth = 0;
        for (const int id : p.ids) {
            const std::string& s = textOf(id);
            depth += s == "<" ? 1 : s == ">" ? -1 : s == ">>" ? -2 : 0;
            if (s == "," && depth == 0) return {};  // two names
        }
        return textOf(p.ids[n - 2]);
    }

    // class X;   says nothing new. Inside A it is another class than ::X, unless A::X itself is on both sides.
    // The same in a namespace, where code on the same side has to use the name from inside or as space::X.
    bool namesOnlyAClass(const Piece& p) const {
        if (!p.inClass()) return namesOneInItsSpace(p);
        const auto on = [&](const Side& side) {
            return std::any_of(side.refs.begin(), side.refs.end(), [&](const Ref& r) {
                const Piece& q = *r.piece;
                return q.kind == Kind::Class && q.spaces() == p.spaces() && (q.inClass() ? q.classes() + "::" + q.name : q.name) == p.classes() + "::" + p.name;
            });
        };
        return on(old_) && on(new_);
    }

    bool namesOneInItsSpace(const Piece& p) const {
        const std::string space = p.spaces();
        const int word = intern(p.name), last = intern(space.substr(space.rfind(':') + 1)), colons = intern("::");
        bool elsewhere = false, used = false;
        for (const Ref& r : old_.refs) {
            const Piece& q = *r.piece;
            if (!q.inClass() && q.name == p.name && (q.kind == Kind::Class || q.kind == Kind::ForwardClass) && &q != &p) {
                if (q.spaces() == space) return true;
                elsewhere = true;
            }
            if (space.empty() || q.spaces() == space || q.spaces().rfind(space + "::", 0) == 0) {
                used = used || std::find(q.ids.begin(), q.ids.end(), word) != q.ids.end();
            } else {
                for (size_t i = 2; i < q.ids.size() && !used; ++i) used = q.ids[i] == word && q.ids[i - 1] == colons && q.ids[i - 2] == last;
            }
        }
        return used && !elsewhere;
    }

    // The old side had this line under the same #if.
    bool sameLine(const Piece& p) const {
        return std::any_of(old_.refs.begin(), old_.refs.end(), [&](const Ref& r) { return r.piece->kind == p.kind && r.piece->ids == p.ids && r.piece->condition == p.condition; });
    }

    // #undef X further down in a file that has a #define X from the old side.
    static bool switchesWarnings(const Piece& p) {
        if (p.kind != Kind::Directive) return false;
        return std::any_of(kWarnings.begin(), kWarnings.end(), [&](const char* start) { return p.name.rfind(start, 0) == 0; });
    }

    // #undef X   in front of the copied   #define X
    bool startsDefine(const Ref& ref) const {
        const std::string name = ref.piece->name.substr(7);
        const std::vector<Piece>& all = ref.file->pieces;
        for (const Piece* p = ref.piece + 1; p < all.data() + all.size() && preprocessor(*p); ++p)
            if (p->kind == Kind::Define && p->name == name) return p->condition == ref.piece->condition && new_.refs[static_cast<size_t>(new_.index.at(p))].partner != -1;
        return false;
    }

    bool endsDefine(const Piece& p) const {
        const std::string name = p.name.substr(7);
        return std::any_of(new_.refs.begin(), new_.refs.end(), [&](const Ref& r) {
            return r.piece->file == p.file && r.piece->kind == Kind::Define && r.piece->name == name && r.piece->line < p.line && r.piece->condition == p.condition && r.partner != -1;
        });
    }

    // using a::X;   in a source file that no longer has the name X
    bool unusedName(const Piece& p) const {
        const size_t n = p.ids.size();
        if (p.kind != Kind::Using || !p.opened.empty() || !isMainFile(p.file) || p.inClass() || n < 5 || textOf(p.ids[0]) != "using" || textOf(p.ids[n - 3]) != "::" || hasWord(p, "=")) return false;
        const std::string& name = textOf(p.ids[n - 2]);
        return std::none_of(new_.refs.begin(), new_.refs.end(), [&](const Ref& r) { return r.piece->file == p.file && uses(*r.piece, name); });
    }

    // DECLARE_X(a) when DEFINE_X(a) or DEFINE_X(a, b) stands on both sides. It is an extern line in a macro.
    bool declares(const Piece& p) const {
        const std::string& word = textOf(p.ids[0]);
        const size_t at = word.find("DECLARE");
        if (at == std::string::npos || p.inClass() || (at > 0 && word[at - 1] != '_') || (at + 7 < word.size() && word[at + 7] != '_') || p.ids.size() < 4 || textOf(p.ids[1]) != "(") return false;
        const int defines = intern(word.substr(0, at) + "DEFINE" + word.substr(at + 7));
        size_t end = p.ids.size() - 1;
        if (textOf(p.ids[end]) == ";") --end;
        if (textOf(p.ids[end]) != ")") return false;
        const auto on = [&](const Side& side) {
            return std::any_of(side.refs.begin(), side.refs.end(), [&](const Ref& r) {
                const Ids& ids = r.piece->ids;
                return ids[0] == defines && ids.size() > end && std::equal(p.ids.begin() + 1, p.ids.begin() + static_cast<std::ptrdiff_t>(end), ids.begin() + 1) &&
                       (textOf(ids[end]) == "," || textOf(ids[end]) == ")");
            });
        };
        return on(old_) && on(new_);
    }

    // #warning "this header has moved" in an old header that has nothing left but includes. X_DEPRECATED_HEADER("...") is a macro for that.
    bool onlyForwards(const Piece& p) const {
        const auto speaks = [](const Piece& q) {
            if (q.name.rfind("#warning ", 0) == 0 || q.name.rfind("#pragma message", 0) == 0) return true;
            const std::string& word = textOf(q.ids[0]);
            return (q.ids.size() == 4 || (q.ids.size() == 5 && textOf(q.ids[4]) == ";")) && word.find("DEPRECAT") != std::string::npos && textOf(q.ids[1]) == "(" && textOf(q.ids[2])[0] == '"';
        };
        if (!speaks(p) || !isHeader(p.file) || !find(before_, p.file)) return false;
        const auto& all = find(after_, p.file)->pieces;
        return std::all_of(all.begin(), all.end(), [&](const Piece& q) { return q.kind == Kind::Include || speaks(q); }) &&
               std::any_of(all.begin(), all.end(), [](const Piece& q) { return q.kind == Kind::Include; });
    }

    // #error, or  static_assert(false, "...")
    static bool stopsBuild(const Piece& p) {
        if (p.kind == Kind::Directive) return p.name.rfind("#error", 0) == 0;
        const auto is = [&](size_t i, const char* word) { return i < p.ids.size() && textOf(p.ids[i]) == word; };
        return !p.inClass() && (is(0, "static_assert") || is(0, "_Static_assert")) && is(1, "(") && (is(2, "false") || is(2, "0")) && (is(3, ",") || is(3, ")"));
    }

    // The same #define line in a second file that received code. Nothing that was there before may use the name.
    bool macroFollows(const Ref& ref, const std::unordered_set<Key>& oldSoft, const std::unordered_set<std::string>& gotCode) const {
        const Piece& p = *ref.piece;
        if (!gotCode.count(p.file) || !oldSoft.count(tokenKey(p))) return false;
        const auto same = [&](const Ref& r) { return r.piece->kind == Kind::Define && r.piece->ids == p.ids && r.piece->condition == p.condition; };
        if (std::none_of(old_.refs.begin(), old_.refs.end(), same)) return false;
        for (const Ref& r : new_.refs) {
            if (r.piece == ref.piece || r.piece->file != p.file) continue;
            if (r.piece->kind == Kind::Define && r.piece->name == p.name) {
                if (r.piece->condition == p.condition || !sameLine(*r.piece) || (r.partner >= 0 && old_.refs[static_cast<size_t>(r.partner)].piece->file == p.file)) return false;
                continue;  // the other branch of the #if, a copy as well
            }
            const bool stayed = r.partner >= 0 && old_.refs[static_cast<size_t>(r.partner)].piece->file == p.file;
            if (stayed && uses(*r.piece, p.name)) return false;
        }
        return true;
    }

    // A line like TRACE_MODULE(x) or #pragma x before all code of a file, and an old file had the same line.
    // Further down it could be a second registration of something.
    bool startsFile(const Piece& p, const Crowd& crowd) const {
        const bool pragma = p.kind == Kind::Directive && p.name.rfind("#pragma ", 0) == 0 && p.name.rfind("#pragma pack", 0) != 0;
        if ((!pragma && p.kind != Kind::MacroLine && !callsMacro(p)) || p.inClass() || crowd.at(crowdKey(p)) > 1) return false;
        if (std::none_of(old_.refs.begin(), old_.refs.end(), [&](const Ref& r) { return r.piece->kind == p.kind && r.piece->ids == p.ids && r.piece->condition == p.condition && !r.piece->inClass(); })) return false;
        for (const Piece& q : find(after_, p.file)->pieces) {
            if (&q == &p) return true;
            const bool frame = preprocessor(q) || q.kind == Kind::Using || q.kind == Kind::ForwardClass || q.kind == Kind::MacroLine || callsMacro(q);
            if (!frame) return false;
        }
        return false;
    }

    // DEFINE_TEST_MAIN(LOG_DEBUG);   QTEST_MAIN(T)   TEST_HARNESS_MAIN   as the last code of a source file that has no other main.
    bool endsProgram(const Piece& p) const {
        const std::string& word = textOf(p.ids[0]);
        if (!isShouting(word) || ("_" + word + "_").find("_MAIN_") == std::string::npos || !p.scopes.empty() || !isMainFile(p.file)) return false;
        size_t end = p.ids.size();
        if (textOf(p.ids[end - 1]) == ";") --end;
        int depth = 0;
        for (size_t i = 1; i < end; ++i) {  // the name and one pair of brackets
            const std::string& s = textOf(p.ids[i]);
            if (s == "(") ++depth;
            if (depth == 0 || (s == ")" && --depth == 0 && i + 1 != end)) return false;
        }
        const auto& all = find(after_, p.file)->pieces;
        const auto isMain = [](const Piece& q) { return q.kind == Kind::Function && q.name == "main"; };
        return std::none_of(all.begin(), all.end(), isMain) && std::all_of(all.begin() + (&p - all.data()) + 1, all.end(), [](const Piece& q) { return preprocessor(q); });
    }

    // The old #include that this one stands for, when both name a generated file and the code went from one file to the other.
    const Piece* generatedBefore(const Piece& p, const std::unordered_set<std::string>& from) const {
        for (const Ref& r : old_.refs)
            if (r.piece->kind == Kind::Include && from.count(r.piece->file) && generated(*r.piece, includeName(r.piece->name), p, includeName(p.name))) return r.piece;
        return nullptr;
    }

    // "one/ops.inc" and "two/ops.inc", and the repository has neither: a build step writes such files.
    bool generated(const Piece& oldPiece, const std::string& oldName, const Piece& newPiece, const std::string& newName) const {
        if (oldPiece.file == newPiece.file || !newName.ends_with(".inc") || oldName.substr(oldName.rfind('/') + 1) != newName.substr(newName.rfind('/') + 1)) return false;
        if (!filesNamed(oldPiece.file, oldName).empty() || !filesNamed(newPiece.file, newName).empty()) return false;
        const auto was = [&](const std::string& name) { return std::any_of(before_.begin(), before_.end(), [&](const SourceFile& f) { return canMean(name, f.path); }); };
        return !was(oldName) && !was(newName);
    }

    static bool uses(const Piece& p, const std::string& name) {
        return std::any_of(p.ids.begin(), p.ids.end(), [&](int id) {
            const std::string& s = textOf(id);
            if (s == name) return true;
            if (!isDirective(s)) return false;
            const auto part = [](char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
            for (size_t at = s.find(name); at != std::string::npos; at = s.find(name, at + 1))
                if (!part(s[at - 1]) && (at + name.size() == s.size() || !part(s[at + name.size()]))) return true;
            return false;
        });
    }

    // #undef X is gone from a file that no longer has X, because #define X went to another file.
    void undefLeft(Ref& ref) {
        const Piece& p = *ref.piece;
        const std::string name = p.name.substr(7);
        const Piece* to = nullptr;
        for (const Ref& r : old_.refs) {
            if (r.piece->file != p.file || r.piece->kind != Kind::Define || r.piece->name != name) continue;
            if (r.partner < 0) return;
            to = new_.refs[static_cast<size_t>(r.partner)].piece;
            if (to->file == p.file) return;
        }
        if (!to) return;
        for (const Ref& r : new_.refs)
            if (r.piece->file == p.file && uses(*r.piece, name)) return;
        ref.partner = kExplained;
        out_.notes.push_back({label(p) + " is gone, so macro " + name + " stays defined to the end of " + to->file, placeOf(ref), {to->file, to->line}, {}});
    }

    // <Module/x.h> for a new src/module/x.h: the build puts it there under another path.
    bool namesNewFile(const std::string& name) const {
        const std::string last = name.substr(name.rfind('/') + 1);
        return std::any_of(after_.begin(), after_.end(), [&](const SourceFile& f) { return pathEndsWith(f.path, last) && !find(before_, f.path); });
    }

    // config.h, when the repository has a config.h.in.
    bool writtenByBuild(const std::string& name) const {
        return !name.empty() && repository_.files && std::any_of(std::begin(kTemplates), std::end(kTemplates), [&](const char* end) { return !repository_.files(name + end).empty(); });
    }

    // A header with nothing but includes says nothing when nobody has it any more. A source file like that was compiled.
    bool onlyIncluded(const std::string& path) const {
        const SourceFile* was = isMainFile(path) || find(after_, path) ? nullptr : find(before_, path);
        return was && was->error.empty() && std::all_of(was->pieces.begin(), was->pieces.end(), [](const Piece& p) { return p.kind == Kind::Include || p.name == "#pragma once"; });
    }

    // "lib/new.h", when lib/ is a directory of the repository and all other headers that anybody includes from it are there.
    bool inOwnDirectory(const Piece& p) const {
        const std::string name = includeName(p.name), directory = name.substr(0, name.rfind('/') + 1);
        return !directory.empty() && directory[0] != '/' && directory[0] != '.' && repository_.ownDirectory && repository_.ownDirectory(directory);
    }

    // <boost/a.hpp> is of   boost/,   <QString> of   Q   and "x.h" of nothing.
    static std::string libraryOf(const std::string& name) {
        const size_t slash = name.find('/');
        if (slash != std::string::npos) return slash == 0 || name[0] == '.' ? std::string() : name.substr(0, slash + 1);
        return name.size() > 1 && name[0] == 'Q' && std::isupper(static_cast<unsigned char>(name[1])) ? "Q" : std::string();
    }

    // Does this file include one of these files, on this side?
    bool includesOneOf(const std::vector<SourceFile>& side, const std::string& file, const std::unordered_set<std::string>& targets) const {
        const SourceFile* was = find(side, file);
        if (!was) return false;
        for (const Piece& p : was->pieces) {
            if (p.kind != Kind::Include) continue;
            const std::string name = includeName(p.name);
            if (std::any_of(targets.begin(), targets.end(), [&](const std::string& target) { return canMean(name, target); })) return true;
            if (const std::string only = copiedFrom(p.file, name); !only.empty() && targets.count(only)) return true;
        }
        return false;
    }

    // <lib/x.h> can be src/deep/x.h when a build step copies the headers. Only when no file has the whole name, and one has its last part.
    std::string copiedFrom(const std::string& from, const std::string& name) const {
        if (name.find('/') == std::string::npos || !filesNamed(from, name).empty()) return {};
        const std::vector<std::string> files = filesNamed({}, name.substr(name.rfind('/') + 1));
        return files.size() == 1 ? files[0] : std::string();
    }

    // Whether each header that an include can mean has a guard.
    bool readOnce(const Piece& p) const {
        const std::vector<std::string> files = filesNamed(p.file, includeName(p.name));
        return !files.empty() && files.size() < 10 && std::all_of(files.begin(), files.end(), [&](const std::string& path) {
            if (const SourceFile* header = find(after_, path)) return header->guarded;
            return repository_.text && readSource(path, repository_.text(path)).guarded;
        });
    }

    // The files of the new side that an include in this file can mean. A file next to it wins.
    std::vector<std::string> filesNamed(const std::string& from, const std::string& name) const {
        std::vector<std::string> found;
        if (name.empty()) return found;
        if (repository_.files) {
            found = repository_.files(name);
            if (const std::string source = writtenFrom(name); found.empty() && !source.empty()) return repository_.files(source);
        } else {
            for (const SourceFile& f : after_)
                if (canMean(name, f.path)) found.push_back(f.path);
        }
        const std::string beside = from.substr(0, from.rfind('/') + 1) + name;
        if (from.find('/') != std::string::npos && std::find(found.begin(), found.end(), beside) != found.end()) return {beside};
        return found;
    }

    // Files that have a new name, with all of their code in it.
    void findRenamed() {
        std::unordered_map<const SourceFile*, std::unordered_set<const SourceFile*>> went;
        for (const Ref& r : old_.refs)
            if (counts(*r.piece)) went[r.file].insert(r.partner < 0 ? nullptr : new_.refs[static_cast<size_t>(r.partner)].file);
        std::unordered_set<std::string> stayed;
        for (const SourceFile& f : after_) stayed.insert(f.path);
        for (const SourceFile& was : before_) {
            if (stayed.count(was.path)) continue;
            const auto& files = went[&was];
            const SourceFile* to = files.size() == 1 ? *files.begin() : nullptr;
            bool whole = to != nullptr;
            if (!was.error.empty() || files.empty()) {
                const auto same = std::find_if(after_.begin(), after_.end(), [&](const SourceFile& f) { return !find(before_, f.path) && sameContent(was, f); });
                to = same == after_.end() ? nullptr : &*same;
                whole = to != nullptr;
            }
            if (whole && !find(before_, to->path)) renamed_[was.path] = to->path;
        }
    }

    // The new path of the header that an old #include names, when it has a new name now.
    std::string renamedTo(const Piece& oldPiece, const std::string& oldName) const {
        if (renamed_.empty() || oldName.empty() || !filesNamed(oldPiece.file, oldName).empty()) return {};
        std::string found;
        for (const auto& [was, now] : renamed_) {
            if (plainPath(oldPiece.file.substr(0, oldPiece.file.rfind('/') + 1) + oldName) == was) return now;
            if (!canMean(oldName, was)) continue;
            if (!found.empty()) return {};
            found = now;
        }
        if (!found.empty() || oldName.find('/') == std::string::npos) return found;
        // <lib/x.h>   when a build step copies the headers there, see copiedFrom
        for (const auto& [was, now] : renamed_) {
            if (lastPartOf(was) != lastPartOf(oldName)) continue;
            if (!found.empty() || !filesNamed({}, lastPartOf(oldName)).empty()) return {};
            found = now;
        }
        return found;
    }

    // The last part of an old #include, or the one that it has now.
    std::string lastPartNow(const Piece& p, const std::string& name, bool isOld) const {
        const std::string now = isOld ? renamedTo(p, name) : std::string();
        return lastPartOf(now.empty() ? name : now);
    }

    // Both names have one file each, and one of the two has nothing but an #include of the other. Returns that one.
    std::string forwards(const Piece& oldPiece, const std::string& oldName, const Piece& newPiece, const std::string& newName) const {
        const std::vector<std::string> was = filesNamed(oldPiece.file, oldName), now = filesNamed(newPiece.file, newName);
        if (was.size() != 1 || now.size() != 1 || !repository_.text || find(before_, was[0]) || find(before_, now[0]) || find(after_, now[0])) return {};
        const auto onlyIncludes = [&](const std::string& path, const std::string& other) {
            const SourceFile file = readSource(path, repository_.text(path));
            const Piece* line = nullptr;
            for (const Piece& p : file.pieces) {
                if (p.name == "#pragma once") continue;
                if (p.kind != Kind::Include || line || !p.condition.empty()) return false;
                line = &p;
            }
            return file.error.empty() && line && filesNamed(path, includeName(line->name)) == std::vector<std::string>{other};
        };
        return onlyIncludes(was[0], now[0]) ? was[0] : onlyIncludes(now[0], was[0]) ? now[0] : std::string();
    }

    // Two spellings of one header, or a header that went from the first path to the second.
    bool sameHeader(const Piece& oldPiece, const std::string& oldName, const Piece& newPiece, const std::string& newName) const {
        if (const std::string path = renamedTo(oldPiece, oldName); !path.empty()) {
            if (filesNamed(newPiece.file, newName) == std::vector<std::string>{path}) return true;
            const auto directory = [](const std::string& name) { return name.substr(0, name.rfind('/') + 1); };
            if (directory(oldName) == directory(newName) && copiedFrom(newPiece.file, newName) == path) return true;
        }
        if (oldName.empty() || newName.empty() || oldName.substr(oldName.rfind('/') + 1) != newName.substr(newName.rfind('/') + 1)) return false;
        if (oldName == newName) return !otherQuotes(oldPiece, newPiece, newName);
        if (isStandardHeader(oldName) != isStandardHeader(newName)) return false;
        const std::vector<std::string> now = filesNamed(newPiece.file, newName);
        if (now.empty()) return generated(oldPiece, oldName, newPiece, newName);
        const std::vector<std::string> was = filesNamed(oldPiece.file, oldName);
        return was.empty() || std::any_of(was.begin(), was.end(), [&](const std::string& path) { return std::find(now.begin(), now.end(), path) != now.end(); });
    }

    // "string.h" is the file next to this one, <string.h> is not, when the language has a header with that name.
    bool otherQuotes(const Piece& p, const Piece& q, const std::string& name) const {
        if (!isStandardHeader(name)) return false;
        const auto own = [&](const Piece& x) {  // also inside a function
            const bool quoted = std::any_of(x.ids.begin(), x.ids.end(), [&](int id) { return textOf(id)[0] == '#' && textOf(id).ends_with("\"" + name + "\""); });
            return quoted && !filesNamed(x.file, name).empty();
        };
        return own(p) != own(q);
    }

    // "../src/x.h" in lib/a.c   and   "../../src/x.h" in lib/new/a.c   name one file, also when a build step writes it.
    const Ref* samePlaceBefore(const Piece& p, const std::unordered_set<std::string>& from) const {
        const auto place = [](const Piece& q) { return q.name.back() == '"' ? plainPath(q.file.substr(0, q.file.rfind('/') + 1) + includeName(q.name)) : std::string(); };
        const std::string wanted = place(p);
        if (wanted.empty() || includeName(p.name).empty()) return nullptr;
        for (const Ref& r : old_.refs)
            if (r.piece->kind == Kind::Include && r.piece->ids != p.ids && from.count(r.piece->file) && place(*r.piece) == wanted && (p.condition + " / ").rfind(r.piece->condition.empty() ? "" : r.piece->condition + " / ", 0) == 0) return &r;
        return nullptr;
    }

    // #include "x.c"   of a file that is the same on both sides
    bool bringsCode(const Piece& p) const {
        const std::string name = p.kind == Kind::Include ? includeName(p.name) : std::string();
        if (!isMainFile(name)) return false;
        const std::vector<std::string> files = filesNamed(p.file, name);
        return !files.empty() && std::none_of(files.begin(), files.end(), [&](const std::string& path) { return !isMainFile(path) || find(after_, path) || find(before_, path); });
    }

    // <asm/arch/x.h> became <mach/x.h>, and nobody has either of them. Another line shows that asm/arch/ is mach/ now, with a header that is there.
    // Or one path is the end of the other, "x-endian.h" for <x/x-endian.h>.
    const Ref* otherDirectoryBefore(const Piece& p, const std::unordered_set<std::string>& from, std::string* why) const {
        const std::string name = includeName(p.name);
        const auto outside = [&](const Ref& r) {
            const std::string old = includeName(r.piece->name);
            return filesNamed(r.piece->file, old).empty() && std::none_of(before_.begin(), before_.end(), [&](const SourceFile& f) { return canMean(old, f.path); });
        };
        if (name.empty() || !filesNamed(p.file, name).empty()) return nullptr;
        for (const Ref& r : old_.refs) {
            const std::string old = r.piece->kind == Kind::Include ? includeName(r.piece->name) : std::string();
            if (old.empty() || old == name || r.piece->condition != p.condition || (r.piece->file != p.file && !from.count(r.piece->file))) continue;
            if (name.ends_with("/" + old) || old.ends_with("/" + name)) {
                if (isStandardHeader(name) || isStandardHeader(old) || isPosixHeader(name) || isPosixHeader(old) || !outside(r)) continue;
                *why = "one path is the end of the other";
                return &r;
            }
            size_t same = 0;  // from the end
            for (size_t i = 0; i < std::min(old.size(), name.size()) && old[old.size() - 1 - i] == name[name.size() - 1 - i]; ++i)
                if (old[old.size() - 1 - i] == '/') same = i;
            if (same == 0 || same + 1 >= old.size() || same + 1 >= name.size()) continue;
            if (!outside(r)) continue;
            *why = "the directory changed as in other #include lines";
            if (becameDirectory(old.substr(0, old.size() - same), name.substr(0, name.size() - same))) return &r;
        }
        return nullptr;
    }

    // ../src/  became  ../lib/,  and two or more files went from src/ to lib/ without a new name.
    bool directoryMoved(const std::string& was, const std::string& now) const {
        const auto plain = [](const std::string& path) {
            std::string tail = plainPath(path);
            while (tail.rfind("../", 0) == 0) tail.erase(0, 3);
            return tail == ".." || tail.empty() ? std::string() : tail + "/";
        };
        const std::string from = plain(was), to = plain(now);
        if (from.empty() || to.empty() || from == to) return false;
        int moved = 0;
        for (const SourceFile& f : before_) {
            const size_t name = f.path.rfind('/') + 1;
            if (!("/" + f.path.substr(0, name)).ends_with("/" + from) || find(after_, f.path)) continue;
            const std::string other = f.path.substr(0, name - from.size()) + to + f.path.substr(name);
            if (find(after_, other) && !find(before_, other)) ++moved;
        }
        return moved > 1;
    }

    bool becameDirectory(const std::string& was, const std::string& now) const {
        std::set<std::string> gone, there;
        for (const Side* side : {&old_, &new_})
            for (const Ref& r : side->refs)
                if (r.piece->kind == Kind::Include) (side == &old_ ? gone : there).insert(includeName(r.piece->name));
        if (directoryMoved(was, now)) return true;
        return std::any_of(there.begin(), there.end(), [&](const std::string& name) {
            if (name.rfind(now, 0) != 0) return false;
            const std::string old = was + name.substr(now.size());
            return gone.count(old) && !there.count(old) && !filesNamed({}, name).empty();
        });
    }

    // "a/x.h" became "b/x.h" in a file, and the repository has both.
    Ref* otherFileBefore(const Piece& p) {
        const std::string name = includeName(p.name);
        std::vector<std::string> now;
        for (Ref& r : old_.refs) {
            if (r.partner != -1 || r.piece->kind != Kind::Include || r.piece->file != p.file) continue;
            const std::string old = includeName(r.piece->name);
            if (old.empty() || old == name || old.substr(old.rfind('/') + 1) != name.substr(name.rfind('/') + 1)) continue;
            if (now.empty()) now = filesNamed(p.file, name);
            const std::vector<std::string> was = filesNamed(p.file, old);
            if (now.empty() || was.empty()) continue;
            if (std::none_of(was.begin(), was.end(), [&](const std::string& path) { return std::find(now.begin(), now.end(), path) != now.end(); })) return &r;
        }
        return nullptr;
    }

    // The same for code that went to another file: <string.h> there, and "string.h" in the file it came from.
    const Ref* otherHeaderBefore(const Piece& p, const std::unordered_set<std::string>& from) const {
        const std::string name = includeName(p.name);
        if (!isStandardHeader(name)) return nullptr;
        const Ref* found = nullptr;
        for (const Ref& r : old_.refs) {
            if (r.piece->kind != Kind::Include || includeName(r.piece->name) != name || (r.piece->file != p.file && !from.count(r.piece->file))) continue;
            if (!otherQuotes(*r.piece, p, name)) return nullptr;
            found = &r;
        }
        if (!found) return nullptr;
        const SourceFile* now = find(after_, p.file);  // which may have both
        const bool both = std::any_of(now->pieces.begin(), now->pieces.end(), [&](const Piece& q) { return q.kind == Kind::Include && includeName(q.name) == name && !otherQuotes(*found->piece, q, name); });
        return both ? nullptr : found;
    }

    // The old side had this line, but each time under an #if that is not here.
    const Ref* onlyUnderIf(const Piece& p) const {
        const Ref* found = nullptr;
        for (const Ref& r : old_.refs) {
            if (r.piece->kind != Kind::Include || r.piece->ids != p.ids) continue;
            if (r.piece->condition.empty() || (p.condition + " / ").rfind(r.piece->condition + " / ", 0) == 0) return nullptr;
            if (!found) found = &r;
        }
        return found;
    }

    // #include "util.h"   means the file next to this one. The same line in another directory can mean another file.
    // A line that went there is a difference, and a copy is like a new include: what it brings is not checked.
    void includesElsewhere() {
        std::map<std::string, std::set<std::string>> from;  // file -> the old files its code came from
        std::set<std::pair<std::string, std::string>> went;
        for (const Ref& r : new_.refs) {
            if (r.partner < 0 || !counts(*r.piece)) continue;
            const std::string& was = old_.refs[static_cast<size_t>(r.partner)].piece->file;
            from[r.piece->file].insert(was);
            went.insert({was, r.piece->file});
        }
        const auto isThere = [&](const std::string& path) {
            const std::vector<std::string> found = filesNamed({}, path);
            return std::find(found.begin(), found.end(), path) != found.end();
        };
        const auto wasThere = [&](const std::string& path) { return find(before_, path) || (!find(after_, path) && isThere(path)); };
        const auto beside = [](const std::string& file, const std::string& name) { return plainPath(file.substr(0, file.rfind('/') + 1) + name); };
        std::set<std::string> said;
        std::map<std::pair<bool, std::string>, std::vector<Finding>> found;  // certain or not, file
        const auto look = [&](const Ref& r, const std::string& line, const std::set<std::string>& sources, const Ref& was) {
            const std::string name = includeName(line);
            if (name.empty() || line.back() != '"') return;
            const std::string& file = r.piece->file;
            const std::string now = beside(file, name);
            if (sources.empty() || std::any_of(sources.begin(), sources.end(), [&](const std::string& source) { return beside(source, name) == now; }) || !isThere(now)) return;
            const std::string old = beside(*sources.begin(), name);
            const bool stood = wasThere(old);
            if (stood && !isThere(old)) return;  // the header went as well
            const bool moved = stood && went.count({old, now});
            const auto same = [&](const std::string& path) { return repository_.maybeSame && repository_.maybeSame(path, now); };
            if (stood && same(old)) return;
            if (moved) {
                const SourceFile* rest = find(after_, old);
                if (rest && std::all_of(rest->pieces.begin(), rest->pieces.end(), [](const Piece& p) { return p.kind == Kind::Include; })) return;
            }
            if (!stood) {
                if (std::any_of(went.begin(), went.end(), [&](const auto& way) { return way.second == now && canMean(name, way.first); })) return;  // found through an include path
                const std::vector<std::string> others = filesNamed({}, name);
                if (std::none_of(others.begin(), others.end(), [&](const std::string& path) { return path != now && wasThere(path) && !same(path); })) return;
            }
            if (!said.insert(file + "\n" + name).second) return;
            const std::string title = "'" + line + "' in " + file + " is " + now + (stood ? ", in " + *sources.begin() + " it is " + old : ", and " + *sources.begin() + " may have had another file with that name");
            found[{stood && !moved && r.partner >= 0, file}].push_back({title, placeOf(was), placeOf(r), {}});
        };
        for (const Ref& r : new_.refs) {
            if (r.partner == -1) continue;
            if (r.piece->kind != Kind::Include) {
                if (r.partner < 0) continue;
                const Ref& was = old_.refs[static_cast<size_t>(r.partner)];
                for (const int id : r.piece->ids)
                    if (textOf(id)[0] == '#' && textOf(id).rfind("#include \"", 0) == 0) look(r, textOf(id), {was.piece->file}, was);
                continue;
            }
            std::set<std::string> sources;
            const Ref* first = nullptr;
            const auto it = from.find(r.piece->file);
            for (const Ref& old : old_.refs) {
                if (old.piece->kind != Kind::Include || old.piece->ids != r.piece->ids || (old.piece->file != r.piece->file && (it == from.end() || !it->second.count(old.piece->file)))) continue;
                if (sources.empty() || old.piece->file < *sources.begin()) first = &old;
                sources.insert(old.piece->file);
            }
            if (first) look(r, r.piece->name, sources, *first);
        }
        for (auto& [key, list] : found) {
            if (list.size() > 1) list[0].title += ". The same for " + std::to_string(list.size() - 1) + " more";
            (key.first ? out_.differences : out_.notes).push_back(std::move(list[0]));
        }
    }

    // #include "values.def" inside an enum or a function, after values.def went to another directory.
    void matchInnerIncludes() {
        auto isInclude = [](int id) { return textOf(id).rfind("#include ", 0) == 0; };
        std::unordered_set<const Piece*> old;
        for (const Ref& r : old_.refs) old.insert(r.piece);
        auto plain = [&](const Piece& p, const Ids& ids) {
            Ids out = ids;
            for (int& id : out) {
                if (!isInclude(id)) continue;
                const std::string name = includeName(textOf(id));
                if (!name.empty()) id = intern("#include " + lastPartNow(p, name, old.count(&p) > 0));
            }
            return out;
        };
        match(
            [&](const Piece& p) -> Key {
                if (p.kind == Kind::Include || std::none_of(p.ids.begin(), p.ids.end(), isInclude)) return {};
                Key key = p.condition + "\n" + languages(p) + "\n";
                if (p.kind == Kind::Function && p.head.ok) {
                    key += functionKey(p);
                    append(key, plain(p, p.head.rest));
                    return key;
                }
                key += p.spaces() + "\n" + p.classes() + "\n" + p.access() + "\n" + static_cast<char>('a' + static_cast<int>(p.kind));
                append(key, plain(p, p.ids));
                return key;
            },
            [&](Ref& a, Ref& b) {
                std::vector<int> was, now;
                std::copy_if(a.piece->ids.begin(), a.piece->ids.end(), std::back_inserter(was), isInclude);
                std::copy_if(b.piece->ids.begin(), b.piece->ids.end(), std::back_inserter(now), isInclude);
                for (size_t i = 0; i < was.size(); ++i) {
                    if (was[i] == now[i] || sameHeader(*a.piece, includeName(textOf(was[i])), *b.piece, includeName(textOf(now[i])))) continue;
                    a.partner = b.partner = -1;
                    return;
                }
                if (a.piece->file != b.piece->file) ++out_.moved;
                adjusted("an include inside " + label(*b.piece) + " has another path", a, b);
            });
    }

    static bool readsNdebug(const Piece& p) {
        const std::string name = includeName(p.name);
        return name == "cassert" || name == "assert.h";
    }

    // "dir/x.h" became "other/x.h" in the same file: the header itself moved.
    void includePaths() {
        std::unordered_set<const Piece*> old;
        for (const Ref& r : old_.refs) old.insert(r.piece);
        auto base = [&](const Piece& p) { return p.file + "\n" + lastPartNow(p, includeName(p.name), old.count(&p) > 0); };
        match([&](const Piece& p) { return p.kind == Kind::Include && !includeName(p.name).empty() ? base(p) : Key(); },
              [&](Ref& a, Ref& b) {
                  if (sameHeader(*a.piece, includeName(a.piece->name), *b.piece, includeName(b.piece->name))) {
                      if (a.piece->condition != b.piece->condition) {
                          out_.differences.push_back({label(*a.piece) + " is now " + label(*b.piece) + " and " + stands(*b.piece, *a.piece), placeOf(a), placeOf(b), {}});
                          return;
                      }
                      if ((a.piece->name.rfind("#import", 0) == 0) != (b.piece->name.rfind("#import", 0) == 0))
                          out_.notes.push_back({label(*a.piece) + " is now " + label(*b.piece) + ". #import reads a file once, #include each time", placeOf(a), placeOf(b), {}});
                      else
                          out_.adjusted.push_back({label(*a.piece) + " is now " + label(*b.piece), placeOf(a), placeOf(b), {}});
                      return;
                  }
                  if (const std::string file = forwards(*a.piece, includeName(a.piece->name), *b.piece, includeName(b.piece->name)); !file.empty()) {
                      out_.notes.push_back({label(*a.piece) + " is now " + label(*b.piece) + ". " + file + " has nothing but an #include of the other one", placeOf(a), placeOf(b), {}});
                      return;
                  }
                  a.partner = b.partner = -1;
              });
    }

    // A new include is fine when it brings nothing unknown: a standard header, a file of this change, or the header of the file itself.
    bool knownInclude(const Piece& p) const {
        const std::string name = includeName(p.name);
        if (name.empty()) return false;
        if (isStandardHeader(name)) return true;
        for (const auto* files : {&after_, &before_})
            for (const SourceFile& f : *files)
                if (canMean(name, f.path)) return true;
        if (!isHeader(name) || stem(name) != stem(p.file)) return false;
        return !repository_.files || !filesNamed(p.file, name).empty() || writtenByBuild(name) || !copiedFrom(p.file, name).empty();  // foo.cpp includes foo.h
    }

    void pairLeftovers() {
        std::vector<int> gone, added;
        for (size_t i = 0; i < old_.refs.size(); ++i)
            if (old_.refs[i].partner == -1) gone.push_back(static_cast<int>(i));
        for (size_t j = 0; j < new_.refs.size(); ++j)
            if (new_.refs[j].partner == -1) added.push_back(static_cast<int>(j));

        struct Pair {
            double score;
            int a, b;
        };
        std::vector<Pair> pairs;
        const bool small = gone.size() * added.size() < 250'000;
        std::unordered_map<std::string, std::vector<int>> byName;
        for (int j : added) byName[new_.refs[static_cast<size_t>(j)].piece->name].push_back(j);
        std::unordered_map<const Piece*, Ids> inside;  // the words of a #define
        const auto wordsIn = [&](const Ref& r) -> const Ids& {
            const auto [it, fresh] = inside.try_emplace(r.piece);
            if (fresh) it->second = wordsOf(*r.file, r.piece->tokens[0]).ids;
            return it->second;
        };
        auto consider = [&](int i, int j) {
            const Piece& p = *old_.refs[static_cast<size_t>(i)].piece;
            const Piece& q = *new_.refs[static_cast<size_t>(j)].piece;
            const bool related = p.kind == q.kind || (isFunction(p) && isFunction(q));
            if (!related) return;
            const bool macro = p.kind == Kind::Define;
            if (macro && p.name != q.name) return;
            double score = macro ? similarity(wordsIn(old_.refs[static_cast<size_t>(i)]), wordsIn(new_.refs[static_cast<size_t>(j)])) + (p.condition == q.condition ? 0.35 : 0.3) : similarity(p.ids, q.ids);
            if (p.name == q.name) score += 0.3;
            if (p.file == q.file) score += 0.05;
            if (p.kind == q.kind) score += 0.05;
            if (score > 0.75) pairs.push_back({score, i, j});
        };
        for (int i : gone) {
            if (small) {
                for (int j : added) consider(i, j);
            } else if (auto it = byName.find(old_.refs[static_cast<size_t>(i)].piece->name); it != byName.end()) {
                for (size_t k = 0; k < it->second.size() && k < 50; ++k) consider(i, it->second[k]);
            }
        }
        std::vector<std::pair<int, int>> changed;
        std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y) { return x.score > y.score; });
        for (const Pair& pair : pairs) {
            Ref& a = old_.refs[static_cast<size_t>(pair.a)];
            Ref& b = new_.refs[static_cast<size_t>(pair.b)];
            if (a.partner != -1 || b.partner != -1) continue;
            a.partner = pair.b;
            b.partner = pair.a;
            changed.push_back({pair.a, pair.b});
        }
        splitFunctions(changed, gone, added);
        std::unordered_set<Key> prefixed;
        for (const auto& [i, j] : changed) {
            const Ref& a = old_.refs[static_cast<size_t>(i)];
            const Ref& b = new_.refs[static_cast<size_t>(j)];
            if (told_.count(i)) continue;
            if (a.piece->condition == b.piece->condition && otherNames(*a.piece, *b.piece)) {
                ++out_.namesOnly;
                out_.differences.push_back({label(*b.piece) + (a.piece->file != b.piece->file ? " moved, only a parameter name differs" : ": only a parameter name differs"), placeOf(a), placeOf(b), editsBetween(a, b)});
                continue;
            }
            const bool moved = a.piece->file != b.piece->file;
            Finding x{label(*b.piece) + (moved ? " moved and changed" : " changed"), placeOf(a), placeOf(b), editsBetween(a, b)};
            const std::string was = fullPath(*a.piece), now = fullPath(*b.piece);
            if (was != now) x.title += ", from " + (was.empty() ? "the global namespace" : was) + " to " + (now.empty() ? "the global namespace" : now);
            if (x.edits.empty() && was == now) x.title = label(*b.piece) + " changed its surroundings";
            if (const std::string prefixes = onlyPrefixes(a, b); !prefixes.empty()) {
                if (was == now) {
                    x.title = label(*b.piece) + (moved ? " moved, " : ": ") + prefixes;
                    ++out_.prefixOnly;
                } else {
                    x.title += ", and " + prefixes;
                }
                if (isFunction(*b.piece)) prefixed.insert(plainHead(*b.piece));
            }
            out_.differences.push_back(std::move(x));
        }
        // A new declaration of such a function adds nothing to read.
        for (int j : added) {
            Ref& b = new_.refs[static_cast<size_t>(j)];
            if (b.partner != -1 || b.piece->kind != Kind::Declaration || !b.piece->head.ok || !prefixed.count(plainHead(*b.piece))) continue;
            b.partner = kPart;
            out_.adjusted.push_back({label(*b.piece) + " added, it belongs to a function listed above", {}, placeOf(b), {}});
        }
        std::unordered_set<Key> known;
        for (const Ref& r : old_.refs) known.insert(tokenKey(*r.piece));
        for (int i : gone) {
            Ref& a = old_.refs[static_cast<size_t>(i)];
            if (a.partner != -1 || againWithOtherNames(a, new_, false)) continue;
            out_.differences.push_back({label(*a.piece) + " is gone", placeOf(a), {}, {}});
        }
        for (int j : added) {
            Ref& b = new_.refs[static_cast<size_t>(j)];
            if (b.partner != -1 || againWithOtherNames(b, old_, true)) continue;
            const char* what = known.count(tokenKey(*b.piece)) ? " is a second copy" : b.piece->kind == Kind::Include ? " was in none of the old files, what it brings is not checked" : " is new";
            out_.differences.push_back({label(*b.piece) + what, {}, placeOf(b), {}});
        }
    }

    // The name in  T a  or  T a[4]  or  T (*a)(int), and the parameter without it.
    static std::pair<int, Ids> splitName(const Ids& param) {
        static const std::unordered_set<std::string> words = {"void", "bool", "char", "short", "int", "long", "float", "double", "signed", "unsigned", "auto", "wchar_t", "char8_t", "char16_t", "char32_t"};
        static const std::unordered_set<std::string> before = {"const", "volatile", "struct", "class", "union", "enum", "typename", "register", "restrict", "__restrict"};
        size_t at = param.size();
        for (size_t i = 0; i + 3 < param.size() && at == param.size(); ++i)
            if (textOf(param[i]) == "(" && textOf(param[i + 1]) == "*" && isWord(textOf(param[i + 2])) && textOf(param[i + 3]) == ")") at = i + 2;
        if (at == param.size()) {
            size_t end = param.size();
            for (size_t i = 0; i < param.size(); ++i)
                if (textOf(param[i]) == "[") {
                    end = i;
                    break;
                }
            if (end < 2) return {-1, param};
            at = end - 1;
            const std::string& name = textOf(param[at]);
            if (!isWord(name) || words.count(name) || before.count(name) || textOf(param[at - 1]) == "::") return {-1, param};
            const bool typed = std::any_of(param.begin(), param.begin() + static_cast<std::ptrdiff_t>(at), [&](int id) { return isWord(textOf(id)) && !before.count(textOf(id)); });
            if (!typed) return {-1, param};
        }
        Ids rest = param;
        rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(at));
        return {param[at], rest};
    }

    // The declaration names each parameter like the function or not at all.
    static bool namesNothingElse(const Piece& declaration, const Piece& function) {
        for (size_t i = 0; i < declaration.head.params.size(); ++i) {
            const int name = splitName(declaration.head.params[i]).first;
            if (name >= 0 && name != splitName(function.head.params[i]).first) return false;
        }
        return true;
    }

    // Two heads that differ only in the names of parameters. Names that changed places are more than that.
    bool otherNames(const Piece& p, const Piece& q, bool sameKind = true) const {
        if (!isFunction(p) || !isFunction(q) || p.head.params.size() != q.head.params.size() || p.head.name != q.head.name) return false;  // most end here
        if (p.access() != q.access() || home(p) != home(q)) return false;
        if (sameKind && (p.kind != Kind::Declaration || q.kind != Kind::Declaration || p.head.extras != q.head.extras || p.head.rest != q.head.rest)) return false;
        if (spelled(p).head.templ != spelled(q).head.templ || bareType(spelled(p)) != bareType(spelled(q)) || p.head.trail != q.head.trail) return false;
        std::vector<int> was, now;
        for (size_t i = 0; i < p.head.params.size(); ++i) {
            const auto [a, x] = splitName(p.head.params[i]);
            const auto [b, y] = splitName(q.head.params[i]);
            if (x != y) return false;
            was.push_back(a);
            now.push_back(b);
        }
        for (size_t i = 0; i < was.size(); ++i)
            for (size_t k = 0; k < now.size(); ++k)
                if (i != k && was[i] >= 0 && was[i] == now[k]) return false;
        return was != now;
    }

    // A declaration of a function that is on the other side, written with other parameter names.
    bool againWithOtherNames(Ref& ref, const Side& others, bool isNew) {
        const Piece& p = *ref.piece;
        if (p.kind != Kind::Declaration || std::none_of(others.refs.begin(), others.refs.end(), [&](const Ref& r) { return otherNames(p, *r.piece, false); })) return false;
        ref.partner = kPart;
        ++out_.namesOnly;
        Finding x{label(p) + (isNew ? " added" : " removed") + ", it is there with other parameter names", {}, {}, {}};
        (isNew ? x.newAt : x.oldAt) = placeOf(ref);
        out_.differences.push_back(std::move(x));
        return true;
    }

    // A piece as it reads in any place: no static or inline, no X:: in front of its own name.
    static Ids placeless(const Piece& p) {
        if (!isFunction(p)) return p.ids;
        Ids ids = p.head.templ;
        const auto add = [&](const Ids& part) { ids.insert(ids.end(), part.begin(), part.end()); };
        add(bareType(p));
        add(p.head.name);
        for (const Ids& param : p.head.params) {
            ids.push_back(intern(","));
            add(param);
        }
        ids.push_back(intern(")"));
        add(p.head.trail);
        if (p.kind == Kind::Function) add(p.head.rest);
        return ids;
    }

    // Path, name and parameters without any A:: in front of the types.
    Key plainHead(const Piece& p) const {
        Key key = home(p) + "\n";
        const auto plain = [&](const Ids& ids) {
            Ids out;
            for (size_t i = 0; i < ids.size(); ++i) {
                if (i + 1 < ids.size() && isWord(textOf(ids[i])) && textOf(ids[i + 1]) == "::") ++i;
                else out.push_back(ids[i]);
            }
            append(key, out);
        };
        plain(p.head.templ);
        plain(p.head.type);
        plain(p.head.name);
        for (const Ids& param : p.head.params) plain(param);
        plain(p.head.trail);
        return key;
    }

    // "only 'llvm::' was added in front of names" when that is all the difference, or nothing.
    // Another prefix in the place of the old one is a real change, and so are both directions in one piece at the same name.
    std::string onlyPrefixes(const Ref& a, const Ref& b) const {
        if (a.piece->condition != b.piece->condition || a.piece->access() != b.piece->access()) return {};
        const Ids x = placeless(*a.piece), y = placeless(*b.piece);
        std::set<std::string> added, removed;
        const auto prefix = [](const Ids& ids, size_t& at) {  // reads one A::
            if (at + 2 >= ids.size() || !isWord(textOf(ids[at])) || textOf(ids[at + 1]) != "::") return std::string();
            at += 2;
            return textOf(ids[at - 2]);
        };
        size_t i = 0, j = 0;
        while (i < x.size() || j < y.size()) {
            if (i < x.size() && j < y.size() && x[i] == y[j]) {
                ++i, ++j;
                continue;
            }
            const auto skip = [&](const Ids& longer, size_t& at, const Ids& shorter, size_t other, std::set<std::string>& names) {
                std::string path;
                size_t k = at;
                while (other < shorter.size() && k < longer.size() && longer[k] != shorter[other]) {
                    const std::string name = prefix(longer, k);
                    if (name.empty()) return false;
                    path += (path.empty() ? "" : "::") + name;
                }
                if (path.empty() || k >= longer.size() || other >= shorter.size()) return false;
                at = k;
                names.insert(path);
                return true;
            };
            if (!skip(y, j, x, i, added) && !skip(x, i, y, j, removed)) return {};
        }
        if (added.empty() && removed.empty()) return {};
        const auto list = [](const std::set<std::string>& names) {
            std::string all;
            for (const std::string& name : names) all += (all.empty() ? "'" : ", '") + name + "::'";
            return all;
        };
        const auto used = [&](const std::set<std::string>& names, const Ref& ref) {  // where the short name stands
            const auto& open = opened_.at(ref.file);
            return std::all_of(names.begin(), names.end(), [&](const std::string& name) {
                return ("::" + ref.piece->spaces() + "::").find("::" + name + "::") != std::string::npos || std::find(open.begin(), open.end(), name) != open.end();
            });
        };
        std::string text = "only ";
        if (!added.empty()) text += list(added) + (added.size() > 1 ? " were" : " was") + " added";
        if (!added.empty() && !removed.empty()) text += " and ";
        if (!removed.empty()) text += list(removed) + (removed.size() > 1 ? " were" : " was") + " removed";
        text += " in front of names";
        if (used(added, a) && used(removed, b)) text += ", and the code without it stands where that namespace is open";
        return text;
    }

    // The body of a function without its braces, and where it starts in the piece.
    static std::pair<Ids, size_t> bodyOf(const Piece& p) {
        if (p.kind != Kind::Function || !p.head.ok) return {};
        const Ids& rest = p.head.rest;
        const int open = intern("{");
        if (rest.size() < 2 || rest.front() != open || rest.back() != intern("}")) return {};
        return {Ids(rest.begin() + 1, rest.end() - 1), p.ids.size() - rest.size() + 1};
    }

    static Ids without(const Ids& ids, const std::vector<std::pair<size_t, size_t>>& cuts, std::vector<size_t>& origin) {
        Ids left;
        origin.clear();
        for (size_t i = 0; i < ids.size(); ++i) {
            const bool cut = std::any_of(cuts.begin(), cuts.end(), [&](const auto& c) { return i >= c.first && i < c.second; });
            if (cut) continue;
            left.push_back(ids[i]);
            origin.push_back(i);
        }
        origin.push_back(ids.size());
        return left;
    }

    // Part of a changed function became a function of its own, or a function was put back into its caller.
    // Both sides did change, so this stays a no. The report shows only what is left to read.
    void splitFunctions(const std::vector<std::pair<int, int>>& changed, const std::vector<int>& gone, const std::vector<int>& added) {
        // This only makes the list shorter to read. With hundreds of long generated functions it took more than five minutes.
        size_t work = 0;
        bool stopped = false;
        auto look = [&](bool out) {  // out: from an old function into a new one
            Side& smallSide = out ? new_ : old_;
            PartIndex index;
            for (const int s : out ? added : gone) index.add(s, bodyOf(*smallSide.refs[static_cast<size_t>(s)].piece).first);
            for (const auto& [i, j] : changed) {
                if (told_.count(i)) continue;
                const Ref& a = old_.refs[static_cast<size_t>(i)];
                const Ref& b = new_.refs[static_cast<size_t>(j)];
                if (a.piece->kind != Kind::Function || b.piece->kind != Kind::Function) continue;
                const Ids& big = out ? a.piece->ids : b.piece->ids;
                const Ids& other = out ? b.piece->ids : a.piece->ids;
                const std::vector<int> smalls = index.candidates(big);
                if (smalls.empty()) continue;
                if (stopped) break;
                size_t cost = runTokens(differences(big, other, &work));
                std::vector<std::pair<size_t, size_t>> cuts;
                std::vector<Finding> parts;
                std::vector<size_t> origin;
                for (int s : smalls) {
                    Ref& g = smallSide.refs[static_cast<size_t>(s)];
                    if (g.partner != -1 && g.partner != kPart) continue;
                    const auto [body, start] = bodyOf(*g.piece);
                    if (body.empty() || body.size() > big.size() * 2) continue;
                    if (work > repository_.patience) {
                        stopped = true;
                        break;
                    }
                    const Part part = findPart(big, body, &work);
                    if (!part.found) continue;
                    if (std::any_of(cuts.begin(), cuts.end(), [&](const auto& c) { return part.from < c.second && c.first < part.to; })) continue;
                    // the code must really be missing on the other side
                    std::vector<std::pair<size_t, size_t>> tryCuts = cuts;
                    tryCuts.push_back({part.from, part.to});
                    const size_t left = runTokens(differences(without(big, tryCuts, origin), other, &work));
                    if (left + (part.to - part.from) / 8 > cost) continue;
                    cost = left;
                    cuts = std::move(tryCuts);
                    g.partner = kPart;

                    const Ref& f = out ? a : b;
                    Finding x;
                    x.title = label(*g.piece) + (out ? " is new, its body is lines " : " is gone, its body is now lines ") + std::to_string(f.piece->tokens[part.from].line) + "-" +
                              std::to_string(f.piece->tokens[part.to - 1].line) + " of " + label(*f.piece);
                    if (part.runs.empty()) x.title += ", nothing changed";
                    (out ? x.oldAt : x.newAt) = Place{f.piece->file, f.piece->tokens[part.from].line};
                    (out ? x.newAt : x.oldAt) = placeOf(g);
                    for (const Run& r : part.runs) {
                        const Run big0{part.from + r.a0, part.from + r.a1, start + r.b0, start + r.b1};
                        x.edits.push_back(out ? editAt(f, g, big0) : editAt(g, f, {big0.b0, big0.b1, big0.a0, big0.a1}));
                    }
                    parts.push_back(std::move(x));
                }
                if (parts.empty()) continue;
                told_.insert(i);
                Finding rest{label(*b.piece) + (out ? " gave away the lines below" : " took in the lines below"), placeOf(a), placeOf(b), {}};
                if (a.piece->file != b.piece->file) rest.title += " and moved";
                const Ids left = without(big, cuts, origin);
                for (const Run& r : tidy(differences(left, other))) {
                    // a run over a cut shows only what stands on its own
                    const size_t from = origin[r.a0];
                    const size_t to = r.a1 > r.a0 ? origin[r.a1 - 1] + 1 : from;
                    Run full{from, to, r.b0, r.b1};
                    Edit e = out ? editAt(a, b, full) : editAt(a, b, {full.b0, full.b1, full.a0, full.a1});
                    const std::string own = shorten(join(Ids(left.begin() + static_cast<std::ptrdiff_t>(r.a0), left.begin() + static_cast<std::ptrdiff_t>(r.a1))));
                    (out ? e.oldCode : e.newCode) = own;
                    rest.edits.push_back(std::move(e));
                }
                out_.differences.push_back(std::move(rest));
                for (Finding& x : parts) out_.differences.push_back(std::move(x));
            }
        };
        look(true);
        look(false);
        if (stopped) out_.notes.push_back({"the change has many long functions, so the tool did not look for all new ones inside of old ones", {}, {}, {}});

        // The declaration of such a function has nothing to add.
        for (const bool isNew : {true, false}) {
            Side& side = isNew ? new_ : old_;
            const auto name = [&](const Piece& p) { return home(p) + "::" + join(p.head.name) + "/" + std::to_string(p.head.params.size()); };
            std::unordered_set<std::string> parts;
            for (const Ref& r : side.refs)
                if (r.partner == kPart) parts.insert(name(*r.piece));
            for (Ref& r : side.refs) {
                if (r.partner != -1 || r.piece->kind != Kind::Declaration || !parts.count(name(*r.piece))) continue;
                r.partner = kPart;
                Finding x{label(*r.piece) + (isNew ? " added" : " removed") + ", it belongs to a function listed above", {}, {}, {}};
                (isNew ? x.newAt : x.oldAt) = placeOf(r);
                out_.adjusted.push_back(std::move(x));
            }
        }
    }

    // A file of the new side with two #include lines for this one, or nothing.
    std::string includesTwice(const std::string& path) const {
        const auto all = repository_.directives ? repository_.directives() : std::nullopt;
        if (!all) return {};
        const std::string last = path.substr(path.rfind('/') + 1);
        for (const FileLines& f : *all) {
            const auto means = [&](const std::string& name) {
                if (name.size() < last.size() || name.compare(name.size() - last.size(), last.size(), last) != 0) return false;
                const std::vector<std::string> found = filesNamed(f.path, name);
                return found.size() == 1 && found[0] == path;
            };
            if (std::count_if(f.includes.begin(), f.includes.end(), means) > 1) return f.path;
        }
        return {};
    }

    void guards() {
        for (const SourceFile& f : after_) {
            const SourceFile* was = find(before_, f.path);
            const auto kept = [&](const std::string& name) { return std::find(f.innerGuards.begin(), f.innerGuards.end(), name) != f.innerGuards.end(); };
            if (was && !f.guarded && was->error.empty() && f.error.empty() && (was->guarded || !std::all_of(was->innerGuards.begin(), was->innerGuards.end(), kept))) {
                const bool forwards = !f.pieces.empty() && std::all_of(f.pieces.begin(), f.pieces.end(), [&](const Piece& p) { return (p.kind == Kind::Include && readOnce(p)) || (p.kind == Kind::Directive && onlyForwards(p)); });
                if (forwards) out_.notes.push_back({f.path + " only includes other files now and has no include guard. They have one", {f.path, 1}, {f.path, 1}, {}});
                else out_.differences.push_back({"the include guard is gone", {f.path, 1}, {f.path, 1}, {}});
            }
            if (was && f.guarded && !was->guarded && was->error.empty() && f.error.empty() && !f.pieces.empty()) {
                const std::string twice = includesTwice(f.path);
                (twice.empty() ? out_.notes : out_.differences).push_back({f.path + " has an include guard now" + (twice.empty() ? ", so a file that reads it twice gets its code once" : ", and " + twice + " includes it more than once"), {f.path, 1}, {f.path, 1}, {}});
            }
            if (!was && !f.guarded && f.error.empty() && isHeader(f.path)) out_.notes.push_back({"new header without an include guard", {}, {f.path, 1}, {}});
        }
    }

    // The names inside may now find something else, so this is more than a move.
    void namespaces() {
        for (const auto& [names, change] : namespaceChanges_) {
            Finding x = change.first;
            const auto show = [](const std::string& s) { return s.empty() ? std::string("the global namespace") : "namespace " + s; };
            if (change.count > 1) x.title += " and " + std::to_string(change.count - 1) + " more";
            x.title += " went from " + show(names.first) + " to " + show(names.second);
            out_.differences.push_back(std::move(x));
        }
    }

    // int x;   and   union { int a; char b; };   and   struct { ... } x;
    static bool isData(const Piece& p) {
        if (!p.inClass()) return false;
        return p.kind == Kind::Variable ? !hasWord(p, "static") : p.kind == Kind::Class && (p.name == "{unnamed}" || (p.ids.size() > 1 && textOf(p.ids[p.ids.size() - 2]) != "}"));
    }

    // Data members in another order: other layout, other initialization order.
    void dataMemberOrder() {
        std::map<std::string, std::vector<int>> classes;
        for (size_t i = 0; i < old_.refs.size(); ++i) {
            const Ref& r = old_.refs[i];
            if (r.partner >= 0 && (isData(*r.piece) || r.piece->head.extras.count(intern("virtual"))) && r.piece->inClass())
                classes[(isData(*r.piece) ? "data members\n" : "virtual functions\n") + r.piece->file + "\n" + r.piece->spaces() + "\n" + r.piece->classes()].push_back(static_cast<int>(i));
        }
        for (const auto& [name, members] : classes) {
            for (size_t k = 1; k < members.size(); ++k) {
                const Ref& a = old_.refs[static_cast<size_t>(members[k - 1])];
                const Ref& b = old_.refs[static_cast<size_t>(members[k])];
                if (a.partner < b.partner) continue;
                const Ref& at = new_.refs[static_cast<size_t>(a.partner)];
                out_.notes.push_back({name.substr(0, name.find('\n')) + " of " + b.piece->classes() + " are in another order: " + a.piece->name + " came before " + b.piece->name, placeOf(a), placeOf(at), {}});
                break;
            }
        }
    }

    // #pragma push_macro("X")   #undef X   code that says X   #pragma pop_macro("X")     What X is there, for each name in a piece.
    struct MacroState {
        std::string line;     // the #undef or #define that holds, or nothing
        bool pushed = false;  // between push_macro and pop_macro
    };
    using MacroStates = std::unordered_map<const Piece*, std::map<int, MacroState>>;
    static MacroStates macroStatesOf(const SourceFile& f) {
        std::map<int, std::string> now;
        std::map<int, std::vector<std::string>> outer;
        MacroStates states;
        for (const Piece& p : f.pieces) {
            if (p.kind == Kind::Directive) {
                const size_t open = p.name.find('"'), close = p.name.rfind('"');
                const bool push = p.name.rfind("#pragma push_macro", 0) == 0, pop = p.name.rfind("#pragma pop_macro", 0) == 0;
                if ((push || pop) && open < close) {
                    const int name = intern(p.name.substr(open + 1, close - open - 1));
                    std::vector<std::string>& before = outer[name];
                    if (push) {
                        before.push_back(now[name]);
                    } else if (!before.empty()) {
                        now[name] = before.back();
                        before.pop_back();
                    }
                } else if (p.name.rfind("#undef ", 0) == 0) {
                    now[intern(p.name.substr(7))] = p.name;
                }
            } else if (p.kind == Kind::Define) {
                now[intern(p.name)] = textOf(p.ids[0]);
            } else if (p.kind != Kind::Include) {
                static const int assertion = intern("assert"), quiet = intern("NDEBUG");
                for (const int token : p.ids) {
                    const int id = token == assertion ? quiet : token;  // assert(x) asks for NDEBUG
                    const auto it = now.find(id);
                    if (it == now.end() || it->second.empty()) continue;
                    const auto around = outer.find(id);
                    states[&p][id] = {it->second, around != outer.end() && !around->second.empty()};
                }
            }
        }
        return states;
    }

    // Code that left these lines, or came between them. The macro X of another header means something for it again.
    void macroStates() {
        std::map<const SourceFile*, MacroStates> known;
        const auto statesOf = [&](const Ref& r) -> const std::map<int, MacroState>& {
            static const std::map<int, MacroState> none;
            const auto [it, fresh] = known.try_emplace(r.file);
            if (fresh) it->second = macroStatesOf(*r.file);
            const auto states = it->second.find(r.piece);
            return states == it->second.end() ? none : states->second;
        };
        std::map<std::pair<std::string, std::string>, std::vector<Finding>> found;  // from, to
        for (const Ref& a : old_.refs) {
            if (a.partner < 0) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            const auto &was = statesOf(a), &now = statesOf(b);
            std::set<int> names;
            for (const auto* states : {&was, &now})
                for (const auto& [id, state] : *states)
                    if (state.pushed || (textOf(id) == "NDEBUG" && a.piece->file != b.piece->file) || (state.line.rfind("#undef ", 0) == 0 && a.piece->file != b.piece->file)) names.insert(id);
            for (const int id : names) {
                const auto w = was.find(id), n = now.find(id);
                const std::string before = w == was.end() ? std::string() : w->second.line, after = n == now.end() ? std::string() : n->second.line;
                if (before == after || textOf(id) == b.piece->name || !saidMacros_.insert(b.piece->file + textOf(id)).second) continue;
                const auto called = [](const std::string& line) { return "'" + shorten(line, 60) + "'"; };
                const std::string holds = after.empty() ? called(before) + " does not hold there any more" : called(after) + " holds there now" + (before.empty() ? "" : ", and not " + called(before));
                const bool asserts = textOf(id) == "NDEBUG" && std::find(a.piece->ids.begin(), a.piece->ids.end(), id) == a.piece->ids.end();
                found[{a.piece->file, b.piece->file}].push_back({label(*b.piece) + " uses '" + (asserts ? "assert" : textOf(id)) + "', and " + holds, placeOf(a), placeOf(b), {}});
            }
        }
        for (auto& [files, list] : found) {
            if (list.size() > 1) list[0].title += ". The same for " + std::to_string(list.size() - 1) + " more";
            out_.notes.push_back(std::move(list[0]));
        }
    }

    // Moved code that uses a macro or a file-local name which means something else in the new file.
    void fileLocalNames() {
        std::set<std::string>& said = saidMacros_;
        using Names = std::unordered_map<int, Key>;
        std::map<const SourceFile*, Names> cache;
        auto namesOf = [&](const SourceFile* f) -> const Names& {
            auto [it, fresh] = cache.try_emplace(f);
            if (!fresh) return it->second;
            for (const Piece& p : f->pieces) {
                const bool local = p.kind == Kind::Define ||
                                   ((p.kind == Kind::Function || p.kind == Kind::Variable) && !p.inClass() &&
                                    (p.unnamedSpace() || (!p.ids.empty() && textOf(p.ids[0]) == "static")));
                if (local) it->second[intern(p.name)] += tokenKey(p);
            }
            return it->second;
        };
        for (const Ref& a : old_.refs) {
            if (a.partner < 0 || a.piece->kind == Kind::Define) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            if (a.piece->file == b.piece->file) continue;
            const Names& was = namesOf(a.file);
            const Names& now = namesOf(b.file);
            for (int id : a.piece->ids) {
                auto n = now.find(id);
                if (n == now.end()) continue;
                auto w = was.find(id);
                if (w != was.end() && w->second == n->second) continue;
                if (textOf(id) == b.piece->name) continue;
                if (!said.insert(b.piece->file + textOf(id)).second) continue;
                out_.notes.push_back({"moved code uses '" + textOf(id) + "', which " + b.piece->file + " defines in its own way: " + label(*b.piece), placeOf(a), placeOf(b), {}});
            }
        }
    }

    // Code that stayed in its file, and a macro or a static function there that is another one now. The lines only changed places.
    void meaningsInPlace() {
        std::unordered_map<const SourceFile*, std::vector<std::pair<const Ref*, const Ref*>>> stayed;
        for (const Ref& a : old_.refs) {
            if (a.partner < 0) continue;
            const Ref& b = new_.refs[static_cast<size_t>(a.partner)];
            if (a.piece->file == b.piece->file) stayed[a.file].push_back({&a, &b});
        }
        for (const SourceFile& f : before_) {
            const auto it = stayed.find(&f);
            if (it == stayed.end()) continue;
            const SourceFile& g = *it->second[0].second->file;
            const Meanings was = namesIn(f, old_, new_), now = namesIn(g, new_, old_);
            std::set<int> said;
            for (const auto& [a, b] : it->second) {
                if (preprocessor(*a->piece)) continue;
                for (const int id : a->piece->ids) {
                    const auto w = was.find(id), n = now.find(id);
                    if (w == was.end() || n == now.end() || textOf(id) == b->piece->name || said.count(id)) continue;
                    if (sameMeaning(w->second, *a->piece, n->second, *b->piece)) continue;
                    said.insert(id);
                    out_.notes.push_back({label(*b->piece) + " stayed, but '" + textOf(id) + "' means something else there now", placeOf(*a), placeOf(*b), {}});
                }
            }
            // #define NDEBUG   says something to the headers after it.
            for (const auto& [a, b] : it->second) {
                if (a->piece->kind != Kind::Define || a->piece->ids != b->piece->ids) continue;
                for (const auto& [x, y] : it->second) {
                    if (x->piece->kind != Kind::Include || (x < a) == (y < b)) continue;
                    out_.notes.push_back({label(*b->piece) + " stands " + (y < b ? "after " : "before ") + label(*y->piece) + " now", placeOf(*a), placeOf(*b), {}});
                    break;
                }
            }
        }
    }

    // The lines of a file that give a name its meaning there. Only lines that the other side has as well: the others are reported anyway.
    using Meanings = std::unordered_map<int, std::vector<const Piece*>>;
    static Meanings namesIn(const SourceFile& f, const Side& side, const Side& others) {
        Meanings names;
        for (const Piece& p : f.pieces) {
            const bool local = (p.kind == Kind::Function || p.kind == Kind::Variable) && !p.inClass() && (p.unnamedSpace() || textOf(p.ids[0]) == "static");
            const bool undef = p.kind == Kind::Directive && p.name.rfind("#undef ", 0) == 0;
            if (!local && !undef && p.kind != Kind::Define) continue;
            const int partner = side.refs[static_cast<size_t>(side.index.at(&p))].partner;
            if (partner >= 0 && others.refs[static_cast<size_t>(partner)].piece->ids == p.ids) names[intern(undef ? p.name.substr(7) : p.name)].push_back(&p);
        }
        return names;
    }

    // The last #define or #undef before the piece is the same one, and no static function took the place of another.
    static bool sameMeaning(const std::vector<const Piece*>& was, const Piece& a, const std::vector<const Piece*>& now, const Piece& b) {
        const auto macro = [](const std::vector<const Piece*>& lines, const Piece& at) {
            Key last;
            for (const Piece* p : lines)
                if (preprocessor(*p) && p < &at) last = p->condition + "\n" + tokenKey(*p);
            return last;
        };
        const auto other = [](const std::vector<const Piece*>& some, const std::vector<const Piece*>& all) {  // a function that all does not have
            return std::any_of(some.begin(), some.end(), [&](const Piece* p) { return !preprocessor(*p) && std::none_of(all.begin(), all.end(), [&](const Piece* q) { return p->ids == q->ids; }); });
        };
        return macro(was, a) == macro(now, b) && !(other(was, now) && other(now, was));
    }

    void comments() {
        std::map<std::string, int> count;
        for (const SourceFile& f : before_)
            for (const std::string& c : f.comments) ++count[c];
        for (const SourceFile& f : after_)
            for (const std::string& c : f.comments) --count[c];
        int less = 0, more = 0;
        for (const auto& [text, n] : count) (n > 0 ? less : more) += n > 0 ? n : -n;
        out_.comments = std::max(less, more);
    }

    static constexpr std::array<const char*, 3> kWarnings = {"#pragma warning", "#pragma GCC diagnostic", "#pragma clang diagnostic"};
    static constexpr int kExplained = -2;
    static constexpr int kPart = -3;

    struct SpaceChange {
        int count = 0;
        Finding first;
    };

    const std::vector<SourceFile>& before_;
    const std::vector<SourceFile>& after_;
    mutable std::unordered_map<std::string, const SourceFile*> pathsBefore_, pathsAfter_;
    std::set<std::string> saidIncluded_;  // pragma and header
    std::set<std::string> saidFar_;
    std::map<std::string, std::string> renamed_;  // see findRenamed  // headers of headers that have a note about a state
    std::map<std::pair<std::string, bool>, std::vector<char>> readersOf_;  // #include line that leaves a pragma open, and whether it is an old one -> files
    const Repository& repository_;
    Side old_, new_;
    std::vector<const SourceFile*> oldUnread_, newUnread_;  // files that could not be taken apart
    std::pair<size_t, size_t> words_;  // the differences that compareEntities found: from, to
    std::map<const SourceFile*, std::vector<std::string>> opened_;
    std::unordered_map<const Piece*, std::string> homes_;
    std::unordered_map<const Piece*, const Piece*> declared_;  // a definition outside of its class -> its declaration, see findDeclared
    std::map<std::pair<std::string, std::string>, SpaceChange> namespaceChanges_;
    std::optional<bool> onlyC_;
    World world_;
    bool askedForWorld_ = false;
    std::set<std::string> saidMacros_;  // file + macro that has a note
    std::set<int> told_;  // changed functions that splitFunctions already reported
    Report out_;
};

}  // namespace

bool canMean(const std::string& name, const std::string& path) {
    std::string_view tail = name;
    while (tail.starts_with("../") || tail.starts_with("./")) tail.remove_prefix(tail.find('/') + 1);
    return pathEndsWith(path, tail) || (path.find('/') != std::string::npos && pathEndsWith(tail, path));
}

namespace {

bool hasMacroInFront(const Piece& p) { return p.head.ok && !p.head.type.empty() && isShouting(textOf(p.head.type[0])); }

// #define LIB_INLINE inline   for a header alone, and   #define LIB_INLINE   for a library. LIB_INLINE void f() { }   is   inline void f() { }   or   void f() { }.
// The macros in front of functions that this change touches, whose text is empty or has only these words wherever somebody defines them, and whether it is static somewhere.
std::map<std::string, bool> inlineMacros(const std::vector<SourceFile>& before, const std::vector<SourceFile>& after, const Repository& repository) {
    if (!repository.definitions) return {};
    std::unordered_map<Key, int> sides;
    std::vector<const Piece*> functions;
    bool any = false;
    for (const auto* files : {&before, &after})
        for (const SourceFile& file : *files)
            for (const Piece& p : file.pieces) {
                if (!p.head.ok) continue;
                functions.push_back(&p);
                sides[tokenKey(p)] |= files == &before ? 1 : 2;
                any = any || hasMacroInFront(p);
            }
    if (!any) return {};
    std::set<Ids> names;
    for (const Piece* p : functions)
        if (sides[tokenKey(*p)] != 3) names.insert(p->head.name);
    std::set<std::string> macros;
    for (const Piece* p : functions)
        if (hasMacroInFront(*p) && names.count(p->head.name)) macros.insert(textOf(p->head.type[0]));
    if (macros.empty()) return {};

    std::vector<Definition> all = repository.definitions({macros.begin(), macros.end()});
    for (const SourceFile& file : before)
        for (Definition& d : definitionsOf(file.path, file.text)) all.push_back(std::move(d));
    std::map<std::string, bool> found;
    std::set<std::string> other;
    for (const Definition& d : all) {
        if (!macros.count(d.name) || d.undefines) continue;
        std::istringstream words(d.value);
        bool isInline = false, isStatic = false, known = templateOf(d.path).empty();
        for (std::string word; words >> word;) {
            if (word == "inline" || word == "__inline" || word == "__inline__") isInline = true;
            else if (word == "static") isStatic = true;
            else if (word != "extern") known = false;
        }
        if (!known) other.insert(d.name);
        else if (isInline || isStatic) found[d.name] = found[d.name] || isStatic;
    }
    for (const std::string& name : other) found.erase(name);
    return found;
}

// The same files, with these macros where inline and static stand.
std::vector<SourceFile> withLinkage(std::vector<SourceFile> files, const std::map<std::string, bool>& macros) {
    for (SourceFile& file : files)
        for (Piece& p : file.pieces) {
            if (!hasMacroInFront(p)) continue;
            const auto it = macros.find(textOf(p.head.type[0]));
            if (it == macros.end() || (it->second && p.inClass())) continue;  // static means something else in a class
            p.head.linkage.push_back(it->first);
            if (it->second) p.head.linkage.push_back("static");
            p.head.type.erase(p.head.type.begin());
        }
    return files;
}

// namespace A {   #include "a.ipp"   }   puts all code of a.ipp into A. The same with a class A.
class IncludedInside {
public:
    using Scopes = std::vector<Scope>;

    IncludedInside(const std::vector<SourceFile>& files, const Repository& repository) : repository_(repository) {
        for (const SourceFile& f : files) byName_[lastName(f.path)].push_back(&f.path);
        for (const SourceFile& f : files) add(f);
    }

    // The files of the change that one of these lines includes inside of a namespace or a class.
    const std::set<std::string>& asked() const { return asked_; }

    // Nobody can tell what the files that did not change include.
    void unknown(const std::set<std::string>& asked) {
        for (const std::string& path : asked) known_[path] = {named("what includes " + path)};
        lines_.clear();
    }

    void add(const SourceFile& f) {
        for (const Piece& p : f.pieces) {
            if (p.kind != Kind::Include) continue;
            const std::string name = includeName(p.name);
            const std::vector<std::string> paths = meant(f.path, name);
            const bool sure = paths.size() == 1 && (paths[0] == beside(f.path, name) || !repository_.files || repository_.files(name).size() < 2);
            for (const std::string& path : paths) {
                lines_[path].push_back({f.path, p.scopes, sure});
                if (std::any_of(p.scopes.begin(), p.scopes.end(), counts)) asked_.insert(path);
            }
        }
    }

    // The namespaces and classes around all #include lines of this file. Empty when there are none, or when nobody knows which file a line means.
    // When the lines do not agree, a name that stands for all of their places. Code that leaves the file gets other names then.
    const Scopes& of(const std::string& path) {
        const auto [it, fresh] = known_.try_emplace(path);  // empty for now, for files that include each other
        const auto lines = lines_.find(path);
        if (!fresh || lines == lines_.end()) return it->second;
        std::map<std::string, Scopes> all, sure;
        for (const Line& line : lines->second) {
            Scopes here = of(line.from);
            std::copy_if(line.scopes.begin(), line.scopes.end(), std::back_inserter(here), counts);
            const std::string text = written(here);
            if (line.sure) sure[text] = here;
            all[text] = std::move(here);
        }
        if (all.size() == 1) return it->second = std::move(all.begin()->second);
        if (sure.size() < 2) return it->second;
        std::string places;
        for (const auto& [text, scopes] : sure) places += (places.empty() ? "" : " or ") + (text.empty() ? "none" : text);
        return it->second = {named(places + ", by its #include lines")};
    }

    bool any() const { return !asked_.empty() || !known_.empty(); }

    static std::string lastName(const std::string& path) { return path.substr(path.rfind('/') + 1); }

private:
    struct Line {
        std::string from;
        Scopes scopes;
        bool sure = false;  // it can mean no other file
    };

    static bool counts(const Scope& s) { return s.what != Scope::What::Language; }

    static Scope named(const std::string& name) {
        Scope scope;
        scope.name = "{" + name + "}";
        return scope;
    }

    static std::string written(const Scopes& scopes) {
        std::string all;
        for (const Scope& s : scopes) all += (all.empty() ? "" : "::") + s.name + (s.words.empty() ? "" : " " + s.words) + (s.isInline ? " inline" : "") + (s.what == Scope::What::Class ? " " + s.access : "");
        return all;
    }

    static std::string beside(const std::string& from, const std::string& name) { return plainPath(from.substr(0, from.rfind('/') + 1) + name); }

    // The files of the change that this line can mean.
    std::vector<std::string> meant(const std::string& from, const std::string& name) const {
        std::vector<std::string> all;
        const auto same = name.empty() ? byName_.end() : byName_.find(lastName(name));
        if (same == byName_.end()) return all;
        const std::string next = beside(from, name);
        for (const std::string* path : same->second) {
            if (*path == next) return {next};
            if (canMean(name, *path)) all.push_back(*path);
        }
        return all;
    }

    const Repository& repository_;
    std::unordered_map<std::string, std::vector<const std::string*>> byName_;
    std::map<std::string, std::vector<Line>> lines_;  // file -> each #include that can mean it
    std::set<std::string> asked_;
    std::map<std::string, Scopes> known_;
};

// Whether an #include of one of these files comes after an opening bracket.
bool includesInBrackets(const std::string& text, const std::set<std::string>& names) {
    const size_t bracket = text.find('{');
    for (size_t at = bracket == std::string::npos ? bracket : text.find("include", bracket); at != std::string::npos; at = text.find("include", at + 1)) {
        const std::string line = text.substr(at + 7, text.find('\n', at) - at - 7);
        const size_t from = line.find_first_of("\"<"), to = from == std::string::npos ? from : line.find_first_of("\">", from + 1);
        if (to != std::string::npos && names.count(IncludedInside::lastName(line.substr(from + 1, to - from - 1)))) return true;
    }
    return false;
}

}  // namespace

Report compare(const std::vector<SourceFile>& before, const std::vector<SourceFile>& after, const Repository& repository) {
    std::optional<std::vector<FileLines>> others;
    bool asked = false;
    const auto unchanged = [&]() -> const std::vector<FileLines>* {
        if (!asked && repository.directives) {
            others = repository.directives();
            std::unordered_set<std::string> changed;
            for (const auto* files : {&before, &after})
                for (const SourceFile& f : *files) changed.insert(f.path);
            if (others) std::erase_if(*others, [&](const FileLines& f) { return changed.count(f.path) > 0; });
        }
        asked = true;
        return others ? &*others : nullptr;
    };
    IncludedInside insideBefore(before, repository), insideAfter(after, repository);
    std::set<std::string> parts = insideBefore.asked();
    parts.insert(insideAfter.asked().begin(), insideAfter.asked().end());
    // A header without a guard may be a part of something, also when the file around it did not change.
    if (std::max(before.size(), after.size()) > 1 || (!before.empty() && !after.empty() && before[0].path != after[0].path))
        for (const auto* files : {&before, &after})
            for (const SourceFile& f : *files)
                if (!f.guarded && !isMainFile(f.path)) parts.insert(f.path);
    if (!parts.empty() && repository.text) {
        const std::vector<FileLines>* const all = unchanged();
        if (!all) {
            std::set<std::string> known = insideBefore.asked();
            known.insert(insideAfter.asked().begin(), insideAfter.asked().end());
            insideBefore.unknown(known);
            insideAfter.unknown(known);
        } else {
            std::set<std::string> names;
            for (const std::string& path : parts) names.insert(IncludedInside::lastName(path));
            std::vector<std::string> paths;
            for (const FileLines& f : *all)
                if (std::any_of(f.includes.begin(), f.includes.end(), [&](const std::string& name) { return names.count(IncludedInside::lastName(name)) > 0; })) paths.push_back(f.path);
            const bool certain = !insideBefore.asked().empty() || !insideAfter.asked().empty();
            std::vector<SourceFile> read;
            bool more = certain;
            for (const auto& [path, text] : repository.texts ? repository.texts(paths) : std::map<std::string, std::string>()) {
                more = more || includesInBrackets(text, names);
                read.push_back(readSource(path, text));
            }
            for (const SourceFile& f : read) {
                if (!more) break;
                insideBefore.add(f);
                insideAfter.add(f);
            }
        }
    }
    const std::map<std::string, bool> macros = inlineMacros(before, after, repository);
    if (macros.empty() && !insideBefore.any() && !insideAfter.any()) return Comparer(before, after, repository).run();
    const auto changed = [&](const std::vector<SourceFile>& files, IncludedInside& inside) {
        std::vector<SourceFile> all = files;
        for (SourceFile& f : all) {
            const std::vector<Scope>& scopes = inside.of(f.path);
            if (scopes.empty()) continue;
            // Labels like  public:  and the name of a constructor mean something only in a class.
            const bool inClass = std::any_of(scopes.begin(), scopes.end(), [](const Scope& s) { return s.what == Scope::What::Class; });
            SourceFile again = inClass ? readAgain(f, scopes) : SourceFile();
            if (inClass && (again.error.empty() || !f.error.empty())) {
                f = std::move(again);
            } else {
                for (Piece& p : f.pieces) p.scopes.insert(p.scopes.begin(), scopes.begin(), scopes.end());
            }
        }
        return withLinkage(std::move(all), macros);
    };
    const std::vector<SourceFile> old = changed(before, insideBefore), now = changed(after, insideAfter);
    Report report = Comparer(old, now, repository).run();
    for (const auto* files : {&old, &now})
        for (const SourceFile& f : *files) {
            const auto& side = files == &old ? now : old;
            const auto other = std::find_if(side.begin(), side.end(), [&](const SourceFile& o) { return o.path == f.path; });
            if (f.lastAccess.empty() || (other != side.end() && other->lastAccess == f.lastAccess)) continue;
            const Place end{f.path, static_cast<int>(f.lines.size())};
            report.differences.push_back({"what comes after the #include of " + f.path + " in its class is " + (files == &old ? "not " : "") + f.lastAccess.substr(0, f.lastAccess.size() - 1) + " now", files == &old ? end : Place{}, files == &now ? end : Place{}, {}});
            report.verdict = Verdict::No;
        }
    return report;
}

}  // namespace rsmo
