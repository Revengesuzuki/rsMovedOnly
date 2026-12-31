// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "lexer.h"

#include <algorithm>
#include <array>
#include <deque>
#include <unordered_map>

namespace rsmo {

namespace {

struct Interner {
    std::unordered_map<std::string_view, int> ids;
    std::deque<std::string> texts;  // deque: the views above must stay valid
};

Interner& interner() {
    static Interner table;
    return table;
}

bool wordChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$' ||
           static_cast<unsigned char>(c) >= 128;
}
bool digit(char c) { return c >= '0' && c <= '9'; }
bool blank(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v'; }

constexpr std::array<std::string_view, 25> kOperators = {
    "<=>", "<<=", ">>=", "...", "->*", "::", "->", "++", "--", "<<", ">>", "<=", ">=",
    "==",  "!=",  "&&",  "||",  "+=",  "-=", "*=", "/=", "%=", "&=", "|=", "^="};

const char* const kOpenComment = "a comment never ends";

class Lexer {
public:
    explicit Lexer(std::string_view source, bool directiveOnly = false) : src_(source), directiveOnly_(directiveOnly) { splice(); }

    LexResult run() {
        size_t i = 0;
        if (buf_.compare(0, 3, "\xEF\xBB\xBF") == 0) i = 3;
        bool lineStart = true;
        bool gap = true;
        while (i < buf_.size() && out_.error.empty()) {
            const char c = buf_[i];
            if (c == '\0') {
                fail(i, "not a text file");
            } else if (c == '\n' && directiveOnly_) {
                break;
            } else if (c == '\n') {
                lineStart = gap = true;
                ++i;
            } else if (blank(c)) {
                gap = true;
                ++i;
            } else if (atComment(i)) {
                comment(i);
                gap = true;
            } else if (c == '#' && lineStart && !directiveOnly_) {
                directive(i);
            } else {
                const size_t from = i;
                std::string text = token(i);
                if (!out_.error.empty()) break;
                if (text[0] != '>' || directiveOnly_ || !closesTwo(text)) out_.tokens.push_back({intern(text), line(from), gap});
                lineStart = gap = false;
            }
        }
        return std::move(out_);
    }

private:
    // A<B<int> >  is  A<B<int>>.  Nowhere else does C++ have one > behind another, apart from  operator> >.
    // The > before this one becomes >>. True when nothing of the text is left to add.
    bool closesTwo(std::string& text) {
        static const int one = intern(">"), two = intern(">>"), name = intern("operator");
        std::vector<Token>& all = out_.tokens;
        if ((text != ">" && text != ">>") || all.empty() || all.back().id != one || (all.size() > 1 && all[all.size() - 2].id == name)) return false;
        all.back().id = two;
        const bool done = text == ">";
        text = ">";
        return done;
    }

    // Joins lines that end in a backslash and remembers where each character came from.
    void splice() {
        buf_.reserve(src_.size());
        int ln = 1;
        for (size_t i = 0; i < src_.size(); ++i) {
            if (src_[i] == '\\') {
                size_t j = i + 1;
                while (j < src_.size() && blank(src_[j])) ++j;  // compilers forgive white space here
                if (j < src_.size() && src_[j] == '\n') {
                    ++ln;
                    i = j;
                    continue;
                }
            }
            buf_ += src_[i];
            from_.push_back(i);
            line_.push_back(ln);
            if (src_[i] == '\n') ++ln;
        }
    }

    int line(size_t i) const { return line_.empty() ? 1 : line_[i < line_.size() ? i : line_.size() - 1]; }

    void fail(size_t i, const char* why) {
        if (!out_.error.empty()) return;
        out_.error = why;
        out_.errorLine = line(i);
    }

    bool atComment(size_t i) const { return buf_[i] == '/' && i + 1 < buf_.size() && (buf_[i + 1] == '/' || buf_[i + 1] == '*'); }

    // Some compilers end a line at a carriage return alone, others do not. What stands behind it is code or a comment then.
    bool hidesLine(size_t from, size_t to) {
        const std::string_view here = std::string_view(buf_).substr(0, to);  // without it, each comment of a big file looks through all that comes after it
        for (size_t i = here.find('\r', from); i < to; i = here.find('\r', i + 1)) {
            const size_t next = buf_.find_first_not_of(" \t\r\f\v", i);
            if (next >= to || buf_[next] == '\n') continue;
            fail(i, "a carriage return inside a line");
            return true;
        }
        return false;
    }

    void comment(size_t& i) {
        const size_t from = i;
        if (buf_[i + 1] == '/') {
            while (i < buf_.size() && buf_[i] != '\n') ++i;
        } else {
            const size_t end = buf_.find("*/", i + 2);
            if (end == std::string::npos) {
                fail(from, kOpenComment);
                i = buf_.size();
                return;
            }
            i = end + 2;
        }
        if (buf_[from + 1] == '/' && hidesLine(from, i)) return;
        std::string text = buf_.substr(from, i - from);
        while (!text.empty() && blank(text.back())) text.pop_back();
        out_.comments.push_back(std::move(text));
    }

    std::string quoted(size_t& i, bool strict) {
        const size_t from = i;
        const char q = buf_[i++];
        while (i < buf_.size() && buf_[i] != q && buf_[i] != '\n') i += (buf_[i] == '\\' && i + 1 < buf_.size() && buf_[i + 1] != '\n') ? 2 : 1;
        if (i >= buf_.size() || buf_[i] != q) {
            if (strict) fail(from, "a string or character never ends");
            return buf_.substr(from, i - from);
        }
        ++i;
        return buf_.substr(from, i - from);
    }

    // Whether R"mark( stands here. "push %%"R"dx" in a C file is a macro between two strings.
    bool rawOpens(size_t quote) const {
        const size_t open = buf_.find_first_of("( \t\r\f\v\n\\)", quote + 1);
        return open != std::string::npos && buf_[open] == '(' && open - quote <= 17;
    }

    // Raw strings are taken from the untouched source: a backslash at a line end is content there.
    std::string rawString(size_t& i, size_t quote) {
        const size_t start = from_[i];
        const size_t q = from_[quote];
        const size_t open = src_.find('(', q);
        if (open == std::string_view::npos || open - q > 17) {
            fail(i, "a raw string has no opening bracket");
            i = buf_.size();
            return {};
        }
        const std::string close = ")" + std::string(src_.substr(q + 1, open - q - 1)) + "\"";
        size_t end = src_.find(close, open);
        if (end == std::string_view::npos) {
            fail(i, "a raw string never ends");
            i = buf_.size();
            return {};
        }
        end += close.size();
        while (i < buf_.size() && from_[i] < end) ++i;
        return std::string(src_.substr(start, end - start));
    }

    // 1'000 has no character in it.
    void number(size_t& i) const {
        const bool hex = buf_[i] == '0' && i + 1 < buf_.size() && (buf_[i + 1] == 'x' || buf_[i + 1] == 'X');
        for (++i; i < buf_.size(); ++i) {
            const char d = buf_[i];
            const char before = buf_[i - 1];
            if (wordChar(d) || d == '.') continue;
            if (d == '\'' && i + 1 < buf_.size() && wordChar(buf_[i + 1])) continue;
            if ((d == '+' || d == '-') && ((!hex && (before == 'e' || before == 'E')) || (hex && (before == 'p' || before == 'P')))) continue;
            break;
        }
    }

    std::string token(size_t& i) {
        const size_t from = i;
        const char c = buf_[i];
        if (digit(c) || (c == '.' && i + 1 < buf_.size() && digit(buf_[i + 1]))) {
            number(i);
            return buf_.substr(from, i - from);
        }
        if (wordChar(c)) {
            while (i < buf_.size() && wordChar(buf_[i])) ++i;
            const std::string_view word = std::string_view(buf_).substr(from, i - from);
            if (i < buf_.size() && buf_[i] == '"' && (word == "R" || word == "LR" || word == "uR" || word == "UR" || word == "u8R")) {
                if (!rawOpens(i)) return std::string(word);
                const size_t quote = i;
                i = from;
                return rawString(i, quote);
            }
            if (i < buf_.size() && (buf_[i] == '"' || buf_[i] == '\'') && (word == "L" || word == "u" || word == "U" || word == "u8")) {
                std::string prefix(word);
                return prefix + quoted(i, true);
            }
            return std::string(word);
        }
        if (c == '"' || c == '\'') return quoted(i, true);
        if (const size_t next = c == '@' ? buf_.find_first_not_of(" \t", i + 1) : i; next > i + 1 && next < buf_.size() && (buf_[next] == '(' || buf_[next] == '{' || buf_[next] == '[' || buf_[next] == '"')) {  // @ (count), @ { }, @ [ ], @ "text"
            i = buf_[next] == '"' ? next : i + 1;
            return buf_[next] == '"' ? "@" + quoted(i, true) : "@";
        }
        if (c == '@' && i + 1 < buf_.size() && !blank(buf_[i + 1])) {  // Objective-C: @interface, @"text", @[ ]
            ++i;
            if (buf_[i] == '"' || buf_[i] == '\'') return "@" + quoted(i, true);
            if (buf_.compare(i, 2, "R\"") == 0 && rawOpens(i + 1)) return "@" + rawString(i, i + 1);
            if ((buf_[i] == '-' || buf_[i] == '+') && i + 1 < buf_.size() && digit(buf_[i + 1])) ++i;
            while (i < buf_.size() && wordChar(buf_[i])) ++i;
            if (i - from > 1 || buf_[i] == '(' || buf_[i] == '[' || buf_[i] == '{') return buf_.substr(from, i - from);
            i = from;
        }
        if (c == '@' || c == '`') {
            fail(i, "a character that C++ does not use here");
            return {};
        }
        for (std::string_view op : kOperators) {
            if (buf_.compare(i, op.size(), op) == 0) {
                i += op.size();
                return std::string(op);
            }
        }
        ++i;
        return std::string(1, c);
    }

    // Code under #if 0 is never compiled, so it counts as a comment. True when it ended in its own #endif and nothing is left of it.
    bool disabled(size_t& i) {
        const size_t from = i;
        int depth = 0;
        while (i < buf_.size()) {
            size_t k = i;
            while (k < buf_.size() && (blank(buf_[k]) || buf_[k] == '\n')) k = k + 1;
            if (k < buf_.size() && buf_[k] == '#') {
                size_t w = k + 1;
                while (w < buf_.size() && blank(buf_[w])) ++w;
                const auto is = [&](std::string_view name) { return buf_.compare(w, name.size(), name) == 0 && (w + name.size() >= buf_.size() || !wordChar(buf_[w + name.size()])); };
                if (is("if") || is("ifdef") || is("ifndef")) ++depth;
                const bool ends = is("endif");
                if (depth == 0 && hidesLine(from, k)) return true;
                if (depth == 0 && (ends || is("else") || is("elif") || is("elifdef") || is("elifndef"))) {
                    if (const size_t text = buf_.find_first_not_of(" \t\r\f\v\n", from); text < k) out_.comments.push_back(buf_.substr(text, k - text));
                    i = k;
                    if (!ends) return false;
                    while (i < buf_.size() && buf_[i] != '\n') {  // the rest of the #endif line
                        if (atComment(i)) comment(i);
                        else ++i;
                    }
                    return true;
                }
                if (ends) --depth;
            }
            for (i = k; i < buf_.size() && buf_[i] != '\n';) {
                if (buf_[i] == '/' && buf_.compare(i, 2, "/*") == 0) {
                    const size_t end = buf_.find("*/", i + 2);
                    i = end == std::string::npos ? buf_.size() : end + 2;
                } else if (buf_.compare(i, 2, "//") == 0) {
                    while (i < buf_.size() && buf_[i] != '\n') ++i;
                } else if (buf_[i] == '"') {
                    quoted(i, false);
                } else {
                    ++i;
                }
            }
        }
        return false;  // no #endif, the reader of the tokens will say so
    }

    static bool editorOnly(const std::string& directive) {
        for (const char* start : {"#pragma mark", "#pragma -", "#pragma region", "#pragma endregion"})
            if (directive.rfind(start, 0) == 0 && (directive.size() == std::string_view(start).size() || !wordChar(directive[std::string_view(start).size()]))) return true;
        return false;
    }

    // Just past the '>' of #include <a//b.h>, which has no comment in it, or i.
    size_t headerEnd(size_t i, const std::string& text) const {
        if (buf_[i] != '<' || (text != "#include" && text != "#include " && text != "#import" && text != "#import ")) return i;
        const size_t end = buf_.find_first_of(">\n", i);
        return end == std::string::npos || buf_[end] == '\n' ? i : end + 1;
    }

    // In the text of a macro (1<<8) and (1 << 8) are the same. A space counts when two tokens would become one without it.
    static bool separates(char before, char after) {
        const std::string_view signs = "+-&|<>=:/#%.*!^";
        if (wordChar(before)) return wordChar(after) || after == '"' || after == '\'' || after == '.';
        if (before == '.' && digit(after)) return true;
        return signs.find(before) != std::string_view::npos && signs.find(after) != std::string_view::npos;
    }

    // Runs of white space become one space. "#define F(x)" and "#define F (x)" stay different.
    void directive(size_t& i) {
        const size_t from = i;
        std::string text = "#";
        size_t body = 0;  // of a #define: where the text behind the name and its parameters starts
        bool space = false;
        ++i;
        while (i < buf_.size() && buf_[i] != '\n') {
            if (blank(buf_[i])) {
                space = true;
                ++i;
                continue;
            }
            if (atComment(i)) {
                comment(i);
                space = true;
                continue;
            }
            if (body == 0 && text.size() > 8 && text.rfind("#define ", 0) == 0) {
                const size_t end = std::find_if_not(text.begin() + 8, text.end(), wordChar) - text.begin();  // behind the name
                if (end == text.size() ? space : text[end] != '(') body = end + 1;
                else if (end < text.size() && text.back() == ')') body = text.size() + 1, space = true;
            }
            const bool parameters = body == 0 && text.rfind("#define ", 0) == 0 && text.find('(') != std::string::npos;
            if (space && text != "#" && ((!parameters && (body == 0 || text.size() < body)) || separates(text.back(), buf_[i]))) text += ' ';
            else if ((parameters || body > 0) && text.back() == ',') text += ' ';
            space = false;
            const size_t start = i;
            if (digit(buf_[i]) && !wordChar(buf_[i - 1])) {
                number(i);
                text += buf_.substr(start, i - start);
            } else if (buf_[i] == '"' && buf_[i - 1] == 'R' && rawOpens(i))
                text += rawString(i, i);
            else if (buf_[i] == '"' || buf_[i] == '\'')
                text += quoted(i, false);
            else if (const size_t end = headerEnd(i, text); end > i) {
                text += buf_.substr(i, end - i);
                i = end;
            } else
                text += buf_[i++];
        }
        if (text == "#if 0" && disabled(i)) return;
        // #include<x> and #include <x> are the same line
        if (text.rfind("#include<", 0) == 0 || text.rfind("#include\"", 0) == 0) text.insert(8, " ");
        // and so are "a//b.h" and "a/b.h"
        if (text.rfind("#include ", 0) == 0 || text.rfind("#import ", 0) == 0)
            for (size_t at = text.find("//"); at != std::string::npos; at = text.find("//", at)) text.erase(at, 1);
        // These lines only tell an editor how to show the file.
        if (editorOnly(text)) {
            out_.comments.push_back(std::move(text));
            return;
        }
        if (text != "#") out_.tokens.push_back({intern(text), line(from), true});
    }

    std::string_view src_;
    bool directiveOnly_;
    std::string buf_;
    std::vector<size_t> from_;
    std::vector<int> line_;
    LexResult out_;
};

}  // namespace

int intern(std::string_view text) {
    Interner& table = interner();
    if (auto it = table.ids.find(text); it != table.ids.end()) return it->second;
    table.texts.emplace_back(text);
    const int id = static_cast<int>(table.texts.size()) - 1;
    table.ids.emplace(table.texts.back(), id);
    return id;
}

const std::string& textOf(int id) { return interner().texts[static_cast<size_t>(id)]; }

LexResult lex(std::string_view source) { return Lexer(source).run(); }

LexResult lexDirective(std::string_view source) {
    LexResult words;
    for (size_t end = 0; end < source.size();) {
        // to the end of a line that no backslash continues, and further when a comment is open there
        for (end = source.find('\n', end + 1); end != std::string_view::npos; end = source.find('\n', end + 1)) {
            size_t last = end;
            while (last > 0 && blank(source[last - 1])) --last;
            if (last == 0 || source[last - 1] != '\\') break;
        }
        end = std::min(end, source.size());
        words = Lexer(source.substr(0, end), true).run();
        if (words.error != kOpenComment) break;
    }
    return words;
}

bool isWord(std::string_view text) { return !text.empty() && wordChar(text[0]) && !digit(text[0]) && text.back() != '"' && text.back() != '\''; }

bool isDirective(std::string_view text) { return text.size() > 1 && text[0] == '#'; }

bool isShouting(std::string_view text) {
    if (!isWord(text) || text.size() < 2) return false;
    bool upper = false;
    for (char c : text) {
        if (c >= 'a' && c <= 'z') return false;
        if (c >= 'A' && c <= 'Z') upper = true;
    }
    return upper;
}

}  // namespace rsmo
