// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The state between the two patches of rsmovedonly split.
#include <optional>

#include "split.h"
#include "test.h"

namespace {

// What the command does, without a repository. Nothing when it finds no such state.
std::optional<Files> middleOf(const Files& before, const Files& after) {
    std::vector<rsmo::ChangedFile> changed;
    Files was = before, now = after;
    for (const auto& [path, text] : before) {
        const auto other = after.find(path);
        if (other != after.end() && other->second == text) {
            was.erase(path);
            now.erase(path);
        } else {
            changed.push_back({path, true, other != after.end(), text, other != after.end() ? other->second : std::string()});
        }
    }
    for (const auto& [path, text] : after)
        if (!before.count(path)) changed.push_back({path, false, true, {}, text});
    rsmo::MoveSplit split(changed, check(was, now));
    for (int round = 0; round < 24; ++round) {
        if (!split.moves()) return std::nullopt;
        Files middle = before;
        for (const auto& [path, text] : split.middle()) {
            if (text) middle[path] = *text;
            else middle.erase(path);
        }
        Files a = before, b = middle;
        for (const auto& [path, text] : before)
            if (b.count(path) && b[path] == text) a.erase(path), b.erase(path);
        const rsmo::Report answer = check(a, b);
        if (answer.verdict == rsmo::Verdict::Yes) return answer.moved > 0 ? std::optional(middle) : std::nullopt;
        if (!split.repair(answer)) return std::nullopt;
    }
    return std::nullopt;
}

bool gives(const Files& before, const Files& after, const Files& wanted) {
    const auto middle = middleOf(before, after);
    return middle && *middle == wanted;
}

const std::string kF = "int f(int a) {\n    return a + 1;\n}\n", kF2 = "int f(int a) {\n    return a + 2;\n}\n", kG = "int g() {\n    return 7;\n}\n", kG2 = "int g() {\n    return 8;\n}\n";

}  // namespace

TEST(splitMovedAndChanged) {
    EXPECT(gives({{"a.cpp", kF + "\n" + kG}}, {{"a.cpp", kG}, {"b.cpp", kF2}}, {{"a.cpp", kG}, {"b.cpp", kF}}));
}

TEST(splitChangeBesideTheMove) {
    EXPECT(gives({{"a.cpp", kF + "\n" + kG}}, {{"a.cpp", kG2}, {"b.cpp", kF}}, {{"a.cpp", kG}, {"b.cpp", kF}}));
}

TEST(splitNewAndGoneCode) {
    const std::string fresh = "int fresh() { return 0; }\n", gone = "int gone() { return 1; }\n";
    EXPECT(gives({{"a.cpp", kF + "\n" + gone + "\n" + kG}}, {{"a.cpp", kG + "\n" + fresh}, {"b.cpp", fresh + "\n" + kF}}, {{"a.cpp", gone + "\n" + kG}, {"b.cpp", kF}}));
}

TEST(splitFileWithANewName) {
    // The first patch has only the new name.
    EXPECT(gives({{"a.cpp", "// about\n\n" + kF + "\n\n" + kG}}, {{"b.cpp", "// about it\n\n" + kF2 + "\n" + kG}}, {{"b.cpp", "// about\n\n" + kF + "\n\n" + kG}}));
}

TEST(splitIntoAFileThatWasThere) {
    EXPECT(gives({{"a.cpp", kF + "\n" + kG}, {"b.cpp", "int x;\n\nint y;\n"}}, {{"a.cpp", kG}, {"b.cpp", "int x;\n\n" + kF2 + "\nint y = 1;\n"}},
                 {{"a.cpp", kG}, {"b.cpp", "int x;\n\n" + kF + "\nint y;\n"}}));
}

TEST(splitHeaderForTheMovedFunction) {
    const std::string call = "int h() { return f(1); }\n", call2 = "int h() { return f(2); }\n";
    const Files before = {{"a.cpp", "static " + kF + "\n" + call}};
    const Files after = {{"a.cpp", "#include \"b.h\"\n\n" + call2}, {"b.cpp", "#include \"b.h\"\n\n" + kF2}, {"b.h", "#pragma once\nint f(int a);\n"}};
    const auto middle = middleOf(before, after);
    EXPECT(middle.has_value());
    if (!middle) return;
    EXPECT(middle->at("b.cpp") == "#include \"b.h\"\n\n" + kF);
    EXPECT(middle->at("b.h") == after.at("b.h"));
    EXPECT(middle->at("a.cpp").find("#include \"b.h\"\n") != std::string::npos);
    EXPECT(middle->at("a.cpp").find(call) != std::string::npos);
    EXPECT(middle->at("a.cpp").find("static") == std::string::npos);
}

TEST(splitUnrelatedFileStaysOut) {
    EXPECT(gives({{"a.cpp", kF + "\n" + kG}, {"c.cpp", "#include \"present.h\"\nint c = 1;  // one\n"}}, {{"a.cpp", kG}, {"b.cpp", kF}, {"c.cpp", "#include \"other.h\"\nint c = 1;  // two\n"}},
                 {{"a.cpp", kG}, {"b.cpp", kF}, {"c.cpp", "#include \"present.h\"\nint c = 1;  // one\n"}}));
}

