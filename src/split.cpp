// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "split.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <iterator>
#include <numeric>
#include <set>
#include <utility>

#include "lexer.h"

namespace rsmo {

namespace {

bool isBlank(const std::string& line) { return line.find_first_not_of(" \t\r\n\f\v") == std::string::npos; }

std::string indentOf(const std::string& line) { return line.substr(0, std::min(line.find_first_not_of(" \t"), line.size())); }

std::vector<std::string> linesIn(const std::string& text) {
    std::vector<std::string> lines;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size() - 1);
        lines.push_back(text.substr(at, end + 1 - at));
        at = end + 1;
    }
    return lines;
}

// Which lines start inside of a /* comment */. Counted from 1.
std::vector<bool> insideComments(const std::vector<std::string>& lines) {
    std::vector<bool> inside(lines.size() + 2, false);
    std::string raw;  // the end of the raw string that is open:  )x"
    bool comment = false;
    for (size_t n = 0; n < lines.size(); ++n) {
        const std::string& s = lines[n];
        inside[n + 1] = comment;
        for (size_t i = 0; i < s.size(); ++i) {
            if (comment || !raw.empty()) {
                const size_t end = s.find(comment ? "*/" : raw, i);
                if (end == std::string::npos) break;
                i = end + (comment ? 1 : raw.size() - 1);
                comment = false;
                raw.clear();
            } else if (s.compare(i, 2, "//") == 0) {
                break;
            } else if (s.compare(i, 2, "/*") == 0) {
                comment = true;
                ++i;
            } else if (s[i] == '"' && i > 0 && s[i - 1] == 'R' && s.find('(', i) != std::string::npos) {
                const size_t open = s.find('(', i);
                raw = ")" + s.substr(i + 1, open - i - 1) + "\"";
                i = open;
            } else if (s[i] == '"' || (s[i] == '\'' && (i == 0 || !std::isalnum(static_cast<unsigned char>(s[i - 1]))))) {
                const char quote = s[i];
                for (++i; i < s.size() && s[i] != quote; ++i)
                    if (s[i] == '\\') ++i;
            }
        }
    }
    return inside;
}

bool sameTokens(const std::string& a, const std::string& b) {
    const LexResult x = lex(a), y = lex(b);
    return x.error == y.error && std::equal(x.tokens.begin(), x.tokens.end(), y.tokens.begin(), y.tokens.end(), [](const Token& s, const Token& t) { return s.id == t.id; });
}

// The text with the indentation of its new place.
std::string indented(const std::string& text, const std::string& was, const std::string& now) {
    if (was == now) return text;
    const bool more = now.starts_with(was), less = was.starts_with(now);
    if (!more && !less) return text;
    const std::string part = more ? now.substr(was.size()) : was.substr(now.size());
    std::string out;
    for (const std::string& line : linesIn(text)) {
        if (more) {
            out += isBlank(line) || line[0] == '#' ? line : part + line;
        } else {
            size_t same = 0;
            while (same < part.size() && same < line.size() && line[same] == part[same]) ++same;
            out += line.substr(same);
        }
    }
    return sameTokens(text, out) ? out : text;  // the lines of a raw string must stay as they are
}

std::string lastPart(const std::string& path) { return path.substr(path.find_last_of("/\\") + 1); }

// x.h for  #include "a/x.h"
std::string includedFile(const std::string& directive) {
    const size_t from = directive.find_first_of("<\""), to = directive.find_last_of(">\"");
    return from == std::string::npos || to <= from ? std::string() : lastPart(directive.substr(from + 1, to - from - 1));
}

}  // namespace

int MoveSplit::Side::blockAt(const Place& place) const {
    const auto file = byPath.find(place.file);
    if (file == byPath.end() || place.line < 1) return kNone;
    const File& f = files[static_cast<size_t>(file->second)];
    return static_cast<size_t>(place.line) < f.owner.size() ? f.owner[static_cast<size_t>(place.line)] : kNone;
}

