// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "lexer.h"

namespace rsmo {

enum class Kind {
    Function,      // has a body, or ends in = default / = delete
    Declaration,   // a function without a body
    Variable,      // also data members
    Class,         // the head of a class; members are pieces of their own
    ForwardClass,  // class X;
    Enum,
    Using,  // using, typedef, namespace alias
    Include,
    Define,
    Directive,  // #undef, #pragma, #error ...
    MacroLine,  // FOO(x) on a line of its own, without a semicolon
    Other
};

const char* kindName(Kind kind);

using Ids = std::vector<int>;

// The parts of a function head, so a definition can be compared with its declaration.
struct Head {
    bool ok = false;
    Ids templ;       // template <...>
    Ids type;        // return type, without the words listed in extras
    Ids qualifier;   // A::B in A::B::f
    Ids name;
    std::vector<Ids> params;           // without default arguments
    std::map<int, std::string> extras; // see addExtra in pieces.cpp
    Ids trail;       // const, noexcept, -> type
    Ids rest;        // constructor initializers and the body
    std::vector<std::string> linkage;  // static, inline, extern, G_GNUC_INTERNAL and its relatives
};

struct Scope {
    enum class What { Namespace, Class, Language } what = What::Namespace;
    std::string name;
    std::string access;  // for classes: the label the piece stands under
    std::string words;   // for namespaces: attributes and macros at the name
    bool isInline = false;
};

// What a header leaves behind for the file that includes it: the name of a pragma -> push, pop or values, in their order.
// #pragma pack(push, 1) without its pop gives   pack -> push, 1.
struct Left {
    std::vector<std::string> steps;
    std::string from;  // the header with the last of these lines
};
using Leaves = std::map<std::string, Left>;

// What pragmas ask for at one place: the name of a pragma -> its state.
using States = std::map<std::string, std::string>;

// What pragmas ask for at the start of a header, because of the files that include it.
struct Entered {
    States all;   // each of these files has it before its #include line
    States from;  // for the same pragmas, one of the files with such a line
    std::map<std::string, std::set<std::string>> some;  // the files do not agree: what they have, and an empty string for nothing
    bool sure = false;  // a file includes it, and its line can mean no other file
};

struct Piece {
    Kind kind = Kind::Other;
    std::string name;
    std::string file;
    std::vector<Token> tokens;
    Ids ids;                  // the same tokens, numbers only
    std::vector<Scope> scopes;
    std::string condition;    // the #if lines around it, without the include guard
    Head head;                // for functions and declarations
    int line = 0;
    std::string opened;       // using namespace NAME;
    int follower = -1;        // MacroLine: index of the next piece in the same scope
    bool alone = false;       // MacroLine, or a macro for a #pragma: a known one that never belongs to other code, like QT_BEGIN_NAMESPACE
    bool complete = false;    // MacroLine: what comes after it proves that it needs nothing after it
    bool closes = false;      // MacroLine: END_TABLE() belongs to the lines before it
    std::string packing;      // Class, or a function with a class in it: what #pragma pack asks for at its end
    std::vector<std::string> pragmas;  // the #pragma lines that macros in it stand for. They hold for what comes after it
    Leaves leaves;            // what the headers of #include lines in it do to the code after it
    States around;            // Include: what holds at this line, for the header
    States settings;          // what other pragmas with a state ask for here, see findSettings in pieces.cpp

    std::string spaces() const;   // namespaces around it: a::b, without unnamed ones
    bool unnamedSpace() const;    // inside namespace { }
    std::string classes() const;  // classes around it: A::B
    std::string access() const;
    bool inClass() const;
};

struct SourceFile {
    std::string path;
    std::string text;
    std::vector<Piece> pieces;
    std::vector<std::string> comments;
    Ids allTokens;
    bool whole = false;    // allTokens has the whole file, even when it could not be taken apart
    bool guarded = false;  // include guard or #pragma once
    std::string guardName; // of an include guard around the whole file
    std::vector<std::string> innerGuards;  // names of guards around a part of the file
    std::string error;     // empty when every piece could be separated
    int errorLine = 0;
    Leaves leaves;         // what it does to the file that includes it
    Entered entered;
    std::string lastAccess;  // public: or private: at the end of a file that is read as a part of a class, when that is not the one at its start
    std::shared_ptr<const std::pair<std::map<std::string, std::vector<std::string>>, std::map<std::string, Leaves>>> readWith;  // the macros and includes of readSource, when there are some
    std::vector<size_t> lines;  // where each line starts in the text

    size_t startOf(int line) const;  // or npos
    std::string lineText(int line) const;
};

// PACK_BEGIN -> #pragma pack(push, 1)   for macros that are written with _Pragma or __pragma and nothing else.
using PragmaMacros = std::map<std::string, std::vector<std::string>>;

// The #include lines of a file whose headers leave something behind.
using LeavingIncludes = std::map<std::string, Leaves>;

// inside: the namespaces and classes around the #include line, for a file whose code belongs to a class.
SourceFile readSource(std::string path, std::string text, const PragmaMacros& macros = {}, const LeavingIncludes& includes = {}, Entered entered = {}, const std::vector<Scope>& inside = {});
SourceFile readAgain(const SourceFile& file, const std::vector<Scope>& inside);

// Words outside of functions that can be such macros by their name, and the ones that a text defines.
bool maybePragma(const std::string& word);
void maybePragmas(const SourceFile& file, std::set<std::string>& words);
void readPragmaMacros(const std::string& text, const std::set<std::string>& words, PragmaMacros& macros);

// Each different #include line of a file.
std::vector<std::string> includeLines(const SourceFile& file);
std::vector<std::string> includeLines(const std::string& text);

// A .c or .cpp file: a compiler starts here, so nothing comes after its last line.
bool isMainFile(const std::string& path);

std::string join(const Ids& ids);  // for people, with natural spacing

}  // namespace rsmo