TEST(splitClassWithAGoneMember) {
    const std::string was = "class A {\n    int gone_;\n\npublic:\n    int size() const { return 1; }\n    int kept;\n};\n", now = "class A {\npublic:\n    int size() const { return 2; }\n    int kept;\n    int fresh;\n};\n";
    EXPECT(gives({{"a.cpp", was + "\n" + kG}}, {{"a.cpp", kG}, {"a.h", "#pragma once\n\n" + now}}, {{"a.cpp", kG}, {"a.h", "#pragma once\n\n" + was}}));
}

TEST(splitMethodOutOfItsClass) {
    const Files before = {{"a.h", "#pragma once\nclass A {\npublic:\n    int size() const {\n        return 1;\n    }\n    int kept;\n};\n"}};
    const Files after = {{"a.h", "#pragma once\nclass A {\npublic:\n    int size() const;\n    int kept;\n    int fresh;\n};\n"}, {"a.cpp", "#include \"a.h\"\n\nint A::size() const {\n    return 2;\n}\n"}};
    const auto middle = middleOf(before, after);
    EXPECT(middle.has_value());
    if (!middle) return;
    EXPECT(middle->at("a.cpp") == "#include \"a.h\"\n\nint A::size() const {\n    return 1;\n}\n");
    EXPECT(middle->at("a.h") == "#pragma once\nclass A {\npublic:\n    int size() const;\n    int kept;\n};\n");
}

TEST(splitCommentGoesWithItsCode) {
    const std::string about = "/**\n  Adds one.\n\n  Not two.\n*/\n";
    EXPECT(gives({{"a.cpp", about + kF + "\n" + kG}}, {{"a.cpp", kG}, {"b.cpp", "/** Adds two. */\n" + kF2}}, {{"a.cpp", kG}, {"b.cpp", about + kF}}));
}

TEST(splitCommentBehindCode) {
    // The comment starts in the line of x and ends above f.
    const std::string start = "int x;  /* one\n\n two */\n";
    EXPECT(gives({{"a.cpp", start + kF + "\n" + kG}}, {{"a.cpp", start + kG2}, {"b.cpp", kF}}, {{"a.cpp", start + "\n" + kG}, {"b.cpp", kF}}));
}

TEST(splitWithOtherIndentation) {
    EXPECT(gives({{"a.cpp", "namespace n {\n" + kF + "\n" + kG + "}\n"}}, {{"a.cpp", "namespace n {\n" + kG + "}\n"}, {"b.cpp", "namespace n {\n  int f(int a) {\n      return a + 2;\n  }\n}\n"}},
                 {{"a.cpp", "namespace n {\n\n" + kG + "}\n"}, {"b.cpp", "namespace n {\n  int f(int a) {\n      return a + 1;\n  }\n}\n"}}));
}

TEST(splitRawStringKeepsItsLines) {
    const std::string was = "const char* s = R\"(a\n  b)\";\nint one = 1;\n", now = "  const char* s = R\"(a\n  c)\";\n";
    const auto middle = middleOf({{"a.cpp", was + kG}}, {{"a.cpp", "int one = 1;\n" + kG}, {"b.cpp", now}});
    EXPECT(middle.has_value() && middle->at("b.cpp").find("R\"(a\n  b)\"") != std::string::npos);
}

TEST(splitNoLineEndAtTheEnd) {
    EXPECT(gives({{"a.cpp", kF + kG + "int last;"}}, {{"a.cpp", kF + "int last = 1;"}, {"b.cpp", "int g() {\n    return 8;\n}"}}, {{"a.cpp", kF + "int last;"}, {"b.cpp", kG}}));
}

TEST(splitNothingToSplit) {
    EXPECT(!middleOf({{"a.cpp", kF}}, {{"a.cpp", kF2}}));
    EXPECT(!middleOf({{"a.cpp", kF}}, {{"a.cpp", kF}, {"b.cpp", kG}}));
    EXPECT(!middleOf({{"a.cpp", kF}}, {{"a.cpp", ""}}));
    EXPECT(!middleOf({}, {{"a.cpp", kF}}));
    EXPECT(!middleOf({{"a.cpp", kG + kF}}, {{"a.cpp", kF2 + kG}}));  // only inside of one file
}

TEST(splitUnreadableFileStaysOut) {
    EXPECT(gives({{"a.cpp", kF + "\n" + kG}, {"bad.cpp", "int x = (;\n"}}, {{"a.cpp", kG}, {"b.cpp", kF2}, {"bad.cpp", "int y = (;\n"}}, {{"a.cpp", kG}, {"b.cpp", kF}, {"bad.cpp", "int x = (;\n"}}));
    EXPECT(!middleOf({{"a.cpp", kF + "\n" + kG}}, {{"a.cpp", kG + "}\n"}, {"b.cpp", kF2}}));
}

TEST(declarationWithAnEmptyParameter) {
    // This ended the program before 1.0.0.
    EXPECT(check({{"a.cpp", "T f(a, );\nint x;\n"}}, {{"b.cpp", "int x;\n"}}).verdict == rsmo::Verdict::No);
}

TEST(splitSpaceInAStringOfAClass) {
    const std::string was = "class A {\npublic:\n    const char* a() const { return \"rm a\"; }\n    int kept;\n};\n", now = "class A {\npublic:\n    const char* a() const { return \"rma\"; }\n    int kept;\n};\n";
    EXPECT(gives({{"a.cpp", was + "\n" + kG}}, {{"a.cpp", kG}, {"b.cpp", now}}, {{"a.cpp", kG}, {"b.cpp", was}}));
}