// Which lines belong to which piece.
void MoveSplit::read(Side& side, int number) {
    File& f = side.files[static_cast<size_t>(number)];
    f.lines = linesIn(f.source.text);
    f.owner.assign(f.lines.size() + 2, kNone);
    f.readable = f.source.error.empty();
    if (!f.readable) return;
    const auto lineAt = [&](int line) -> const std::string& { return f.lines[static_cast<size_t>(line) - 1]; };
    const int count = static_cast<int>(f.lines.size());

    // Where a token ends. A line of the preprocessor goes on after a backslash, and a raw string can have many lines.
    const auto endOf = [&](const Token& t) {
        int line = t.line + static_cast<int>(std::count(t.text().begin(), t.text().end(), '\n'));
        if (isDirective(t.text()))
            for (; line < count; ++line) {
                const std::string& s = lineAt(line);
                const size_t end = s.find_last_not_of("\r\n");
                if (end == std::string::npos || s[end] != '\\') break;
            }
        return std::min(line, count);
    };

    std::vector<bool> hasCode(f.lines.size() + 2, false);
    for (const Token& t : lex(f.source.text).tokens) hasCode[static_cast<size_t>(std::min(t.line, count))] = true;

    const std::vector<bool> inside = insideComments(f.lines);
    std::vector<Block> found;
    for (const Piece& p : f.source.pieces) {
        Block b;
        b.file = number;
        b.pieces = {&p};
        b.codeLine = p.tokens[0].line;
        size_t split = p.tokens.size();
        if (p.kind == Kind::Class)
            for (size_t i = 0; i + 1 < p.tokens.size() && split == p.tokens.size(); ++i)
                if (p.tokens[i].text() == "{" && (p.tokens[i + 1].text() == "}" || p.tokens[i + 1].text() == "@end")) split = i;
        b.head = {p.tokens[0].line, endOf(p.tokens[std::min(split, p.tokens.size() - 1)])};
        if (split < p.tokens.size()) b.tail = {p.tokens[split + 1].line, endOf(p.tokens.back())};
        for (const Token& t : p.tokens)
            if (split == p.tokens.size()) b.head.last = std::max(b.head.last, endOf(t));
        if (!b.tail.empty() && b.tail.first <= b.head.last) {
            b.head.last = std::max(b.head.last, b.tail.last);
            b.tail = {};
        }
        for (Lines* part : {&b.head, &b.tail})  // a comment that starts behind the code
            while (!part->empty() && part->last < count && inside[static_cast<size_t>(part->last) + 1]) ++part->last;
        found.push_back(std::move(b));
    }
    std::stable_sort(found.begin(), found.end(), [](const Block& a, const Block& b) { return a.head.first != b.head.first ? a.head.first < b.head.first : a.last() > b.last(); });

    // Blocks that share a line are one block. A class that shares one with a member takes all members with it.
    std::vector<Block> blocks;
    std::vector<size_t> open;  // the classes around the current line
    for (Block& b : found) {
        while (!open.empty() && b.head.first > blocks[open.back()].last()) open.pop_back();
        size_t with = blocks.size();
        for (const size_t c : open)
            if (blocks[c].tail.empty() || b.head.first <= blocks[c].head.last || b.last() >= blocks[c].tail.first) {
                with = c;
                break;
            }
        if (with == blocks.size() && !blocks.empty() && b.head.first <= blocks.back().last() && blocks.back().tail.empty()) with = blocks.size() - 1;
        if (with == blocks.size()) {
            if (!open.empty()) b.parent = static_cast<int>(open.back());
            blocks.push_back(std::move(b));
            if (!blocks.back().tail.empty()) open.push_back(with);
            continue;
        }
        Block& into = blocks[with];
        const int last = std::max(into.last(), b.last());
        while (blocks.size() > with + 1) {  // the members before this one
            into.pieces.insert(into.pieces.end(), blocks[with + 1].pieces.begin(), blocks[with + 1].pieces.end());
            blocks.erase(blocks.begin() + static_cast<std::ptrdiff_t>(with) + 1);
        }
        into.pieces.insert(into.pieces.end(), b.pieces.begin(), b.pieces.end());
        into.head.last = last;
        into.tail = {};
        while (!open.empty() && open.back() > with) open.pop_back();
        if (open.empty() || open.back() != with) open.push_back(with);
    }

    const int base = static_cast<int>(side.blocks.size());
    for (Block& b : blocks) {
        const int name = static_cast<int>(side.blocks.size());
        if (b.parent != kNone) b.parent += base;
        for (const Piece* p : b.pieces) {
            b.ids.insert(b.ids.end(), p->ids.begin(), p->ids.end());
            b.ids.push_back(kNone);
        }
        const Piece& p = *b.pieces[0];
        for (const Scope& s : p.scopes) b.surroundings += s.name + (s.what == Scope::What::Class ? " " + s.access : "") + "{";
        b.surroundings += p.condition;
        for (const Lines& part : {b.head, b.tail})
            for (int line = part.first; line <= part.last; ++line) f.owner[static_cast<size_t>(line)] = name;
        int above = b.head.first;
        while (above > 1 && f.owner[static_cast<size_t>(above) - 1] == kNone && !hasCode[static_cast<size_t>(above) - 1] && (inside[static_cast<size_t>(above)] || !isBlank(lineAt(above - 1)))) --above;
        if (!inside[static_cast<size_t>(above)])
            while (b.head.first > above) f.owner[static_cast<size_t>(--b.head.first)] = name;
        f.blocks.push_back(name);
        side.blocks.push_back(std::move(b));
    }
}

// Lines like #include can come and go with a move. They are no code that somebody moves.
bool MoveSplit::isCode(const Block& b) {
    return std::any_of(b.pieces.begin(), b.pieces.end(), [](const Piece* p) { return p->kind != Kind::Include && p->kind != Kind::ForwardClass && p->kind != Kind::Directive; });
}

std::string MoveSplit::nameOf(const Block& b) {
    const Piece& p = *b.pieces[0];
    std::string name = std::string(kindName(p.kind)) + " ";
    for (const Scope& s : p.scopes)
        if (s.what != Scope::What::Language) name += s.name + "::";
    if (p.head.ok) {
        for (const int id : p.head.qualifier) name += rsmo::textOf(id);
        if (!p.head.qualifier.empty() && !name.ends_with("::")) name += "::";
        for (const int id : p.head.name) name += rsmo::textOf(id);
        return name;
    }
    return name + p.name;
}

// Without white space, to see whether somebody only changed the indentation.
std::string MoveSplit::packed(const std::string& text) {
    std::string out;
    std::copy_if(text.begin(), text.end(), std::back_inserter(out), [](char c) { return c != ' ' && c != '\t' && c != '\r' && c != '\n'; });
    return out;
}

