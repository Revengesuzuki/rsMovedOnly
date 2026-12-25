// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test.h"

using rsmo::Report;
using rsmo::Verdict;

namespace {
bool yes(const Report& r) { return r.verdict == Verdict::Yes; }
bool no(const Report& r) { return r.verdict == Verdict::No; }
}  // namespace

TEST(function_to_another_file) {
    const Report r = check({{"a.cpp", "int f() { return 1; }\nint g() { return 2; }\n"}, {"b.cpp", "int h();\n"}},
                           {{"a.cpp", "int g() { return 2; }\n"}, {"b.cpp", "int h();\nint f()\n{\n    return 1;\n}\n"}});
    EXPECT(yes(r));
    EXPECT(r.moved == 1);
    EXPECT(r.pieces == 3);
}

TEST(one_space_inside_a_string) {
    const Report r = check({{"a.cpp", "void f() { run(\"rm -rf %s/tmp\"); }"}}, {{"b.cpp", "void f() { run(\"rm -rf %s /tmp\"); }"}});
    EXPECT(no(r));
    EXPECT(r.differences.size() == 1);
    EXPECT(r.differences[0].edits.size() == 1);
    EXPECT(r.differences[0].edits[0].oldCode == "\"rm -rf %s/tmp\"");
}

// ---- class members in another order: these used to be false alarms

TEST(member_functions_in_another_order) {
    const Report r = check({{"a.h", "class A {\npublic:\n  void f();\n  void g() { f(); }\n  int h() const;\n};"}},
                           {{"a.h", "class A {\npublic:\n  int h() const;\n  void g() { f(); }\n  void f();\n};"}});
    EXPECT(yes(r));
    EXPECT(r.notes.empty());
}

