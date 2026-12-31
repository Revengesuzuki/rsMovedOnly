// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "pieces.h"
#include "reach.h"

namespace rsmo {

struct Place {
    std::string file;
    int line = 0;
};

// One spot where the old and the new code differ.
struct Edit {
    Place oldAt, newAt;
    std::string oldLine, newLine;  // the source lines
    std::string oldCode, newCode;  // only the tokens that differ
};

struct Finding {
    std::string title;
    Place oldAt, newAt;  // line 0 when that side does not exist
    std::vector<Edit> edits;
};

enum class Verdict { Yes, No, CannotTell };

struct Report {
    Verdict verdict = Verdict::CannotTell;
    std::vector<Finding> differences;  // each one makes the answer No, when all files could be read
    std::vector<Finding> unreadable;   // makes the answer CannotTell, unless a difference is certain without these files
    std::vector<Finding> adjusted;     // static, inline, X::, includes, declarations: accepted, but listed
    std::vector<Finding> notes;        // the code is the same, its surroundings may not be
    int pieces = 0;
    int moved = 0;
    int comments = 0;  // comments that differ between the two sides
    int prefixOnly = 0;  // differences that are only a namespace or class name in front of other names
    int namesOnly = 0;   // declarations that differ only in the names of parameters
    int unread = 0;      // pieces that are in an unreadable file on the other side
    int notLookedUp = 0; // differences that are includes the repository had no answer for

    // Code that left an #if behind when it went to another file. The build file may have the condition now.
    struct LeftCondition {
        std::string condition;  // the #if lines that are gone
        std::string file;       // where the code is now
        int pieces = 0;
        std::vector<Place> included;  // #include lines for that file that stand under the same #if
        struct Other {
            Place place;
            std::string condition;
        };
        std::vector<Other> includedElse;  // and those that do not
    };
    std::vector<LeftCondition> leftConditions;
};

// Whether an #include with this name can mean this file. The name may be longer than the path, when the repository
// is one directory of a bigger one and its files are written as if they still were there.
bool canMean(const std::string& name, const std::string& path);

struct UnchangedFile {
    std::string path, text;
    bool isSource = false;  // C, C++ or Objective-C
};

// What the comparison may ask about the files that did not change. All questions can cost time, so they are asked late.
struct Repository {
    // How much work the search for functions that were cut out of others may be, in cells of the tables in align.cpp. This many take about ten seconds.
    size_t patience = 3'000'000'000;
    // The files of the new side that an #include with this name could mean.
    std::function<std::vector<std::string>(const std::string& name)> files;
    // The templates like config.h.in that the change touches, with their old text. Nothing for a new one.
    struct Template {
        std::string path;
        std::optional<std::string> oldText;
    };
    std::vector<Template> templates;
    // Whether two files of the new side can be one: they have the same text, or one of them is a link.
    std::function<bool(const std::string& a, const std::string& b)> maybeSame;
    // Whether some file of the old side has this #include line, for example "#include <a/b.h>" or "@import A;". Nothing when nobody can tell.
    std::function<std::optional<bool>(const std::string& directive)> includedBefore;
    // Whether some file of the old side includes a header whose name starts with this, "boost/" for example, and the repository does
    // not have that header. "Q" stands for <QString> and the like. False when nobody can tell.
    std::function<bool(const std::string& library)> libraryBefore;
    // Whether the old files include headers of this directory, "lib/sub/" for example, and the repository has all of them.
    std::function<bool(const std::string& directory)> ownDirectory;
    // Whether either side has a C++ source file. Without one, extern "C" means nothing.
    std::function<bool()> hasCpp;
    // The unchanged files that have one of these words. Nothing when nobody can tell.
    std::function<std::optional<std::vector<UnchangedFile>>(const std::vector<std::string>& words)> withWords;
    // The #include and #if lines of all files on the new side. Nothing when nobody can tell.
    std::function<std::optional<std::vector<FileLines>>()> directives;
    // The lines on the new side that define or undefine one of these macros. None when nobody can tell.
    std::function<std::vector<Definition>(const std::vector<std::string>& names)> definitions;
    // A file of the new side.
    std::function<std::string(const std::string& path)> text;
    // Many of them at once.
    std::function<std::map<std::string, std::string>(const std::vector<std::string>& paths)> texts;
    // What pragmas ask for at the start of headers that did not change, on both sides, see HeaderPragmas.
    std::map<std::string, Entered> enteredBefore, enteredAfter;
    std::function<SourceFile(const std::string& path, const std::string& text, Entered entered)> readUnder;
};

Report compare(const std::vector<SourceFile>& before, const std::vector<SourceFile>& after, const Repository& repository = {});

}  // namespace rsmo