MoveSplit::MoveSplit(const std::vector<ChangedFile>& files, const Report& whole) {
    for (const ChangedFile& f : files)
        for (const bool isNew : {false, true}) {
            if (isNew ? !f.hasNew : !f.hasOld) continue;
            Side& side = isNew ? new_ : old_;
            side.byPath[f.path] = static_cast<int>(side.files.size());
            File file;
            file.path = f.path;
            file.source = readSource(f.path, isNew ? f.newText : f.oldText);
            side.files.push_back(std::move(file));
        }
    for (Side* side : {&old_, &new_})
        for (size_t i = 0; i < side->files.size(); ++i) read(*side, static_cast<int>(i));
    // A file that only one side can read has no blocks there, so its code would look new.
    for (File& f : new_.files) {
        const auto was = old_.byPath.find(f.path);
        if (was == old_.byPath.end()) continue;
        File& before = old_.files[static_cast<size_t>(was->second)];
        if (before.readable && f.readable) continue;
        before.readable = f.readable = false;
        for (File* one : {&before, &f}) {
            one->blocks.clear();
            std::fill(one->owner.begin(), one->owner.end(), kNone);
        }
    }
    pairUp(whole);
    choose(whole);
}

void MoveSplit::pair(int oldBlock, int newBlock) {
    old_.blocks[static_cast<size_t>(oldBlock)].partner = newBlock;
    new_.blocks[static_cast<size_t>(newBlock)].partner = oldBlock;
}

void MoveSplit::pairUp(const Report& whole) {
    using Key = std::pair<std::string, Ids>;
    const auto pathOf = [](const Side& side, const Block& b) { return side.files[static_cast<size_t>(b.file)].path; };
    const auto match = [&](bool onlyCode, const std::function<Key(const Side&, const Block&)>& keyOf) {
        std::map<Key, std::vector<int>> waiting;
        const auto each = [&](Side& side, const std::function<void(int, const Key&)>& use) {
            for (const File& f : side.files)
                for (const int i : f.blocks) {
                    const Block& b = side.blocks[static_cast<size_t>(i)];
                    if (b.partner == kNone && (!onlyCode || isCode(b))) use(i, keyOf(side, b));
                }
        };
        each(old_, [&](int i, const Key& key) { waiting[key].push_back(i); });
        for (auto& [key, some] : waiting) std::reverse(some.begin(), some.end());
        std::vector<std::pair<int, int>> pairs;
        each(new_, [&](int i, const Key& key) {
            const auto it = waiting.find(key);
            if (it == waiting.end() || it->second.empty()) return;
            pairs.emplace_back(it->second.back(), i);
            it->second.pop_back();
        });
        for (const auto& [a, b] : pairs) pair(a, b);
    };
    match(false, [&](const Side& s, const Block& b) { return Key(pathOf(s, b) + "\n" + b.surroundings, b.ids); });
    match(true, [&](const Side& s, const Block& b) { return Key(pathOf(s, b) + "\n" + b.pieces[0]->classes(), b.ids); });
    // The same code can come from more than one file. A new file takes it from the one that it has the most of.
    std::map<Key, std::set<int>> holders;
    for (size_t i = 0; i < old_.files.size(); ++i)
        for (const int k : old_.files[i].blocks)
            if (const Block& b = old_.blocks[static_cast<size_t>(k)]; b.partner == kNone && isCode(b)) holders[Key(b.surroundings, b.ids)].insert(static_cast<int>(i));
    std::map<std::string, std::string> origin;
    for (const File& f : new_.files) {
        std::map<int, int> shared;
        for (const int k : f.blocks)
            if (const Block& b = new_.blocks[static_cast<size_t>(k)]; b.partner == kNone && isCode(b))
                if (const auto it = holders.find(Key(b.surroundings, b.ids)); it != holders.end())
                    for (const int file : it->second) ++shared[file];
        std::pair<int, bool> most;
        for (const auto& [file, many] : shared) {
            const std::string& path = old_.files[static_cast<size_t>(file)].path;
            if (const std::pair now(many, !new_.byPath.count(path)); now > most) most = now, origin[f.path] = path;
        }
    }
    match(true, [&](const Side& s, const Block& b) {
        const auto from = &s == &new_ ? origin.find(pathOf(s, b)) : origin.end();
        return Key((from != origin.end() ? from->second : pathOf(s, b)) + "\n" + b.surroundings, b.ids);
    });
    match(true, [](const Side&, const Block& b) { return Key(b.surroundings, b.ids); });
    match(true, [](const Side&, const Block& b) { return Key(b.pieces[0]->classes(), b.ids); });
    for (const auto* list : {&whole.differences, &whole.adjusted})
        for (const Finding& x : *list) {
            const int a = old_.blockAt(x.oldAt), b = new_.blockAt(x.newAt);
            if (a == kNone || b == kNone || old_.blocks[static_cast<size_t>(a)].partner != kNone || new_.blocks[static_cast<size_t>(b)].partner != kNone) continue;
            if (old_.blocks[static_cast<size_t>(a)].pieces[0]->kind == new_.blocks[static_cast<size_t>(b)].pieces[0]->kind) pair(a, b);
        }
    match(true, [&](const Side& s, const Block& b) { return Key(pathOf(s, b) + "\n" + nameOf(b), {}); });
    match(true, [](const Side&, const Block& b) { return Key(nameOf(b), {}); });
}

// A function with a body that left its class for another place in the same file, or came into the class.
bool MoveSplit::isReshaped(int newBlock) const {
    const Block& now = new_.blocks[static_cast<size_t>(newBlock)];
    if (now.partner == kNone) return false;
    return (old_.blocks[static_cast<size_t>(now.partner)].parent == kNone) != (now.parent == kNone);
}

bool MoveSplit::isMove(int newBlock) const {
    const Block& now = new_.blocks[static_cast<size_t>(newBlock)];
    if (now.partner == kNone || how_[static_cast<size_t>(newBlock)] == Written::Nowhere) return false;
    return isReshaped(newBlock) || old_.files[static_cast<size_t>(old_.blocks[static_cast<size_t>(now.partner)].file)].path != new_.files[static_cast<size_t>(now.file)].path;
}