TEST(data_members_in_another_order) {
    const Report r = check({{"a.h", "class A {\n  int a;\n  int b;\n public:\n  void f();\n};"}}, {{"a.h", "class A {\n public:\n  void f();\n private:\n  int b;\n  int a;\n};"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "data members of A are in another order"));
}

TEST(private_members_gathered_in_one_place) {
    const Report r = check({{"a.h", "class A {\nprivate:\n  int a;\npublic:\n  A();\nprivate:\n  void f(int x);\npublic:\n  int g();\n};"}},
                           {{"a.h", "class A {\npublic:\n  A();\n  int g();\nprivate:\n  int a;\n  void f(int x);\n};"}});
    EXPECT(yes(r));
    EXPECT(r.notes.empty());
}

TEST(overloads_in_another_order) {
    const Report r = check({{"a.h", "struct A { void f(int); void f(long); enum E { x, y }; friend struct B; };"}},
                           {{"a.h", "struct A { friend struct B; void f(long); enum E { x, y }; void f(int); };"}});
    EXPECT(yes(r));
}

TEST(a_member_that_became_private) {
    const Report r = check({{"a.h", "class A {\nprivate:\n  int a;\npublic:\n  int g();\n  int h();\n};"}}, {{"a.h", "class A {\nprivate:\n  int g();\n  int a;\npublic:\n  int h();\n};"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "access changed from public: to private:"));
}

TEST(a_member_of_another_class) {
    const Report r = check({{"a.h", "struct A { int x; }; struct B { int y; };"}}, {{"a.h", "struct A { }; struct B { int y; int x; };"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "now belongs to class B"));
}

// ---- heads that have to change with the place

TEST(static_function_gets_a_header) {
    const Report r = check({{"a.cpp", "static int f(int x) { return x; }\nint g() { return f(1); }"}},
                           {{"a.cpp", "#include \"b.h\"\nint g() { return f(1); }"}, {"b.h", "#pragma once\nint f(int x);\n"}, {"b.cpp", "#include \"b.h\"\nint f(int x) { return x; }"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "head of function f"));
    EXPECT(mentions(r.adjusted, "declaration f added"));
}

TEST(inline_method_goes_to_the_source_file) {
    const char* before = "class A {\npublic:\n  struct R { int v; };\n  virtual R f(int x = 3) const { return {x}; }\n};";
    const char* header = "class A {\npublic:\n  struct R { int v; };\n  virtual R f(int x = 3) const;\n};";
    EXPECT(yes(check({{"a.h", before}}, {{"a.h", header}, {"a.cpp", "#include \"a.h\"\nA::R A::f(int x) const { return {x}; }"}})));
    const Report lost = check({{"a.h", before}}, {{"a.h", "class A {\npublic:\n  struct R { int v; };\n  R f(int x = 3) const;\n};"}, {"a.cpp", "#include \"a.h\"\nA::R A::f(int x) const { return {x}; }"}});
    EXPECT(no(lost));
    EXPECT(mentions(lost.differences, "lost 'virtual'"));
    const Report other = check({{"a.h", before}}, {{"a.h", "class A {\npublic:\n  struct R { int v; };\n  virtual R f(int x = 4) const;\n};"}, {"a.cpp", "#include \"a.h\"\nA::R A::f(int x) const { return {x}; }"}});
    EXPECT(no(other));
    EXPECT(mentions(other.differences, "gained 'argument 1 defaults to 4'"));
}

TEST(inline_method_leaves_and_changes_its_access) {
    const Report r = check({{"a.h", "class A {\npublic:\n  int f() { return 1; }\n};"}}, {{"a.h", "class A {\nprivate:\n  int f();\n};"}, {"a.cpp", "#include \"a.h\"\nint A::f() { return 1; }"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "access changed from public: to private:"));
}

TEST(out_of_the_unnamed_namespace) {
    const Report r = check({{"a.cpp", "namespace n { namespace { int f() { return 1; } } }"}}, {{"b.cpp", "namespace n { int f() { return 1; } }"}, {"b.h", "namespace n { int f(); }"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "left the unnamed namespace"));
}

TEST(into_another_namespace) {
    const Report r = check({{"a.cpp", "namespace a { int f() { return 1; } }"}}, {{"a.cpp", "namespace b { int f() { return 1; } }"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "from namespace a to namespace b"));
}

TEST(a_namespace_the_file_already_used) {
    const Files before = {{"a.cpp", "using namespace n;\nstatic int f(int a) { return a; }\nvoid X::g() { f(1); }\nint h() { return 1; }"}};
    const Report r = check(before, {{"a.cpp", "using namespace n;\nint h() { return 1; }"}, {"b.h", "#pragma once\nnamespace n { int f(int a); }"}, {"b.cpp", "#include \"b.h\"\nnamespace n {\nint f(int a) { return a; }\nvoid X::g() { f(1); }\n}"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "is now written in namespace n"));
    EXPECT(no(check(before, {{"a.cpp", "using namespace n;\nint h() { return 1; }"}, {"b.cpp", "namespace m {\nstatic int f(int a) { return a; }\nvoid X::g() { f(1); }\n}"}})));
}

TEST(under_another_condition) {
    const Report r = check({{"a.cpp", "#ifdef WIN\nint f() { return 1; }\n#endif\nint g() { return 2; }"}}, {{"a.cpp", "#ifdef WIN\n#endif\nint f() { return 1; }\nint g() { return 2; }"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "was under '#ifdef WIN'"));
    EXPECT(yes(check({{"a.h", "#ifndef A_H\n#define A_H\nint f();\nint g();\n#endif"}}, {{"a.h", "#ifndef A_H\n#define A_H\nint g();\n#endif"}, {"b.h", "#ifndef B_H\n#define B_H\nint f();\n#endif"}})));
}

// ---- changes around the code that the first trial let through

TEST(includes) {
    const Files before = {{"a.cpp", "#include \"a.h\"\n#include <util/x.h>\nint f() { return 1; }\nint g() { return 2; }"}};
    auto after = [&](const std::string& include) { return check(before, {{"a.cpp", "#include \"a.h\"\nint g() { return 2; }"}, {"b.cpp", include + "\nint f() { return 1; }"}}); };
    EXPECT(yes(after("#include <util/x.h>")));
    EXPECT(yes(after("#include <vector>")));
    EXPECT(yes(after("#include \"b.h\"")));
    EXPECT(no(after("#include <util/xx.h>")));
    EXPECT(no(after("#include <vectors>")));
    const Report known = after("#include \"present.h\"");
    EXPECT(yes(known));
    EXPECT(mentions(known.notes, "what it brings is not checked"));
    // no code came or went here, so the include is not part of a move
    EXPECT(no(check({{"a.cpp", "#include \"a.h\"\nint f();"}}, {{"a.cpp", "#include \"present.h\"\nint f();"}})));
    EXPECT(no(check({{"a.cpp", "#include \"q.h\"\nint f();"}}, {{"a.cpp", "int f();"}})));
}

TEST(declarations) {
    EXPECT(no(check({{"a.h", "int f(int a);\nint g();"}}, {{"a.h", "int g();\nint f(long a);"}})));
    EXPECT(no(check({{"a.h", "int f(int a);"}}, {{"a.h", "int f(int b);"}})));
    EXPECT(no(check({{"a.h", "int f(int a);"}}, {{"a.h", "int f(int a);\nint h();"}})));
    EXPECT(no(check({{"a.h", "class A;\nclass B;"}}, {{"a.h", "class A;\nclass C;"}})));
    EXPECT(no(check({{"a.h", "extern int x;\n"}}, {{"a.h", "int x;\n"}})));
}

TEST(using_lines) {
    EXPECT(no(check({{"a.cpp", "using std::swap;\nint f();"}}, {{"a.cpp", "using std::swop;\nint f();"}})));
    EXPECT(no(check({{"a.cpp", "typedef int num;\nint f();"}}, {{"a.cpp", "typedef long num;\nint f();"}})));
    EXPECT(yes(check({{"a.cpp", "using std::swap;\nint f() { return 1; }\nint g() { return 1; }"}}, {{"a.cpp", "using std::swap;\nint f() { return 1; }"}, {"b.cpp", "using std::swap;\nint g() { return 1; }"}})));
}

TEST(preprocessor_lines) {
    EXPECT(no(check({{"a.cpp", "#define N 1\nint f();"}}, {{"a.cpp", "#define N 2\nint f();"}})));
    EXPECT(no(check({{"a.cpp", "#pragma pack(1)\nint f();"}}, {{"a.cpp", "#pragma pack(2)\nint f();"}})));
    EXPECT(no(check({{"a.cpp", "#if A\nint f();\n#endif"}}, {{"a.cpp", "#if B\nint f();\n#endif"}})));
    EXPECT(no(check({{"a.h", "#ifndef A_H\n#define A_H\nint f();\n#endif"}}, {{"a.h", "#ifndef A_H\n#define A_G\nint f();\n#endif"}})));
    EXPECT(no(check({{"a.h", "#pragma once\nint f();"}}, {{"a.h", "int f();"}})));
}

TEST(macro_line_keeps_its_neighbour) {
    EXPECT(no(check({{"a.cpp", "SECTION(fast)\nint a;\nint b;"}}, {{"a.cpp", "int a;\nSECTION(fast)\nint b;"}})));
    EXPECT(yes(check({{"a.cpp", "SECTION(fast)\nint a;\nint b;"}}, {{"a.cpp", "int b;\nSECTION(fast)\nint a;"}})));
}

// ---- a part of a function becomes a function

namespace {
const char* const kWhole = "int f(int a) {\n  int sum = 0;\n  for (int i = 0; i < a; ++i) {\n    if (i % 3 == 0) continue;\n    sum += table[i] * weight(i);\n  }\n  report(sum);\n  return sum;\n}";
const char* const kRest = "int f(int a) {\n  int sum = 0;\n  add_all(a, sum);\n  report(sum);\n  return sum;\n}";
const char* const kPart = "void add_all(int a, int& sum) {\n  for (int i = 0; i < a; ++i) {\n    if (i % 3 == 0) continue;\n    sum += table[i] * weight(i);\n  }\n}\n";
}  // namespace

TEST(part_becomes_a_function) {
    const Report r = check({{"a.cpp", kWhole}}, {{"a.cpp", std::string("#include \"b.h\"\n") + kRest}, {"b.cpp", kPart}, {"b.h", "#pragma once\nvoid add_all(int a, int& sum);"}});
    EXPECT(no(r));  // f did change
    EXPECT(r.differences.size() == 2);
    EXPECT(mentions(r.differences, "function add_all is new, its body is lines 3-6 of function f, nothing changed"));
    EXPECT(mentions(r.differences, "function f gave away the lines below"));
    EXPECT(r.differences[0].edits.size() == 1);
    EXPECT(r.differences[0].edits[0].oldCode.empty());
    EXPECT(r.differences[0].edits[0].newCode == "add_all(a, sum);");
    EXPECT(mentions(r.adjusted, "declaration add_all added, it belongs to a function listed above"));
}

TEST(part_becomes_a_function_with_one_edit) {
    std::string part = kPart;
    part.replace(part.find("% 3"), 3, "% 4");
    const Report r = check({{"a.cpp", kWhole}}, {{"a.cpp", part + kRest}});
    EXPECT(no(r));
    EXPECT(!mentions(r.differences, "nothing changed"));
    bool shown = false;
    for (const rsmo::Finding& x : r.differences)
        for (const rsmo::Edit& e : x.edits) shown = shown || (e.oldCode == "3" && e.newCode == "4");
    EXPECT(shown);
}

TEST(function_goes_back_into_its_caller) {
    const Report r = check({{"a.cpp", std::string(kPart) + kRest}}, {{"a.cpp", kWhole}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "function add_all is gone, its body is now lines 3-6 of function f, nothing changed"));
}

TEST(an_unrelated_new_function_is_no_part) {
    const Report r = check({{"a.cpp", kWhole}}, {{"a.cpp", std::string(kRest) + "\nvoid add_all(int a, int& sum) { while (a-- > 0) sum = combine(sum, load(a), store(a), flags, mode); }"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "function add_all is new"));
    EXPECT(!mentions(r.differences, "its body is"));
}

// ---- things that only look the same

TEST(copies_and_losses) {
    EXPECT(no(check({{"a.cpp", "int f() { return 1; }"}}, {{"a.cpp", "int f() { return 1; }"}, {"b.cpp", "int f() { return 1; }"}})));
    EXPECT(no(check({{"a.cpp", "int f() { return 1; }\nint g() { return 1; }"}}, {{"a.cpp", "int f() { return 1; }"}})));
}

TEST(statements_in_another_order) {
    EXPECT(no(check({{"a.cpp", "void f() { a(); b(); }"}}, {{"a.cpp", "void f() { b(); a(); }"}})));
}

TEST(names_that_mean_something_else_in_the_new_file) {
    const Report r = check({{"a.cpp", "#define LIMIT 10\nint f() { return LIMIT; }\nint k = LIMIT;"}, {"b.cpp", "#define LIMIT 99\nint g() { return LIMIT; }"}},
                           {{"a.cpp", "#define LIMIT 10\nint k = LIMIT;"}, {"b.cpp", "#define LIMIT 99\nint g() { return LIMIT; }\nint f() { return LIMIT; }"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "moved code uses 'LIMIT'"));
}

TEST(unreadable_files_are_never_a_yes) {
    const Report r = check({{"a.cpp", "int f() { return 1; }"}}, {{"a.cpp", "int f() { return 1; }"}, {"b.cpp", "int g() {"}});
    EXPECT(r.verdict == Verdict::CannotTell);
    EXPECT(r.unreadable.size() == 1);
}

TEST(comments_and_spacing) {
    const Report r = check({{"a.cpp", "int f() { return 1; } // one"}}, {{"b.cpp", "// uno\nint f()\n{\n\treturn 1;\n}"}});
    EXPECT(yes(r));
    EXPECT(r.comments == 1);
}

// ---- lines around the code that have to follow it

TEST(an_outside_include_that_other_files_use) {
    const Files before = {{"a.cpp", "int f() { return 1; }\nint g() { return 2; }"}};
    auto after = [&](const std::string& include) { return check(before, {{"a.cpp", "int g() { return 2; }"}, {"b.cpp", include + "\nint f() { return 1; }"}}); };
    const Report r = after("#include <outside/known.h>");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "'#include <outside/known.h>' was in none of the old files"));
    EXPECT(no(after("#include <outside/new.h>")));
    EXPECT(no(check({{"a.cpp", "int f();"}}, {{"a.cpp", "#include <outside/known.h>\nint f();"}})));  // nothing moved
}

TEST(an_include_for_a_file_that_lost_its_header) {
    const char* const old = "#pragma once\nint f();\nint g();";
    const Files after = {{"a.h", "#pragma once\nint g();"}, {"b.h", "#pragma once\nint f();"}, {"c.cpp", "#include \"a.h\"\n#include \"present.h\"\nint h() { return 1; }"}};
    EXPECT(yes(check({{"a.h", old}, {"c.cpp", "#include \"a.h\"\nint h() { return 1; }"}}, after)));
    EXPECT(no(check({{"a.h", old}, {"c.cpp", "#include \"other.h\"\nint h() { return 1; }"}}, after)));
}

TEST(an_include_path_that_only_looks_moved) {
    auto change = [](const std::string& from, const std::string& to) { return check({{"a.cpp", "#include \"" + from + "\"\nint f();"}}, {{"a.cpp", "#include \"" + to + "\"\nint f();"}}); };
    EXPECT(no(change("one/twin.h", "two/twin.h")));  // both exist, so this is another header
    EXPECT(yes(change("gone/twin.h", "two/twin.h")));
    EXPECT(no(change("gone/string.h", "string.h")));
}

TEST(an_include_inside_a_piece) {
    auto change = [](const std::string& from, const std::string& to) {
        return check({{"a.cpp", "enum E {\n#include \"" + from + "\"\n};\nvoid f() {\n#include \"" + from + "\"\n  g();\n}"}},
                     {{"a.cpp", "enum E {\n#include \"" + to + "\"\n};\nvoid f() {\n#include \"" + to + "\"\n  g();\n}"}});
    };
    const Report r = change("gone/twin.h", "two/twin.h");
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "an include inside function f has another path"));
    EXPECT(no(change("one/twin.h", "two/twin.h")));
    EXPECT(no(change("gone/twin.h", "two/twins.h")));
    EXPECT(no(check({{"a.cpp", "void f() {\n#include \"gone/twin.h\"\n  g();\n}"}}, {{"a.cpp", "void f() {\n#include \"two/twin.h\"\n  h();\n}"}})));
}

TEST(undef_leaves_with_its_define) {
    const Files before = {{"a.cpp", "#define N 4\nint f() { return N; }\n#undef N\nint g() { return 2; }"}};
    const Report r = check(before, {{"a.cpp", "int g() { return 2; }"}, {"b.cpp", "#define N 4\nint f() { return N; }"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "macro N stays defined to the end of b.cpp"));
    EXPECT(no(check(before, {{"a.cpp", "#define N 4\nint f() { return N; }\nint g() { return 2; }"}})));
    const Files used = {{"a.cpp", "#define N 4\nint f() { return N; }\n#undef N\nint g() { return N; }"}};
    EXPECT(no(check(used, {{"a.cpp", "int g() { return N; }"}, {"b.cpp", "#define N 4\nint f() { return N; }"}})));
}

TEST(a_define_that_both_files_need) {
    const Files before = {{"a.cpp", "#define TYPE \"x\"\nvoid f() { log(TYPE); }\nvoid g() { log(TYPE); }"}, {"b.cpp", "int h() { return 1; }"}};
    const std::string rest = "#define TYPE \"x\"\nvoid g() { log(TYPE); }";
    EXPECT(yes(check(before, {{"a.cpp", rest}, {"b.cpp", "#define TYPE \"x\"\nint h() { return 1; }\nvoid f() { log(TYPE); }"}})));
    EXPECT(no(check(before, {{"a.cpp", rest}, {"b.cpp", "#define TYPE \"y\"\nint h() { return 1; }\nvoid f() { log(TYPE); }"}})));
    EXPECT(no(check(before, {{"a.cpp", before.at("a.cpp")}, {"b.cpp", "#define TYPE \"x\"\nint h() { return 1; }"}})));  // no code came here
    const Files busy = {{"a.cpp", before.at("a.cpp")}, {"b.cpp", "int h() { return TYPE[0]; }"}};
    EXPECT(no(check(busy, {{"a.cpp", rest}, {"b.cpp", "#define TYPE \"x\"\nint h() { return TYPE[0]; }\nvoid f() { log(TYPE); }"}})));
    EXPECT(mentions(check(before, {{"a.cpp", rest}, {"b.cpp", "int h() { return 1; }"}, {"c.h", "#pragma once\n#define TYPE \"x\"\nvoid f() { log(TYPE); }"}}).notes, "copied into a file that others include"));
}

TEST(using_the_namespace_the_code_came_from) {
    const Files before = {{"a.h", "#pragma once\nnamespace n { struct X { int f() { return 1; } }; }"}};
    const std::string header = "#pragma once\nnamespace n { struct X { int f(); }; }";
    EXPECT(yes(check(before, {{"a.h", header}, {"a.cpp", "#include \"a.h\"\nusing namespace n;\nint X::f() { return 1; }"}})));
    EXPECT(no(check(before, {{"a.h", header}, {"a.cpp", "#include \"a.h\"\nusing namespace n;\nusing namespace m;\nint X::f() { return 1; }"}})));
    EXPECT(no(check(before, {{"a.h", header}, {"b.h", "#pragma once\n#include \"a.h\"\nusing namespace n;\ninline int X::f() { return 1; }"}})));
}

TEST(a_macro_line_that_needs_nothing_after_it) {
    const Files before = {{"a.cpp", "PARSER(x, y)\nint a;\nint b;"}, {"b.cpp", "int c;"}};
    const Report r = check(before, {{"a.cpp", "int a;\nint b;"}, {"b.cpp", "int c;\nPARSER(x, y)"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "macro line PARSER(x, y) now stands before nothing"));
    EXPECT(no(check(before, {{"a.cpp", "int a;\nint b;"}, {"b.cpp", "PARSER(x, y)\nint c;"}})));
    EXPECT(no(check({{"a.h", "#pragma once\nPARSER(x, y)\nint a;\nint b;"}}, {{"a.h", "#pragma once\nint a;\nint b;\nPARSER(x, y)"}})));  // the file that includes a.h goes on
}

TEST(a_function_after_a_registration_line) {
    EXPECT(yes(check({{"a.c", "int f(void) { return 1; }\ntype_init(things)\nint g(void) { return 2; }"}, {"b.c", "int h(void) { return 3; }"}},
                     {{"a.c", "int f(void) { return 1; }\ntype_init(things)"}, {"b.c", "int h(void) { return 3; }\nint g(void) { return 2; }"}})));
    EXPECT(yes(check({{"a.c", "int x_init(void)\n{ return 1; }\nint g(void) { return 2; }"}}, {{"a.c", "int g(void) { return 2; }\nint x_init(void) { return 1; }"}})));
}

TEST(two_ways_to_write_one_condition) {
    const Files before = {{"a.cpp", "#ifndef ONE\nint f() { return 1; }\n#endif\nint g() { return 2; }"}};
    EXPECT(yes(check(before, {{"a.cpp", "#ifdef ONE\n#else\nint f() { return 1; }\n#endif\nint g() { return 2; }"}})));
    EXPECT(yes(check(before, {{"a.cpp", "#if !defined(ONE)\nint f() { return 1; }\n#endif\nint g() { return 2; }"}})));
    EXPECT(no(check(before, {{"a.cpp", "#ifdef ONE\nint f() { return 1; }\n#endif\nint g() { return 2; }"}})));
    EXPECT(no(check(before, {{"a.cpp", "#ifndef ONE\n#else\nint f() { return 1; }\n#endif\nint g() { return 2; }"}})));
    EXPECT(no(check(before, {{"a.cpp", "#ifdef ONE\n#elif TWO\n#else\nint f() { return 1; }\n#endif\nint g() { return 2; }"}})));
}

TEST(friends_have_no_access) {
    EXPECT(yes(check({{"a.h", "class A {\npublic:\n  friend class B;\n  int f();\nprivate:\n  int x;\n};"}}, {{"a.h", "class A {\npublic:\n  int f();\nprivate:\n  friend class B;\n  int x;\n};"}})));
}