bool MoveSplit::moves() const {
    for (size_t i = 0; i < new_.blocks.size(); ++i) {
        const Block& now = new_.blocks[i];
        if (isMove(static_cast<int>(i)) && old_.files[static_cast<size_t>(old_.blocks[static_cast<size_t>(now.partner)].file)].path != new_.files[static_cast<size_t>(now.file)].path) return true;
    }
    return false;
}

bool MoveSplit::wentAway(int oldBlock) const {
    const int now = old_.blocks[static_cast<size_t>(oldBlock)].partner;
    return now != kNone && isMove(now);
}

// A file that got a new name starts from its old text, so that the first patch has nothing but the new name when this is possible.
void MoveSplit::findBasis() {
    basis_.assign(new_.files.size(), kNone);
    for (size_t i = 0; i < new_.files.size(); ++i) {
        const File& f = new_.files[i];
        const auto same = old_.byPath.find(f.path);
        if (same != old_.byPath.end()) {
            basis_[i] = same->second;
            continue;
        }
        std::map<int, size_t> from;
        for (const int b : f.blocks)
            if (isMove(b)) ++from[old_.blocks[static_cast<size_t>(new_.blocks[static_cast<size_t>(b)].partner)].file];
        for (const auto& [file, many] : from) {
            const File& was = old_.files[static_cast<size_t>(file)];
            if (new_.byPath.count(was.path) || std::find(basis_.begin(), basis_.end(), file) != basis_.end()) continue;
            const auto code = static_cast<size_t>(std::count_if(was.blocks.begin(), was.blocks.end(), [&](int b) { return isCode(old_.blocks[static_cast<size_t>(b)]); }));
            if (many * 2 > code && (basis_[i] == kNone || many > from[basis_[i]])) basis_[i] = file;
        }
    }
}

// Whether the middle has this new file: code goes there, or it declares such code.
bool MoveSplit::isWanted(int newFile) const {
    const std::vector<int>& blocks = new_.files[static_cast<size_t>(newFile)].blocks;
    return std::any_of(blocks.begin(), blocks.end(), [&](int i) {
        const Block& b = new_.blocks[static_cast<size_t>(i)];
        return isMove(i) || (b.partner == kNone && how_[static_cast<size_t>(i)] != Written::Nowhere && b.pieces[0]->kind == Kind::Declaration && speaksOfMoved(b, new_));
    });
}

// Whether an #include or a declaration has to do with the code that moves.
bool MoveSplit::speaksOfMoved(const Block& b, const Side& side) const {
    const Piece& p = *b.pieces[0];
    const Side& other = &side == &new_ ? old_ : new_;
    if (p.kind == Kind::Include) {
        const std::string name = includedFile(p.tokens[0].text());
        if (name.empty()) return false;
        for (size_t i = 0; i < side.files.size(); ++i) {
            const File& f = side.files[i];
            if (other.byPath.count(f.path) || lastPart(f.path) != name) continue;
            return &side == &new_ ? isWanted(static_cast<int>(i)) : std::any_of(f.blocks.begin(), f.blocks.end(), [&](int k) { return wentAway(k); });
        }
        return false;
    }
    const auto bare = [](const Piece& piece) { return piece.head.ok ? join(piece.head.name) : piece.name; };
    const std::string name = bare(p);
    for (size_t i = 0; i < new_.blocks.size() && !name.empty(); ++i)
        if (isMove(static_cast<int>(i)) && new_.blocks[i].pieces[0]->kind != Kind::Declaration && bare(*new_.blocks[i].pieces[0]) == name) return true;
    return false;
}

void MoveSplit::choose(const Report& whole) {
    how_.assign(new_.blocks.size(), Written::New);
    dropped_.assign(old_.blocks.size(), false);
    needed_.assign(old_.blocks.size(), false);
    std::set<int> changed, gone;
    for (const Finding& x : whole.differences) {
        changed.insert(new_.blockAt(x.newAt));
        gone.insert(old_.blockAt(x.oldAt));
    }
    for (const File& f : new_.files)
        for (const int i : f.blocks) {
            const Block& now = new_.blocks[static_cast<size_t>(i)];
            Written& how = how_[static_cast<size_t>(i)];
            if (now.partner == kNone) {
                if (changed.count(i)) how = Written::Nowhere;
                continue;
            }
            const Block& was = old_.blocks[static_cast<size_t>(now.partner)];
            if (was.ids == now.ids) {
                const bool same = packed(textOf(old_, was, was.head) + textOf(old_, was, was.tail)) == packed(textOf(new_, now, now.head) + textOf(new_, now, now.tail));
                if (!same || !isMove(i)) how = Written::Old;
            } else if (changed.count(i) || gone.count(now.partner)) {
                const Head &a = was.pieces[0]->head, &b = now.pieces[0]->head;
                const bool otherHead = a.ok && b.ok && was.ids.size() - a.rest.size() != now.ids.size() - b.rest.size();
                how = isMove(i) && otherHead && !withOldBody(was, now).empty() ? Written::OldBody : Written::Old;
            }
        }
    findBasis();
    // The #include lines of a file with a new name
    for (size_t i = 0; i < new_.files.size(); ++i) {
        if (basis_[i] == kNone || old_.files[static_cast<size_t>(basis_[i])].path == new_.files[i].path) continue;
        for (const int was : old_.files[static_cast<size_t>(basis_[i])].blocks)
            for (const int now : new_.files[i].blocks) {
                const Block &a = old_.blocks[static_cast<size_t>(was)], &b = new_.blocks[static_cast<size_t>(now)];
                if (a.partner == kNone && b.partner == kNone && a.ids == b.ids && a.surroundings == b.surroundings) pair(was, now);
            }
    }

    // Files that code leaves or comes to. In all others only what the move needs may change.
    std::set<std::string> touched;
    for (const File& f : new_.files)
        for (const int i : f.blocks)
            if (const auto was = isMove(i) ? old_.byPath.find(f.path) : old_.byPath.end(); isMove(i) && (was == old_.byPath.end() || was->second != old_.blocks[static_cast<size_t>(new_.blocks[static_cast<size_t>(i)].partner)].file)) {
                touched.insert(f.path);
                touched.insert(old_.files[static_cast<size_t>(old_.blocks[static_cast<size_t>(new_.blocks[static_cast<size_t>(i)].partner)].file)].path);
            }
    std::vector<int> without;
    for (const File& f : new_.files)
        for (const int i : f.blocks) {
            const Block& now = new_.blocks[static_cast<size_t>(i)];
            if (touched.count(f.path) || speaksOfMoved(now, new_)) continue;
            without.push_back(i);
        }
    for (const File& f : old_.files)
        for (const int i : f.blocks) {
            const Block& was = old_.blocks[static_cast<size_t>(i)];
            if (was.partner == kNone && !gone.count(i) && speaksOfMoved(was, old_)) dropped_[static_cast<size_t>(i)] = true;
        }
    for (const int i : without) {
        if (isMove(i)) giveUp(i);
        else how_[static_cast<size_t>(i)] = new_.blocks[static_cast<size_t>(i)].partner == kNone ? Written::Nowhere : Written::Old;
    }
    for (size_t i = 0; i < new_.blocks.size(); ++i)
        if (how_[i] == Written::Nowhere) giveUp(static_cast<int>(i));  // with the members of a class
}

// A declaration, or an #include of a new file, comes and goes together with the code that it is there for.
void MoveSplit::followMoves() {
    for (size_t i = 0; i < new_.blocks.size(); ++i) {
        const Block& b = new_.blocks[i];
        if (b.partner != kNone || how_[i] == Written::Nowhere) continue;
        const Piece& p = *b.pieces[0];
        const auto isNamed = [&](const File& f) { return !old_.byPath.count(f.path) && lastPart(f.path) == includedFile(p.tokens[0].text()); };
        if ((p.kind == Kind::Declaration || (p.kind == Kind::Include && std::any_of(new_.files.begin(), new_.files.end(), isNamed))) && !speaksOfMoved(b, new_)) how_[i] = Written::Nowhere;
    }
    for (size_t i = 0; i < old_.blocks.size(); ++i)
        if (dropped_[i] && !speaksOfMoved(old_.blocks[i], old_)) dropped_[i] = false;
}

std::string MoveSplit::textOf(const Side& side, const Block& b, const Lines& lines) {
    std::string text;
    const File& f = side.files[static_cast<size_t>(b.file)];
    for (int line = lines.first; line <= lines.last; ++line) text += f.lines[static_cast<size_t>(line) - 1];
    if (!text.empty() && text.back() != '\n') text += '\n';
    return text;
}

std::string MoveSplit::indentAt(const Side& side, const Block& b) { return indentOf(side.files[static_cast<size_t>(b.file)].lines[static_cast<size_t>(b.codeLine) - 1]); }

// void A::f()  of the new side with the body that f had inside of the class.
std::string MoveSplit::withOldBody(const Block& was, const Block& now) const {
    const auto cut = [](const Side& side, const Block& b, std::string& head, std::string& body) {
        const Piece& p = *b.pieces[0];
        if (b.pieces.size() != 1 || !p.head.ok || p.head.rest.empty() || p.head.rest.size() >= p.tokens.size()) return false;
        const Token& start = p.tokens[p.tokens.size() - p.head.rest.size()];
        head = textOf(side, b, {b.head.first, start.line - 1});
        body = textOf(side, b, {start.line, b.head.last});
        size_t at = body.find(start.text()[0]);
        while (at != std::string::npos && start.text() == ":" && at + 1 < body.size() && body[at + 1] == ':') at = body.find(':', at + 2);
        if (at == std::string::npos) return false;
        head += body.substr(0, at);
        body.erase(0, at);
        return true;
    };
    std::string oldHead, oldBody, newHead, newBody;
    if (!cut(old_, was, oldHead, oldBody) || !cut(new_, now, newHead, newBody)) return {};
    return newHead + indented(oldBody, indentAt(old_, was), indentAt(new_, now));
}

std::string MoveSplit::written(int newBlock, bool tail) const {
    const Block& now = new_.blocks[static_cast<size_t>(newBlock)];
    const Written how = how_[static_cast<size_t>(newBlock)];
    if (how == Written::New || now.partner == kNone) return textOf(new_, now, tail ? now.tail : now.head);
    const Block& was = old_.blocks[static_cast<size_t>(now.partner)];
    if (how == Written::OldBody) return withOldBody(was, now);
    if (tail && was.tail.empty()) return {};
    std::string text = textOf(old_, was, tail ? was.tail : was.head);
    if (!tail && now.tail.empty() && !was.tail.empty()) text = textOf(old_, was, {was.head.first, was.tail.last});
    return indented(text, indentAt(old_, was), indentAt(new_, now));
}

// Takes the empty lines at the end away.
void MoveSplit::trim(Chunks& chunks) {
    while (!chunks.empty() && chunks.back().block == kNone && isBlank(chunks.back().text)) chunks.pop_back();
}

// Whether a class goes to another file with all its members. Then it can have its old text from the first line to the last, with the
// members and labels that the new side has no more.
bool MoveSplit::isWholeClass(int newBlock) const {
    const Block& now = new_.blocks[static_cast<size_t>(newBlock)];
    if (now.tail.empty() || !isMove(newBlock)) return false;
    const Block& was = old_.blocks[static_cast<size_t>(now.partner)];
    if (was.tail.empty()) return false;
    const auto within = [](const Side& side, int member, int around) {
        while (member != kNone && member != around) member = side.blocks[static_cast<size_t>(member)].parent;
        return member == around;
    };
    for (const int i : new_.files[static_cast<size_t>(now.file)].blocks) {
        const int partner = new_.blocks[static_cast<size_t>(i)].partner;
        if (partner != kNone && how_[static_cast<size_t>(i)] != Written::Nowhere && within(new_, i, newBlock) != within(old_, partner, now.partner)) return false;
    }
    for (const int i : old_.files[static_cast<size_t>(was.file)].blocks) {
        const int partner = old_.blocks[static_cast<size_t>(i)].partner;
        if (partner != kNone && how_[static_cast<size_t>(partner)] != Written::Nowhere && within(old_, i, now.partner) != within(new_, partner, newBlock)) return false;
    }
    return true;
}

// Lines of a new file as they are in the middle.
MoveSplit::Chunks MoveSplit::fromNew(int number, int first, int last) const {
    const File& f = new_.files[static_cast<size_t>(number)];
    Chunks chunks;
    for (int line = first; line <= last;) {
        const int name = f.owner[static_cast<size_t>(line)];
        if (name == kNone) {
            const std::string& text = f.lines[static_cast<size_t>(line++) - 1];
            chunks.push_back({text, true, kNone, false});
            continue;
        }
        const Block& b = new_.blocks[static_cast<size_t>(name)];
        if (how_[static_cast<size_t>(name)] == Written::Nowhere) {  // with all members, and with one of two empty lines around it
            line = b.last() + 1;
            const bool before = chunks.empty() || isBlank(chunks.back().text);
            while (before && line <= last && isBlank(f.lines[static_cast<size_t>(line) - 1])) ++line;
            if (line > last) trim(chunks);
            continue;
        }
        if (isWholeClass(name)) {
            const Block& was = old_.blocks[static_cast<size_t>(b.partner)];
            const std::string text = textOf(old_, was, {was.head.first, was.last()}), mine = textOf(new_, b, {b.head.first, b.last()});
            chunks.push_back({packed(text) == packed(mine) && sameTokens(text, mine) ? mine : indented(text, indentAt(old_, was), indentAt(new_, b)), true, name, true});
            line = b.last() + 1;
            continue;
        }
        const bool tail = !b.tail.empty() && line >= b.tail.first;
        chunks.push_back({written(name, tail), true, name, tail || b.tail.empty()});
        line = (tail ? b.tail.last : b.head.last) + 1;
    }
    // Members that the class had before, and that the new side does not have any more
    for (const File& was : old_.files)
        for (const int i : was.blocks) {
            const Block& b = old_.blocks[static_cast<size_t>(i)];
            if (b.parent == kNone || b.partner != kNone || dropped_[static_cast<size_t>(i)]) continue;
            const int home = old_.blocks[static_cast<size_t>(b.parent)].partner;
            if (home == kNone || !isMove(home) || isWholeClass(home)) continue;
            const Block& now = new_.blocks[static_cast<size_t>(home)];
            if (now.file != number || now.head.first < first || now.last() > last) continue;
            insert(chunks, {{textOf(old_, b, b.tail.empty() ? b.head : Lines{b.head.first, b.tail.last}), false, i, true}}, old_, i);
        }
    return chunks;
}

// Puts a block next to the same neighbours that it has on its own side.
bool MoveSplit::insert(Chunks& into, Chunks what, const Side& side, int block) const {
    const Block& b = side.blocks[static_cast<size_t>(block)];
    const std::vector<int>& row = side.files[static_cast<size_t>(b.file)].blocks;
    const bool isNew = &side == &new_;
    const auto find = [&](int neighbour, bool end) {
        const int partner = side.blocks[static_cast<size_t>(neighbour)].partner;
        for (size_t i = 0; i < into.size(); ++i) {
            const Chunk& c = into[i];
            if (c.block == kNone || (c.isNew == isNew ? c.block != neighbour : c.block != partner)) continue;
            if (!end || c.end) return i;
        }
        return into.size();
    };
    const auto here = static_cast<size_t>(std::find(row.begin(), row.end(), block) - row.begin());
    const auto beside = [&](size_t k) {
        const Block& other = side.blocks[static_cast<size_t>(row[k])];
        return other.parent == b.parent && other.surroundings == b.surroundings;
    };
    size_t at = into.size();
    bool found = false;
    for (size_t k = here; k-- > 0 && !found;)
        if (beside(k)) {
            at = find(row[k], true);
            found = at < into.size();
            if (found) ++at;
        }
    for (size_t k = here + 1; k < row.size() && !found; ++k)
        if (beside(k)) {
            at = find(row[k], false);
            found = at < into.size();
        }
    if (!found && b.parent != kNone) {  // the first member of a class with the same label
        at = find(b.parent, false);
        found = at < into.size() && !into[at].end;
        if (found) ++at;
    }
    if (!found) return false;
    if (at > 0 && !into[at - 1].text.empty() && into[at - 1].text.back() != '\n') into[at - 1].text += '\n';
    const std::vector<std::string>& lines = side.files[static_cast<size_t>(b.file)].lines;
    if (b.head.first > 1 && isBlank(lines[static_cast<size_t>(b.head.first) - 2])) {
        const std::string empty = what[0].text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
        const bool blankBefore = at == 0 || isBlank(into[at - 1].text), blankAfter = at < into.size() && isBlank(into[at].text);
        if (!blankAfter && at < into.size()) what.push_back({empty, true, kNone, false});
        if (!blankBefore) what.insert(what.begin(), {empty, true, kNone, false});
    }
    into.insert(into.begin() + static_cast<std::ptrdiff_t>(at), std::make_move_iterator(what.begin()), std::make_move_iterator(what.end()));
    return true;
}

// Whether a block of the old side is in the middle where it was.
bool MoveSplit::stays(int oldBlock) const {
    const Block& b = old_.blocks[static_cast<size_t>(oldBlock)];
    if (b.partner != kNone) return !wentAway(oldBlock);
    if (b.parent != kNone && wentAway(b.parent)) return false;
    return !dropped_[static_cast<size_t>(oldBlock)];
}

// An old file without the code that left it, and with the code that came. newFile is where it is now, or nothing.
// homeless: the blocks that came and have no neighbour here.
MoveSplit::Chunks MoveSplit::fromOld(int oldFile, int newFile, std::vector<int>& homeless) const {
    const File& f = old_.files[static_cast<size_t>(oldFile)];
    const int last = static_cast<int>(f.lines.size());
    Chunks chunks;
    for (int line = 1; line <= last;) {
        const int name = f.owner[static_cast<size_t>(line)];
        if (name == kNone) {
            chunks.push_back({f.lines[static_cast<size_t>(line++) - 1], false, kNone, false});
            continue;
        }
        const Block& b = old_.blocks[static_cast<size_t>(name)];
        const bool here = b.partner != kNone && how_[static_cast<size_t>(b.partner)] != Written::Nowhere && new_.blocks[static_cast<size_t>(b.partner)].file == newFile && !isReshaped(b.partner);
        if (!here && !stays(name)) {
            line = b.last() + 1;
            const bool before = chunks.empty() || isBlank(chunks.back().text);
            while (before && line <= last && isBlank(f.lines[static_cast<size_t>(line) - 1])) ++line;
            if (line > last) trim(chunks);
            continue;
        }
        const bool tail = !b.tail.empty() && line >= b.tail.first;
        const Lines& part = tail ? b.tail : b.head;
        std::string text;
        for (int k = part.first; k <= part.last; ++k) text += f.lines[static_cast<size_t>(k) - 1];
        if (here && how_[static_cast<size_t>(b.partner)] != Written::Old && new_.blocks[static_cast<size_t>(b.partner)].tail.empty() == b.tail.empty()) text = written(b.partner, tail);
        chunks.push_back({std::move(text), false, name, tail || b.tail.empty()});
        line = part.last + 1;
    }
    if (newFile == kNone) return chunks;
    const File& now = new_.files[static_cast<size_t>(newFile)];
    int done = 0;
    for (const int i : now.blocks) {
        const Block& b = new_.blocks[static_cast<size_t>(i)];
        if (b.head.first <= done || how_[static_cast<size_t>(i)] == Written::Nowhere) continue;
        if (b.partner != kNone && old_.blocks[static_cast<size_t>(b.partner)].file == oldFile && !isReshaped(i)) continue;
        if (b.parent != kNone && how_[static_cast<size_t>(b.parent)] == Written::Nowhere) continue;
        if (!insert(chunks, fromNew(newFile, b.head.first, b.last()), new_, i)) homeless.push_back(i);
        done = b.last();
    }
    return chunks;
}

// Code that is gone on the new side, in a file that starts from its new text.
void MoveSplit::insertGone(Chunks& into, int number) const {
    const auto was = old_.byPath.find(new_.files[static_cast<size_t>(number)].path);
    if (was == old_.byPath.end()) return;
    int done = 0;
    for (const int i : old_.files[static_cast<size_t>(was->second)].blocks) {
        const Block& b = old_.blocks[static_cast<size_t>(i)];
        if (b.head.first <= done || !stays(i)) continue;
        if (b.partner != kNone && how_[static_cast<size_t>(b.partner)] != Written::Nowhere) continue;
        const Lines all{b.head.first, b.last()};
        insert(into, {{textOf(old_, b, all), false, i, true}}, old_, i);
        done = b.last();
    }
}

std::map<std::string, std::optional<std::string>> MoveSplit::middle() {
    made_.clear();
    std::map<std::string, std::optional<std::string>> result;
    std::set<int> renamed;
    followMoves();
    for (size_t i = 0; i < new_.files.size(); ++i) {
        const File& f = new_.files[i];
        const auto same = old_.byPath.find(f.path);
        const int number = static_cast<int>(i);
        if (same == old_.byPath.end() && !isWanted(number)) {
            result[f.path] = std::nullopt;
            continue;
        }
        Chunks chunks;
        bool worked = basis_[i] != kNone;
        if (worked) {
            std::vector<int> homeless;
            chunks = fromOld(basis_[i], number, homeless);
            for (const int b : homeless)
                if (isMove(b)) worked = false;
                else how_[static_cast<size_t>(b)] = Written::Nowhere;
            if (worked && same == old_.byPath.end()) renamed.insert(basis_[i]);
        }
        if (!worked) {
            basis_[i] = kNone;
            chunks = fromNew(number, 1, static_cast<int>(f.lines.size()));
            insertGone(chunks, number);
        }
        made_[f.path] = std::move(chunks);
    }
    for (size_t i = 0; i < old_.files.size(); ++i) {
        const File& f = old_.files[i];
        if (new_.byPath.count(f.path)) continue;
        const bool left = std::any_of(f.blocks.begin(), f.blocks.end(), [&](int b) { return wentAway(b); });
        const bool rest = std::any_of(f.blocks.begin(), f.blocks.end(), [&](int b) { return stays(b) && (isCode(old_.blocks[static_cast<size_t>(b)]) || needed_[static_cast<size_t>(b)]); });
        if (renamed.count(static_cast<int>(i)) || (left && !rest)) {
            result[f.path] = std::nullopt;
            continue;
        }
        std::vector<int> homeless;
        made_[f.path] = fromOld(static_cast<int>(i), kNone, homeless);
    }
    for (const auto& [path, chunks] : made_) {
        std::string text;
        for (const Chunk& c : chunks) text += c.text;
        result[path] = std::move(text);
    }
    return result;
}

// The block stays where it was, and the new side's one comes with the second patch.
void MoveSplit::giveUp(int newBlock) {
    Block& now = new_.blocks[static_cast<size_t>(newBlock)];
    how_[static_cast<size_t>(newBlock)] = Written::Nowhere;
    const int was = now.partner;
    if (was != kNone) {
        const int around = old_.blocks[static_cast<size_t>(was)].parent;
        old_.blocks[static_cast<size_t>(was)].partner = kNone;
        dropped_[static_cast<size_t>(was)] = false;
        now.partner = kNone;
        if (around != kNone && wentAway(around)) giveUp(old_.blocks[static_cast<size_t>(around)].partner);
    }
    if (now.tail.empty()) return;
    for (const int i : new_.files[static_cast<size_t>(now.file)].blocks)
        if (new_.blocks[static_cast<size_t>(i)].parent == newBlock && how_[static_cast<size_t>(i)] != Written::Nowhere) giveUp(i);
}

// The next way to write a block that did not work. False when there is none.
bool MoveSplit::worsen(int newBlock) {
    Written& how = how_[static_cast<size_t>(newBlock)];
    const Block& now = new_.blocks[static_cast<size_t>(newBlock)];
    if (how == Written::Nowhere) return false;
    if (now.partner != kNone) {
        const Block& was = old_.blocks[static_cast<size_t>(now.partner)];
        if (how == Written::New) {
            how = isMove(newBlock) && was.ids != now.ids && !withOldBody(was, now).empty() ? Written::OldBody : Written::Old;
            return true;
        }
        if (how == Written::OldBody) {
            how = Written::Old;
            return true;
        }
        if (!isMove(newBlock)) return false;
    }
    giveUp(newBlock);
    return true;
}

// Gives up everything that has to do with a file.
bool MoveSplit::freeze(const std::string& path) {
    bool any = false;
    if (const auto it = new_.byPath.find(path); it != new_.byPath.end())
        for (const int i : new_.files[static_cast<size_t>(it->second)].blocks) {
            const Block& b = new_.blocks[static_cast<size_t>(i)];
            Written& how = how_[static_cast<size_t>(i)];
            if (how == Written::Nowhere || (how == Written::Old && !isMove(i))) continue;
            if (isMove(i) || b.partner == kNone) giveUp(i);
            else how = Written::Old;
            any = true;
        }
    if (const auto it = old_.byPath.find(path); it != old_.byPath.end())
        for (const int i : old_.files[static_cast<size_t>(it->second)].blocks) {
            if (wentAway(i)) {
                giveUp(old_.blocks[static_cast<size_t>(i)].partner);
                any = true;
            }
            any = any || dropped_[static_cast<size_t>(i)];
            dropped_[static_cast<size_t>(i)] = false;
            needed_[static_cast<size_t>(i)] = true;
        }
    if (const auto it = new_.byPath.find(path); any && it != new_.byPath.end())
        if (const auto same = old_.byPath.find(path); same != old_.byPath.end()) basis_[static_cast<size_t>(it->second)] = same->second;
    return any;
}

bool MoveSplit::repair(const Report& answer) {
    constexpr int kPatient = 8;
    ++rounds_;
    bool any = false;
    std::vector<const Finding*> stuck;
    std::vector<const Finding*> all;
    for (const auto* list : {&answer.differences, &answer.unreadable})
        for (const Finding& x : *list) all.push_back(&x);
    std::set<int> done;
    for (const Finding* x : all) {
        bool helped = false;
        const auto made = made_.find(x->newAt.file);
        if (x->newAt.line > 0 && made != made_.end()) {
            int line = 1;
            for (const Chunk& c : made->second) {
                line += static_cast<int>(std::count(c.text.begin(), c.text.end(), '\n'));
                if (line <= x->newAt.line) continue;
                const int block = c.block == kNone ? kNone : c.isNew ? c.block : old_.blocks[static_cast<size_t>(c.block)].partner;
                if (block != kNone) helped = done.count(block) || worsen(block);
                if (helped) done.insert(block);
                break;
            }
        }
        const int was = old_.blockAt(x->oldAt);
        if (!helped && was != kNone) {
            const auto at = static_cast<size_t>(was);
            const int now = old_.blocks[at].partner;
            if (now != kNone) {
                helped = done.count(now) || worsen(now);
                done.insert(now);
            } else if (dropped_[at]) {
                dropped_[at] = false;
                needed_[at] = true;
                helped = true;
            } else if (old_.blocks[at].parent != kNone && wentAway(old_.blocks[at].parent)) {
                giveUp(old_.blocks[static_cast<size_t>(old_.blocks[at].parent)].partner);
                helped = true;
            } else if (!needed_[at]) {
                needed_[at] = true;
                helped = true;
            }
        }
        if (!helped) stuck.push_back(x);
        any = any || helped;
    }
    // A new file that starts from the text of an old one, and an old one that got lines at other places: try it from the new text.
    if (!any || rounds_ > kPatient)
        for (const Finding* x : rounds_ > kPatient ? all : stuck)
            for (const std::string& path : {x->newAt.file, x->oldAt.file})
                if (freeze(path)) any = true;
    return any;
}

}  // namespace rsmo
