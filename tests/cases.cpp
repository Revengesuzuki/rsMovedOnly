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

TEST(method_leaves_a_class_template) {
    const auto list = [](const std::string& f, const std::string& rows, const std::string& add) {
        return "#pragma once\nnamespace n {\ntemplate <class T, int N = 3>\nclass List : public Base<T> {\npublic:\n  typedef T* Row;\n  void f(T a)" + f + "\n  Row rows() const" + rows + "\n  template <class U> List& add(U u)" + add + "\n  T* p;\n};\n}\n";
    };
    const std::string f = " { p[N] = a; }", rows = " { return p; }", add = " { p += u; return *this; }";
    const auto to = [&](const std::string& code) { return check({{"a.h", list(f, rows, add)}}, {{"a.h", list(";", ";", ";") + code}}); };
    const std::string t = "template <typename T, int N>\n", all = t + "void n::List<T, N>::f(T a)" + f + "\n" + t + "typename n::List<T, N>::Row n::List<T, N>::rows() const" + rows + "\n" + t + "template <class U> n::List<T, N>& n::List<T, N>::add(U u)" + add + "\n";
    const Report r = to(all);
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "fits its new place"));
    EXPECT(yes(check({{"a.h", list(";", ";", ";") + all}}, {{"a.h", list(f, rows, add)}})));
    const auto spoiled = [&](const std::string& a, const std::string& b) {
        std::string code = all;
        const size_t at = code.find(a);
        return to(at == std::string::npos ? all : code.replace(at, a.size(), b));
    };
    EXPECT(no(spoiled("p[N] = a", "p[N] = b")));
    EXPECT(no(spoiled("int N>", "long N>")));                 // no compiler takes it
    EXPECT(no(spoiled("typename T, int N>", "typename T, int M>")));
    EXPECT(no(spoiled("List<T, N>::f", "List<N, T>::f")));
    EXPECT(no(spoiled("List<T, N>::f", "List<T, 3>::f")));    // only for one of the lists
    EXPECT(no(spoiled("<T, N>::Row n", "<T, N>::Raw n")));
    EXPECT(no(spoiled("typename n::List", "typename n::Lost")));
    EXPECT(no(spoiled("class U", "class V")));
    EXPECT(no(spoiled("rows() const", "rows()")));
}

TEST(method_leaves_a_partial_specialization) {
    const std::string c = "template <class T> struct A { void f(); };\n", body = " { return 1; }";
    const auto part = [&](const std::string& f) { return c + "template <class T> struct A<T*> {\n  int f()" + f + "\n};\n"; };
    EXPECT(yes(check({{"a.h", part(body)}}, {{"a.h", part(";") + "template <class T> int A<T*>::f()" + body}})));
    EXPECT(no(check({{"a.h", part(body)}}, {{"a.h", part(";") + "template <class T> int A<T>::f()" + body}})));
    // the body for one type is another function
    const auto whole = [&](const std::string& f) { return "template <class T> struct A {\n  int f()" + f + "\n};\n"; };
    EXPECT(yes(check({{"a.h", whole(body)}}, {{"a.h", whole(";") + "template <class T> int A<T>::f()" + body}})));
    EXPECT(no(check({{"a.h", whole(body)}}, {{"a.h", whole(";") + "template <> int A<int>::f()" + body}})));
}

TEST(template_lines_of_classes) {
    const std::string body = " { return 1; }";
    const auto side = [](const std::string& line, const std::string& f) { return line + " struct A {\n  struct In {\n    int f()" + f + "\n  };\n};\n"; };
    const auto to = [&](const std::string& line, const std::string& code) { return check({{"a.h", side(line, body)}}, {{"a.h", side(line, ";") + code + body}}); };
    EXPECT(yes(to("template <typename... Ts>", "template <class... Ts> int A<Ts...>::In::f()")));
    EXPECT(no(to("template <typename... Ts>", "template <class... Ts> int A<Ts>::In::f()")));
    EXPECT(yes(to("template <class T> requires Big<T>", "template <class T> requires Big<T> int A<T>::In::f()")));
    EXPECT(no(to("template <class T> requires Big<T>", "template <class T> int A<T>::In::f()")));
    EXPECT(no(to("template <class T, class = void>", "template <class T, class V> int A<T, V>::In::f()")));  // V has no name in the class
    EXPECT(yes(to("template <class T, template <class> class C = List, int N = (3 > 2)>", "template <class T, template <class> class C, int N> int A<T, C, N>::In::f()")));
    // one class for #if and one for #else, and T is the first in one of them
    const std::string two = "#ifdef X\ntemplate <class T, class U> struct B {\n  int f();\n};\n#else\ntemplate <class U, class T> struct B {\n  int f();\n};\n#endif\n";
    EXPECT(no(check({{"b.h", two + "template <class T, class U> int B<T, U>::f() { return sizeof(T); }\n"}}, {{"b.h", two + "template <class U, class T> int B<U, T>::f() { return sizeof(T); }\n"}})));
}

TEST(a_macro_that_only_the_class_has) {
    const auto side = [](const std::string& get, const std::string& make) { return "class C {\npublic:\n  Q_INVOKABLE int get()" + get + "\n  EXPORT C()" + make + "\n  int n;\n};\n"; };
    const std::string get = " { return n; }", make = " { n = 1; }", before = side(get, make), after = side(";", ";");
    EXPECT(yes(check({{"c.cpp", before}}, {{"c.cpp", after + "int C::get()" + get + "\nC::C()" + make + "\n"}})));
    EXPECT(no(check({{"c.cpp", before}}, {{"c.cpp", after + "long C::get()" + get + "\nC::C()" + make + "\n"}})));
    EXPECT(no(check({{"c.cpp", before}}, {{"c.cpp", after + "OTHER int C::get()" + get + "\nC::C()" + make + "\n"}})));
    EXPECT(no(check({{"c.cpp", before}}, {{"c.cpp", side(";", ";").replace(18, 11, "INVOKABLE_Q") + "int C::get()" + get + "\nC::C()" + make + "\n"}})));
    // it goes back, and the macro is gone
    const Report back = check({{"c.cpp", "class C {\n  API int f();\n};\nint C::f() { return 1; }\n"}}, {{"c.cpp", "class C {\n  int f() { return 1; }\n};\n"}});
    EXPECT(no(back));
    EXPECT(mentions(back.adjusted, "head of function C::f fits its new place"));
}

TEST(a_macro_that_means_inline) {
    const std::string h = "#pragma once\nstruct C {\n  C();\n  int f();\n};\nint g(int x);\n", all = "C::C() { }\nint C::f() { return 1; }\nint g(int x) { return x; }\n";
    const std::string with = "LIB_INLINE C::C() { }\nLIB_INLINE int C::f() { return 1; }\nLIB_INLINE int g(int x) { return x; }\n";
    const std::string both = "#ifdef LIB_ALONE\n#define LIB_INLINE inline  // no library\n#else\n#define LIB_INLINE\n#endif\n";
    const Files old = {{"c.h", h}, {"c.cpp", "#include \"c.h\"\n" + all}}, now = {{"c.h", h}, {"c.cpp", "#include \"c.h\"\n#include \"c.ipp\"\n"}, {"c.ipp", with}};
    const auto to = [&](const std::string& defines) { return check(old, now, false, {{"config.h", defines}}); };
    EXPECT(yes(to(both)));
    EXPECT(mentions(to(both).adjusted, "head of function C::f fits its new place"));
    EXPECT(yes(check(now, old, false, {{"config.h", both}})));
    EXPECT(yes(to("#define LIB_INLINE static inline\n")));
    EXPECT(no(to("")));
    EXPECT(no(to("#define LIB_INLINE\n")));  // empty everywhere: a word for some other program
    EXPECT(no(to("#define LIB_INLINE __declspec(dllexport)\n" + both)));
    EXPECT(no(to("#define LIB_INLINE inline virtual\n")));
    EXPECT(no(to("#define LIB_INLINE(x) inline\n")));
    EXPECT(no(check(old, now, false, {{"config.h.in", "#define LIB_INLINE inline\n"}})));  // nobody knows what is written there
    // the definition goes with the macro
    const Files own = {{"c.h", h}, {"c.cpp", "#include \"c.h\"\n" + both + with}};
    EXPECT(mentions(check(own, old).adjusted, "head of function C::f fits its new place"));
    // the rest of the function counts as before
    Files spoiled = now;
    spoiled["c.ipp"].replace(with.find("int g"), 3, "long");
    EXPECT(no(check(old, spoiled, false, {{"config.h", both}})));
    // a method in a class: static is not a word for the linker there
    const auto in = [&](const std::string& define) { return check({{"d.h", "#pragma once\nstruct D {\n  FN int f() { return 1; }\n};\n"}}, {{"d.h", "#pragma once\nstruct D {\n  int f() { return 1; }\n};\n"}}, false, {{"config.h", define}}); };
    EXPECT(yes(in("#define FN inline\n")));
    EXPECT(no(in("#define FN static\n")));
    // one n for each file, or one for all
    const std::string count = "int next() { static int n; return ++n; }\n";
    const auto next = [&](const std::string& define) { return check({{"a.h", "#pragma once\ninline " + count}}, {{"a.h", "#pragma once\n#include \"b.h\"\n"}, {"b.h", "#pragma once\nLIB_INLINE " + count}}, false, {{"config.h", define}}); };
    EXPECT(yes(next(both)));
    EXPECT(no(next("#define LIB_INLINE static\n")));
}

TEST(state_that_many_headers_leave) {
    // Each header includes the one before it in two ways, and all of them leave the same line behind.
    Files old = {{"h0.h", "#ifdef OLD\n#pragma optimize(\"g\", off)\n#endif\n"}};
    for (int i = 1; i <= 26; ++i) {
        const std::string before = "#include \"h" + std::to_string(i - 1) + ".h\"\n", n = std::to_string(i);
        old["h" + n + ".h"] = "#ifdef A" + n + "\n" + before + "#endif\n#ifdef B" + n + "\n" + before + "#endif\n";
    }
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    Files now = old;
    old["a.c"] = "#include \"h26.h\"\n" + f + g;
    now["a.c"] = "#include \"h26.h\"\n" + f;
    now["b.c"] = "#include \"h26.h\"\n" + g;
    EXPECT(yes(check(old, now)));
    now["b.c"] = g;
    const Report r = check(old, now);
    EXPECT(mentions(r.notes, "#pragma optimize"));
    for (const auto& note : r.notes) EXPECT(note.title.size() < 2000);
}

TEST(new_file_is_included_inside_a_namespace) {
    const std::string f = "int f() { return 1; }\n", g = "struct G {\n  int g();\n};\nint G::g() { return f(); }\n", start = "#pragma once\nnamespace n {\nnamespace m {\n", end = "}\n}\n";
    const Files old = {{"a.h", start + f + g + end}};
    const auto to = [&](const std::string& line, const std::string& file) { return Files{{"a.h", start + f + line + end}, {"a.ipp", file}}; };
    const std::string line = "#include \"a.ipp\"\n";
    const Report r = check(old, to(line, g));
    EXPECT(yes(r));
    EXPECT(yes(check(to(line, g), old)));
    EXPECT(no(check(old, {{"a.h", start + f + end + line}, {"a.ipp", g}})));                                            // outside of it
    EXPECT(no(check(old, {{"a.h", start + f + "}\n" + line + "}\n"}, {"a.ipp", g}})));                                  // only in one of the two
    EXPECT(yes(check(old, {{"a.h", start + f + "}\n" + line + "}\n"}, {"a.ipp", "namespace m {\n" + g + "}\n"}})));    // and the other one in the file
    EXPECT(no(check(old, to(line, start.substr(13) + g + end))));                                                       // n::m::n::m
    // somebody else includes it somewhere else
    EXPECT(no(check(old, to(line, g), false, {{"b.cpp", "#include \"a.ipp\"\n"}})));
    EXPECT(yes(check(old, to(line, g), false, {{"b.cpp", "namespace n { namespace m {\n#include \"a.ipp\"\n} }\n"}})));
    EXPECT(no(check(old, to(line, g), false, {{"partial clone", ""}})));
    // over another file
    EXPECT(yes(check(old, {{"a.h", start + f + line + end}, {"a.ipp", "#include \"b.ipp\"\n"}, {"b.ipp", g}})));
    // two files that include each other
    EXPECT(no(check(old, {{"a.h", start + f + end}, {"a.ipp", "namespace n {\n#include \"b.ipp\"\n}\n"}, {"b.ipp", "namespace m {\n#include \"a.ipp\"\n}\n" + g}})));
    // the file did not change its place, but the line that includes it did
    const auto stays = [&](const std::string& a, const std::string& b) { return Files{{"a.h", a + b}, {"a.ipp", g + "// " + b.substr(0, 1) + "\n"}}; };
    EXPECT(no(check(stays(start + f, line + end), stays(start + f + end, line))));
    EXPECT(no(check({{"a.h", start + f + line + end}}, {{"a.h", start + f + end + line}}, false, {{"a.ipp", g}})));
    EXPECT(no(check({{"a.h", start + f + "#include <x.h>\n" + end}}, {{"a.h", start + f + end + "#include <x.h>\n"}})));
}

TEST(method_with_a_body_has_another_access) {
    const auto c = [](const std::string& hidden, const std::string& open) { return "#pragma once\nclass C {\n" + hidden + " public:\n" + open + "};\n"; };
    const std::string f = "  int f() { return 1; }\n", g = "  int g() { return 2; }\n";
    EXPECT(no(check({{"c.h", c(f + g, "")}}, {{"c.h", c(f, g)}})));
    EXPECT(no(check({{"c.h", c(f + g, "")}, {"d.h", ""}}, {{"c.h", ""}, {"d.h", c(f, g)}})));
    EXPECT(yes(check({{"c.h", c(f, g)}}, {{"d.h", c(f, g)}})));
}

TEST(file_is_included_inside_a_class) {
    const auto a = [](const std::string& members) { return "#pragma once\nstruct A {\n  int a;\n" + members + "};\n"; };
    const std::string f = "int f() { return a; }\n", g = "int g() { return 2; }\n", h = "A(int x) : a(x) {}\n", line = "#include \"m.inc\"\n", next = "#include \"n.inc\"\n";
    // there and back
    EXPECT(yes(check({{"a.h", a(f + g)}}, {{"a.h", a(line + g)}, {"m.inc", f}})));
    EXPECT(yes(check({{"a.h", a(line + g)}, {"m.inc", f}}, {{"a.h", a(f + g)}})));
    EXPECT(yes(check({{"a.h", a(h + g)}}, {{"a.h", a(line + g)}, {"m.inc", h}})));
    EXPECT(no(check({{"a.h", a(f + g)}}, {{"a.h", a(line + g)}, {"m.inc", "int f() { return b; }\n"}})));
    EXPECT(yes(check({{"a.h", a(line)}, {"m.inc", f + g}}, {{"a.h", a(line + next)}, {"m.inc", g}, {"n.inc", f}})));
    // out of the class
    const std::string b = "#pragma once\n" + g;
    EXPECT(no(check({{"a.h", a(line)}, {"m.inc", f + g}}, {{"a.h", a(line)}, {"m.inc", f}, {"b.h", b}})));
    EXPECT(no(check({{"m.inc", f + g}}, {{"m.inc", f}, {"b.h", b}}, false, {{"a.h", a(line)}})));  // the class is in a file that did not change
    EXPECT(yes(check({{"m.inc", f + g}}, {{"m.inc", f}, {"b.h", b}}, false, {{"a.h", line}})));
    EXPECT(no(check({{"a.h", a(line)}, {"m.inc", f + g}}, {{"a.h", a("") + line}, {"m.inc", f}, {"b.h", b}})));
    // into another class
    const auto two = [&](const std::string& inA, const std::string& inB) { return a(inA) + "struct B {\n" + inB + "};\n"; };
    EXPECT(no(check({{"m.inc", f + g}, {"n.inc", "int q;\n"}}, {{"m.inc", f}, {"n.inc", "int q;\n" + g}}, false, {{"a.h", two(line, next)}})));
    EXPECT(yes(check({{"m.inc", f + g}, {"n.inc", "int q;\n"}}, {{"m.inc", f}, {"n.inc", "int q;\n" + g}}, false, {{"a.h", two(line + next, "")}})));
    // both files stand in both classes, or one of them in one
    EXPECT(yes(check({{"m.inc", f + g}, {"n.inc", "int q;\n"}}, {{"m.inc", f}, {"n.inc", "int q;\n" + g}}, false, {{"a.h", two(line + next, line + next)}})));
    EXPECT(no(check({{"m.inc", f + g}, {"n.inc", "int q;\n"}}, {{"m.inc", f}, {"n.inc", "int q;\n" + g}}, false, {{"a.h", two(line + next, line)}})));
    EXPECT(no(check({{"m.inc", f + g}}, {{"m.inc", f}, {"b.h", b}}, false, {{"a.h", two(line, line)}})));
    // public and private
    const auto c = [](const std::string& hidden, const std::string& open) { return "#pragma once\nclass C {\n" + hidden + " public:\n" + open + "};\n"; };
    EXPECT(no(check({{"c.h", c(f + g, "")}}, {{"c.h", c(f, line)}, {"m.inc", g}})));
    EXPECT(yes(check({{"c.h", c(f, g)}}, {{"c.h", c(f, line)}, {"m.inc", g}})));
    EXPECT(no(check({{"c.h", c(line, "")}, {"m.inc", "int q;\n public:\n" + f + g}}, {{"c.h", c(line + g, "")}, {"m.inc", "int q;\n public:\n" + f}})));
    EXPECT(no(check({{"c.h", c(line + g, "")}, {"m.inc", "int q;\n"}, {"z.h", ""}}, {{"c.h", c(line + g, "")}, {"m.inc", "int q;\n public:\n"}, {"z.h", ""}})));
    EXPECT(no(check({{"c.h", c(line, "")}, {"m.inc", f + g}}, {{"c.h", c(line, "")}, {"m.inc", f}, {"b.h", b}}, false, {{"partial clone", ""}})));
}

TEST(include_with_another_name_and_another_if) {
    const auto with = [](const std::string& condition, const std::string& name) { return Files{{"a.cpp", condition + "\n#include \"" + name + "\"\n#endif\nint a;\n"}, {name, "#pragma once\nint n();\n"}}; };
    EXPECT(yes(check(with("#ifdef W", "n.hpp"), with("#ifdef W", "n.h"))));
    EXPECT(no(check(with("#ifdef W", "n.hpp"), with("#ifndef W", "n.h"))));
}

TEST(extern_c_under_the_wrong_if) {
    const auto header = [](const std::string& open, const std::string& close) { return Files{{"a.h", "#pragma once\n" + open + "\nextern \"C\" {\n#endif\nint f();\n" + close + "\n}\n#endif\n"}, {"k.cpp", "int k;\n"}}; };
    const std::string is = "#ifdef __cplusplus", other = "#if defined(__cplusplus) && defined(A)";
    for (const std::string wrong : {"#ifndef __cplusplus", "#if !defined(__cplusplus)", "#ifdef B"}) {
        EXPECT(no(check(header(is, is), header(wrong, wrong))));
        EXPECT(no(check(header(is, is), header(is, wrong))));
    }
    EXPECT(yes(check(header(is, is), header("#if defined(__cplusplus)", is))));
    EXPECT(!no(check(header(other, other), header(other, other))));
}

TEST(scope_ends_under_an_if) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const auto cut = [](const std::string& s) { return "#ifdef X\n" + s + "#endif\n"; };
    for (const std::string open : {"namespace n {\n", "namespace {\n", "struct S {\n"}) {
        const std::string end = open[0] == 's' ? "};\n" : "}\n", more = "#ifndef X\n" + end + "#endif\n";
        const Files old = {{"a.cpp", open + f + end + g}}, now = {{"a.cpp", open + f + cut(end) + g + more}};
        EXPECT(no(check({{"a.cpp", open + f + end}}, {{"a.cpp", open + f + cut(end)}})));
        EXPECT(no(check({{"a.cpp", open + f + cut(end)}}, {{"a.cpp", open + f + end}})));
        EXPECT(yes(check({{"a.cpp", open + f + cut(end)}, {"b.cpp", g}}, {{"b.cpp", open + f + cut(end)}, {"a.cpp", g}})));
        EXPECT(yes(check({{"a.cpp", cut(open + f + end) + g}}, {{"a.cpp", g + cut(open + f + end)}})));
        EXPECT(!yes(check(old, now)));
    }
    const std::string guarded = "#ifndef A_H\n#define A_H\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n" + std::string("int f();\n#ifdef __cplusplus\n}\n#endif\n#endif\n");
    EXPECT(yes(check({{"a.h", guarded}}, {{"a.h", guarded + "\n"}})));
}

TEST(files_that_are_included_in_several_namespaces) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", line = "#include \"a.ipp\"\n", b = "#pragma once\n" + g;
    const Files old = {{"a.ipp", f + g}}, now = {{"a.ipp", f}, {"b.h", b}};
    EXPECT(no(check(old, now, false, {{"x.cpp", "namespace n {\n" + line + "}\nnamespace m {\n" + line + "}\n"}})));
    EXPECT(no(check(old, now, false, {{"x.cpp", "namespace n {\n" + line + "}\n"}})));
    EXPECT(yes(check(old, now, false, {{"x.cpp", line + "namespace n { int x; }\n"}, {"y.cpp", line}})));
    // nobody knows which of the two files x.cpp means
    EXPECT(yes(check({{"p/a.ipp", f + g}}, {{"p/a.ipp", f}, {"b.h", b}}, false, {{"q/a.ipp", ""}, {"x.cpp", "namespace n {\n" + line + "}\n"}, {"y.cpp", line}})));
}

TEST(type_of_a_method_comes_from_a_base) {
    const auto side = [](const std::string& bases, const std::string& get) { return "#pragma once\n#include \"base.h\"\nclass C : " + bases + " {\npublic:\n  State get()" + get + "\n  State s;\n};\n"; };
    const std::string body = " { return s; }", old = "public n::Base, private Other<int>";
    const auto to = [&](const std::string& type) { return check({{"c.h", side(old, body)}}, {{"c.h", side(old, ";")}, {"c.cpp", "#include \"c.h\"\n" + type + " C::get()" + body}}); };
    EXPECT(yes(to("n::Base::State")));
    EXPECT(yes(to("Base::State")));
    EXPECT(yes(to("Other<int>::State")));
    EXPECT(yes(to("C::State")));
    EXPECT(no(to("Bass::State")));
    EXPECT(yes(to("n::State")));  // what n::Base sees
    EXPECT(no(to("Base::Stat")));
    EXPECT(no(to("Base::State*")));
    // two functions with one name and one type inside
    const std::string two = "struct B {\n  template <class U> typename U::X g(U u);\n  template <class U> typename V<U>::X g(U u);\n};\n";
    EXPECT(no(check({{"b.h", two + "template <class U> typename U::X B::g(U u) { return 1; }\n"}}, {{"b.h", two + "template <class U> typename V<U>::X B::g(U u) { return 1; }\n"}})));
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

TEST(rows_of_a_macro_with_a_small_name) {
    // a file that is included several times, each time with another #define of row
    const auto rows = [](std::initializer_list<const char*> all) {
        std::string text;
        for (const char* x : all) text += std::string("row(") + x + ")\n";
        return text;
    };
    const std::string f = "int f() { return 1; }\n", end = "#undef row\n";
    const Files uses = {{"use.c", "#define row(a, b) int a = b;\n#define text(a, b) char a[] = b;\n#include \"list.h\"\n"}}, table = {{"use.c", "#define row(a, b) {#a, b},\n"}};
    const auto split = [&](const Files& around) { return check({{"list.h", rows({"a, 1", "b, 1.e-3", "c, x->y", "d, \"s\""}) + end}}, {{"list.h", rows({"a, 1", "b, 1.e-3"}) + "#include \"more.h\"\n" + end}, {"more.h", rows({"c, x->y", "d, \"s\""})}}, false, around); };
    EXPECT(yes(split(uses)));
    EXPECT(split(uses).moved == 2);
    EXPECT(no(split(table)));  // the order can mean something
    const std::string all = rows({"a, 1", "b, 2", "c, 3"});
    for (const std::string& other : {rows({"b, 2", "a, 1", "c, 3"}), rows({"a, 1", "c, 3"}), rows({"a, 1", "b, 2", "b, 2", "c, 3"}), rows({"a, 1", "b, 3", "c, 3"})})
        for (const Files& around : {Files(), table}) EXPECT(no(check({{"list.h", all}}, {{"list.h", other}}, false, around)));
    // another macro between them
    const std::string text = "text(x, \"s\")\n", mixed = rows({"a, 1", "b, 2"}) + text + rows({"c, 3", "d, 4"});
    EXPECT(yes(check({{"list.h", mixed}}, {{"list.h", rows({"a, 1", "b, 2"}) + text}, {"more.h", rows({"c, 3", "d, 4"})}}, false, uses)));
    // two that belong to a function
    const std::string two = "needs(a)\nneeds(b)\n";
    EXPECT(no(check({{"a.c", two + f + "int g() { return 2; }\n"}}, {{"a.c", two + "int g() { return 2; }\n"}, {"b.c", f}})));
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

TEST(the_search_for_parts_ends) {
    std::string body;
    for (int i = 0; i < 30; ++i) body += "  add(" + std::to_string(i % 7) + ", x" + std::to_string(i) + ");\n";
    std::string other;
    for (int i = 0; i < 40; ++i) other += "  if (y" + std::to_string(i) + ") stop(" + std::to_string(i) + ");\n";
    const std::string f = "void f() {\n" + other + body + "}\n", g = "void g() {\n" + body + "  done();\n}\n", rest = "void f() {\n" + other + "  g();\n}\n";
    const std::vector<rsmo::SourceFile> before = {rsmo::readSource("a.cpp", f)}, after = {rsmo::readSource("a.cpp", g + rest)};
    rsmo::Repository repository;
    const Report found = rsmo::compare(before, after, repository);
    EXPECT(no(found));
    EXPECT(mentions(found.differences, "function g is new, its body is lines"));
    EXPECT(found.notes.empty());
    repository.patience = 0;
    const Report stopped = rsmo::compare(before, after, repository);
    EXPECT(no(stopped));
    EXPECT(mentions(stopped.notes, "the tool did not look for all new ones inside of old ones"));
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

TEST(a_change_behind_a_character_that_stops_the_reader) {
    const auto twice = [](const std::string& before, const std::string& after) { return check({{"a.cpp", before}}, {{"a.cpp", after}}).verdict; };
    EXPECT(twice("int a = @ 1;\nint f() { return 1; }", "int a = @ 1;\nint f() { return 2; }") == Verdict::CannotTell);
    EXPECT(twice(std::string("int a;\0int b;", 13), std::string("int a;\0int c;", 13)) == Verdict::CannotTell);
    EXPECT(twice("int a = @ 1;", "int a = @ 1;") == Verdict::Yes);  // only its mode changed
}

TEST(an_unreadable_file_that_only_has_another_name) {
    const std::string broken = "int f() { return (1; }\nint g() { return 2; }\n";
    const Report r = check({{"old/a.c", "#include \"b.h\"\n" + broken}, {"b.c", "int h() { return 1; }\nint k;"}}, {{"new/a.c", "#include \"b.h\"\n// comment\n" + broken}, {"b.c", "int k;"}, {"c.c", "int h() { return 1; }"}});
    EXPECT(yes(r));
    EXPECT(r.unreadable.empty());
    EXPECT(mentions(r.adjusted, "old/a.c is now new/a.c. It could not be read, but only comments and spaces in it can differ"));
    EXPECT(check({{"old/a.c", broken}}, {{"new/a.c", broken + "int i;"}}).verdict == Verdict::CannotTell);
    EXPECT(check({{"old/a.c", broken}}, {{"new/a.c", broken}, {"new/b.c", broken}}).verdict == Verdict::CannotTell);
    EXPECT(check({{"old/a.c", "int a = @ 1; int b;"}}, {{"new/a.c", "int a = @ 1; int c;"}}).verdict == Verdict::CannotTell);
    EXPECT(yes(check({{"old/a.c", "int a = @ 1; int b;"}}, {{"new/a.c", "int a = @ 1; int b;"}})));
}

TEST(a_no_that_needs_no_unreadable_file) {
    const std::string broken = "int z() { return (1; }\n", f = "int f(int a) { return a + 1; }\n", g = "int g(int a) { return a + 2; }\n";
    const auto with = [&](const std::string& oldA, const std::string& newA, const std::string& oldZ, const std::string& newZ) { return check({{"a.c", oldA}, {"z.c", oldZ}}, {{"a.c", newA}, {"z.c", newZ}}); };
    // f changed in a file that can be read, and the other file has neither form of it
    const Report r = with(f + g, g + "int f(int a) { return a + 3; }", broken, broken + "int y;");
    EXPECT(no(r));
    EXPECT(r.unreadable.size() == 2);
    EXPECT(r.differences.size() == 1);
    // f is gone and nobody has it
    EXPECT(no(with(f + g, g, broken, broken + "int y;")));
    EXPECT(no(with(g, f + g, broken, broken + "int y;")));
    EXPECT(no(with("enum E { a, b };", "enum E { b, a };", broken, broken + "int y;")));
    // it went to the unreadable file, or came from there
    const Report to = with(f + g, g, broken, broken + f);
    EXPECT(to.verdict == Verdict::CannotTell);
    EXPECT(to.differences.empty());
    EXPECT(to.unread == 1);
    const Report from = with(g, "static " + f + g, broken + f, broken);
    EXPECT(from.verdict == Verdict::CannotTell);
    EXPECT(with(g, f + g, broken + f, broken).unread == 1);
    // the same body, so it may be the one that is missing
    EXPECT(with("static " + f, "", broken, broken + f).verdict == Verdict::CannotTell);
    // a file that was readable before
    const Report half = check({{"a.c", f + g}}, {{"a.c", f + g + broken}});
    EXPECT(half.verdict == Verdict::CannotTell);
    EXPECT(half.differences.empty());
    EXPECT(half.unread == 2);
    // pieces with rules of their own are no proof: the function may be in the other file
    EXPECT(with("int f(int a);", "", broken, broken + "int y;").verdict == Verdict::CannotTell);
    EXPECT(with("#include <new.h>\n" + g, g, broken, broken + "int y;").verdict == Verdict::CannotTell);
    // the default may stand in a declaration there, with braces or without
    const std::string body = " { return a.x + 4; }\n", spoiled = "int z() { return (1; }\n";
    EXPECT(check({{"a.cpp", "int f(S a = 1)" + body}, {"z.cpp", spoiled}}, {{"a.cpp", "int f(S a)" + body}, {"z.cpp", spoiled + "int f(S a = 1);"}}).verdict == Verdict::CannotTell);
    EXPECT(check({{"a.cpp", "int f(S a = {})" + body}, {"z.cpp", spoiled}}, {{"a.cpp", "int k;"}, {"z.cpp", spoiled + "int f(S a = {});\nint f(S a)" + body}}).verdict == Verdict::CannotTell);
    EXPECT(check({{"a.cpp", "A::A() : x{1} { go(1); }"}, {"z.cpp", spoiled}}, {{"a.cpp", "A::A() : x{2} { go(1); }"}, {"z.cpp", spoiled + "int y;"}}).verdict == Verdict::No);
    // nobody knows what stands behind the character
    EXPECT(with(f + g, g, "int a = @ 1;", "int a = @ 1; int b;").verdict == Verdict::CannotTell);
    // these may differ in moved code
    EXPECT(with("const char *id() { return \"$Id: a.c,v 1.1 2020/01/01 me Exp $\"; }", "", broken, broken + "const char *id() { return \"$Id: z.c,v 1.1 2021/01/01 me Exp $\"; }").verdict == Verdict::CannotTell);
    EXPECT(with("int t[] = {\n1 };\nint v() {\n#include \"a/v.def\"\n}", "int t[] = {\n1 };", broken, broken + "int v() {\n#include \"b/v.def\"\n}").verdict == Verdict::CannotTell);
}

TEST(a_line_that_only_looks_like_a_declaration) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const auto copied = [&](const std::string& line) { return yes(check({{"a.cpp", line + f + g}}, {{"a.cpp", line + g}, {"b.cpp", f + line}})); };
    const auto lost = [&](const std::string& line) { return yes(check({{"a.cpp", line + f}, {"b.cpp", line + g}}, {{"a.cpp", line + f + g}})); };
    // a macro, or an object that is made from another one
    for (const char* line : {"REGISTER(foo, bar);\n", "REGISTER(foo);\n", "register_it(foo, bar);\n", "TEST_P(A, ::b::c(d()));\n", "Registrar r(foo);\n", "static Registrar r(n::foo, bar);\n"}) {
        EXPECT(!copied(line));
        EXPECT(!lost(line));
    }
    for (const char* line : {"int h(int);\n", "int h();\n", "void h(void);\n", "extern int h(size_t);\n", "int h(size_t n);\n", "int h(const S&);\n"}) {
        EXPECT(copied(line));
        EXPECT(lost(line));
    }
    // at the top of a new file it is like one without a semicolon
    const Report top = check({{"a.cpp", "CHANNEL(x);\n" + f + g}}, {{"a.cpp", "CHANNEL(x);\n" + g}, {"b.cpp", "CHANNEL(x);\n" + f}});
    EXPECT(yes(top));
    EXPECT(mentions(top.notes, "macro line CHANNEL(x) is copied to the top of a new file"));
    // the function itself says what the line is, also in old C
    EXPECT(yes(check({{"a.c", "h(a) { return a; }\n" + f}, {"b.c", g}}, {{"a.c", "h(a) { return a; }\n"}, {"b.c", "h(a);\n" + f + g}})));
    EXPECT(yes(check({{"a.cpp", "int h(S) { return 1; }\n" + f}, {"b.cpp", g}}, {{"a.cpp", "int h(S) { return 1; }\n"}, {"b.cpp", "int h(S);\n" + f + g}})));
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

TEST(a_module_that_other_files_import) {
    const Files before = {{"a.mm", "@import Old;\nint f() { return 1; }\nint g() { return 2; }"}};
    auto after = [&](const std::string& import) { return check(before, {{"a.mm", "@import Old;\nint g() { return 2; }"}, {"b.mm", import + "\nint f() { return 1; }"}}); };
    const Report r = after("@import Known;");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "'@import Known;' was in none of the old files"));
    EXPECT(yes(after("@import Known.Part;")));
    EXPECT(yes(after("@import Old;")));
    EXPECT(no(after("@import New;")));
    EXPECT(no(after("@import Known.New;")));
    EXPECT(no(after("@import Known")));  // the function would belong to it
    EXPECT(no(check({{"a.mm", "int f();"}}, {{"a.mm", "@import Known;\nint f();"}})));  // nothing moved
    // the file that gave its code away needs the module no more
    EXPECT(yes(check(before, {{"a.mm", "int g() { return 2; }"}, {"b.mm", "@import Old;\nint f() { return 1; }"}})));
    EXPECT(no(check({{"a.mm", "@import Old;\nint f() { return 1; }"}}, {{"a.mm", "int f() { return 1; }"}})));
    // a module is read once, however often a file asks for it
    EXPECT(yes(check({{"a.mm", "@import Old;\n@import Old;\nint f();"}}, {{"a.mm", "@import Old;\nint f();"}})));
}

// b.cpp may include its own b.h without a word, but only when there is one
TEST(an_include_with_the_name_of_its_file) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    for (const std::string line : {"#include <zzz/b.h>\n", "#include <b.h>\n", "#include \"b.hpp\"\n"}) {
        const Report r = check({{"a.cpp", f + g}}, {{"a.cpp", g}, {"b.cpp", line + f}});
        EXPECT(no(r));
        EXPECT(mentions(r.differences, "was in none of the old files"));
    }
    const Report r = check({{"a.cpp", f + g}}, {{"a.cpp", g}, {"b.cpp", "#include \"b.h\"\n" + f}}, false, {{"inc/b.h", "#pragma once\nint f();\n"}});
    EXPECT(yes(r));
    EXPECT(r.notes.empty());
    // Unreal Engine writes x.generated.h from x.h
    const std::string c = "#pragma once\nclass C { GENERATED_BODY() };\n", d = "class D { GENERATED_BODY() };\n";
    EXPECT(yes(check({{"a.h", c + d}}, {{"a.h", c}, {"b.h", "#pragma once\n#include \"b.generated.h\"\n" + d}})));
    EXPECT(no(check({{"a.h", c + d}}, {{"a.h", c}, {"b.h", "#pragma once\n#include \"q.generated.h\"\n" + d}})));
}

TEST(an_include_for_a_file_that_lost_its_header) {
    const char* const old = "#pragma once\nint f();\nint g();";
    const Files after = {{"a.h", "#pragma once\nint g();"}, {"b.h", "#pragma once\nint f();"}, {"c.cpp", "#include \"a.h\"\n#include \"present.h\"\nint h() { return 1; }"}};
    EXPECT(yes(check({{"a.h", old}, {"c.cpp", "#include \"a.h\"\nint h() { return 1; }"}}, after)));
    EXPECT(no(check({{"a.h", old}, {"c.cpp", "#include \"other.h\"\nint h() { return 1; }"}}, {{"a.h", "#pragma once\nint g();"}, {"b.h", "#pragma once\nint f();"}, {"c.cpp", "#include \"other.h\"\n#include \"nowhere.h\"\nint h() { return 1; }"}})));
}

TEST(an_include_path_that_only_looks_moved) {
    auto change = [](const std::string& from, const std::string& to) { return check({{"a.cpp", "#include \"" + from + "\"\nint f();"}}, {{"a.cpp", "#include \"" + to + "\"\nint f();"}}); };
    EXPECT(no(change("one/twin.h", "two/twin.h")));  // both exist, so this is another header
    EXPECT(yes(change("gone/twin.h", "two/twin.h")));
    EXPECT(no(change("gone/string.h", "string.h")));
}

TEST(an_include_that_names_the_module) {
    EXPECT(yes(check({{"src/core/a.h", "#pragma once\nstruct A { int x; };\nstruct B { int y; };"}},
                     {{"src/core/a.h", "#pragma once\n#include <Core/b.h>\nstruct A { int x; };"}, {"src/core/b.h", "#pragma once\nstruct B { int y; };"}})));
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

// Each header includes the two before it, and the first one leaves a push open. That is one push for each way that leads to it.
TEST(a_push_that_many_headers_hand_on) {
    const std::string s = "struct S { char a; int b; };\n", t = "struct T { char c; int d; };\n";
    Files headers = {{"h0.h", "#ifdef _MSC_VER\n#pragma pack(push, 8)\n#endif\n"}, {"h1.h", "#include \"h0.h\"\n"}};
    for (int i = 2; i < 45; ++i) headers["h" + std::to_string(i) + ".h"] = "#include \"h" + std::to_string(i - 1) + ".h\"\n#include \"h" + std::to_string(i - 2) + ".h\"\n";
    const std::string all = "#include \"h44.h\"\n";
    EXPECT(yes(check({{"a.h", all + s + t}}, {{"a.h", all + s}, {"b.h", all + t}}, false, headers)));
    // only one way leads to the push here
    const Files one = {{"on.h", "#pragma pack(push, 1)\n"}};
    EXPECT(no(check({{"a.h", "#include \"on.h\"\n" + s + t}}, {{"a.h", "#include \"on.h\"\n" + s}, {"b.h", t}}, false, one)));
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

// ---- reports that save reading

TEST(only_a_prefix_in_front_of_names) {
    const Files before = {{"a.cpp", "using namespace n;\nint f(Item x) { return size(x) + std::min(x.a, 3); }\nint g() { return 1; }"}};
    auto after = [&](const std::string& f) { return check(before, {{"a.cpp", "using namespace n;\nint g() { return 1; }"}, {"b.cpp", f}}); };
    const Report r = after("int f(n::Item x) { return n::size(x) + std::min(x.a, 3); }");
    EXPECT(no(r));
    EXPECT(r.prefixOnly == 1);
    EXPECT(r.differences.size() == 1);
    EXPECT(mentions(r.differences, "function f moved, only 'n::' was added in front of names, and the code without it stands where that namespace is open"));
    EXPECT(mentions(after("int f(m::Item x) { return size(x) + std::min(x.a, 3); }").differences, "only 'm::' was added in front of names"));
    EXPECT(!mentions(after("int f(m::Item x) { return size(x) + std::min(x.a, 3); }").differences, "namespace is open"));
    EXPECT(mentions(after("int f(n::Item x) { return size(x) + min(x.a, 3); }").differences, "only 'n::' was added and 'std::' was removed in front of names"));
    EXPECT(after("int f(n::Item x) { return n::size(x) + std::min(x.a, 4); }").prefixOnly == 0);
    EXPECT(after("int f(Item x) { return size(x) + n::min(x.a, 3); }").prefixOnly == 0);  // another prefix is another function
    EXPECT(after("int f(n::Item y) { return size(y) + std::min(y.a, 3); }").prefixOnly == 0);
}

TEST(a_prefix_and_a_new_declaration) {
    const Report r = check({{"a.cpp", "static int f(Item x) { return x.a; }\nint g() { return 1; }"}},
                           {{"a.cpp", "int g() { return 1; }"}, {"b.h", "#pragma once\nint f(n::Item x);"}, {"b.cpp", "#include \"b.h\"\nint f(n::Item x) { return x.a; }"}});
    EXPECT(no(r));
    EXPECT(r.differences.size() == 1);
    EXPECT(mentions(r.adjusted, "declaration f added, it belongs to a function listed above"));
}

TEST(an_include_nobody_can_look_up) {
    const Files before = {{"a.cpp", "int f() { return 1; }\nint g() { return 2; }"}};
    auto after = [&](const std::string& include) { return check(before, {{"a.cpp", "int g() { return 2; }"}, {"b.cpp", include + "\nint f() { return 1; }"}}); };
    const Report r = after("#include <outside/unknown.h>");
    EXPECT(no(r));
    EXPECT(r.notLookedUp == 1);
    EXPECT(mentions(r.differences, "a partial clone cannot tell whether unchanged files use it"));
    EXPECT(after("#include <outside/new.h>").notLookedUp == 0);
}

// ---- false alarms of the third count

TEST(a_macro_line_every_file_starts_with) {
    const Files before = {{"a.cpp", "#include \"a.h\"\nTRACE_MODULE(index)\nint g() { return 2; }\nint f() { return 1; }"}};
    const std::string rest = "#include \"a.h\"\nTRACE_MODULE(index)\nint g() { return 2; }";
    const Report r = check(before, {{"a.cpp", rest}, {"b.cpp", "#include \"a.h\"\nTRACE_MODULE(index)\nint f() { return 1; }"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "macro line TRACE_MODULE(index) is copied to the top of a new file"));
    EXPECT(no(check(before, {{"a.cpp", rest}, {"b.cpp", "int f() { return 1; }\nTRACE_MODULE(index)"}})));        // after the code it can be a second registration
    EXPECT(no(check(before, {{"a.cpp", rest}, {"b.cpp", "TRACE_MODULE(other)\nint f() { return 1; }"}})));
    EXPECT(no(check(before, {{"a.cpp", before.at("a.cpp")}, {"b.cpp", "TRACE_MODULE(index)\n"}})));  // no code came here
}

TEST(a_new_header_with_the_usual_frame) {
    const std::string top = "#pragma sync_skip\nQT_BEGIN_NAMESPACE\n", end = "\nQT_END_NAMESPACE\n";
    const Files before = {{"a.h", "#pragma once\n" + top + "struct A { int x; };\nstruct B { int y; };" + end}};
    EXPECT(yes(check(before, {{"a.h", "#pragma once\n#include \"b.h\"\n" + top + "struct A { int x; };" + end}, {"b.h", "#pragma once\n" + top + "struct B { int y; };" + end}})));
    EXPECT(no(check(before, {{"a.h", "#pragma once\n#include \"b.h\"\n" + top + "struct A { int x; };" + end}, {"b.h", "#pragma once\n#pragma pack(1)\n" + top + "struct B { int y; };" + end}})));
}

TEST(an_extern_line_for_a_variable_with_arguments) {
    const Files before = {{"a.cpp", "static cl::opt<bool> flag(\"flag\", cl::init(true));\nint g() { return flag; }"}};
    auto after = [&](const std::string& line) { return check(before, {{"a.cpp", "#include \"b.h\"\nint g() { return flag; }"}, {"b.h", "#pragma once\n" + line}, {"b.cpp", "#include \"b.h\"\ncl::opt<bool> flag(\"flag\", cl::init(true));"}}); };
    EXPECT(yes(after("extern cl::opt<bool> flag;")));
    EXPECT(no(after("extern cl::opt<int> flag;")));
    EXPECT(no(after("extern cl::opt<bool> flags;")));
}

TEST(an_include_that_a_tool_generates) {
    const Files before = {{"one/a.cpp", "#include \"one/ops.h.inc\"\nint f() { return 1; }\nvoid g() {\n#include \"one/list.inc\"\n}"}};
    auto after = [&](const std::string& top, const std::string& inner) { return check(before, {{"two/a.cpp", "#include \"" + top + "\"\nint f() { return 1; }\nvoid g() {\n#include \"" + inner + "\"\n}"}}); };
    const Report r = after("two/ops.h.inc", "two/list.inc");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "'#include \"two/ops.h.inc\"' was '#include \"one/ops.h.inc\"'"));
    EXPECT(no(after("two/other.h.inc", "two/list.inc")));
    EXPECT(no(after("two/ops.h.inc", "two/lists.inc")));
    EXPECT(no(check({{"a.cpp", "#include \"one/ops.h.inc\"\nint f();"}}, {{"a.cpp", "#include \"two/ops.h.inc\"\nint f();"}})));  // the file stayed where it was
    EXPECT(no(check({{"one/a.cpp", "#include \"lib/one/x.h\"\nint f();"}}, {{"two/a.cpp", "#include \"lib/two/x.h\"\nint f();"}})));  // not a generated name
}

// ---- false alarms of the fourth count

TEST(an_old_header_that_says_where_the_code_went) {
    const Files before = {{"x.h", "#pragma once\nint f();\n#define A 1"}};
    auto after = [&](const std::string& old) { return check(before, {{"x.h", "#pragma once\n" + old}, {"new/x.h", "#pragma once\nint f();\n#define A 1"}}); };
    const Report r = after("#ifndef QUIET\n#warning \"moved to new/x.h\"\n#endif\n#include \"new/x.h\"");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "With -Werror it stops the build"));
    EXPECT(yes(after("#pragma message(\"moved\")\n#include \"new/x.h\"")));
    // a macro that says it by its name
    EXPECT(yes(after("LIB_DEPRECATED_HEADER(\"moved to new/x.h\")\n#include \"new/x.h\"")));
    EXPECT(yes(after("#include \"new/x.h\"\nLIB_DEPRECATED_HEADER(\"moved to new/x.h\");")));
    EXPECT(no(after("LIB_HEADER(\"moved to new/x.h\")\n#include \"new/x.h\"")));
    EXPECT(no(after("LIB_DEPRECATED_HEADER(f)\n#include \"new/x.h\"")));
    EXPECT(no(after("LIB_DEPRECATED_HEADER(\"moved\")")));
    EXPECT(no(after("#warning \"moved\"")));                                    // nobody finds the code any more
    EXPECT(no(after("#error \"moved\"\n#include \"new/x.h\"")));
    EXPECT(no(after("#warning \"moved\"\n#include \"new/x.h\"\nint g();")));
    EXPECT(no(check({{"x.h", "#pragma once\nint f();"}}, {{"x.h", "#pragma once\n#warning \"old\"\nint f();"}})));
}

TEST(a_dollar_sign_is_no_version_id) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    for (const std::string text : {"$5", "a$|b$", "$HOME/x", "$x: y$", "cost: $ 5 $"}) {
        const std::string line = "static const char price[] = \"" + text + "\";\n";
        EXPECT(no(check({{"a.cpp", line + f + g}}, {{"a.cpp", line + g}, {"b.cpp", line + f}})));
        EXPECT(no(check({{"a.cpp", line + g}, {"b.cpp", line + f}}, {{"a.cpp", line + f + g}})));
    }
    for (const std::string text : {"$Id$", "$SomeOS$", "$Id: a.cpp,v 1.5 2020/01/01 12:00:00 me Exp $"}) {
        const std::string line = "static const char id[] = \"" + text + "\";\n";
        EXPECT(yes(check({{"a.cpp", line + f + g}}, {{"a.cpp", line + g}, {"b.cpp", line + f}})));
    }
}

TEST(version_control_ids) {
    auto id = [](const std::string& rest) { return "__RCSID(\"$SomeOS" + rest + "$\");\n"; };
    const Files before = {{"a.c", id(": a.c,v 1.5 2020/01/01 12:00:00 me Exp ") + "int g() { return 2; }\nint f() { return 1; }"}};
    const std::string next = id(": a.c,v 1.6 2020/01/02 12:00:00 me Exp ") + "int g() { return 2; }";
    const Report r = check(before, {{"a.c", next}, {"b.c", id(": b.c,v 1.1 2020/01/02 12:00:00 me Exp ") + "int f() { return 1; }"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "variable __RCSID has another version control id"));
    EXPECT(mentions(r.adjusted, "it is the version control id of the file"));
    EXPECT(yes(check(before, {{"a.c", next}, {"b.c", id("") + "int f() { return 1; }"}})));
    EXPECT(yes(check(before, {{"b.c", id(": b.c,v 1.1 2020/01/02 12:00:00 me Exp ") + "int g() { return 2; }\nint f() { return 1; }"}})));
    EXPECT(no(check(before, {{"a.c", next + "\nint f() { return 1; }\n" + id(": a.c,v 1.1 x ")}})));  // a second one
    const auto text = [](const std::string& s) { return Files{{"a.c", "const char t[] = \"" + s + "\";"}}; };
    EXPECT(yes(check(text("v $Revision: 1.5 $"), text("v $Revision: 1.6 $"))));
    EXPECT(no(check(text("v $Revision: 1.5 $"), text("w $Revision: 1.6 $"))));
    EXPECT(no(check(text("$Revision: 1.5 $"), text("$Date: 1.5 $"))));
    EXPECT(no(check(text("$cost: 5 $"), text("$cost: 6 $"))));
    EXPECT(no(check(text("$a $b: 5"), text("$a $b: 6"))));
}

TEST(an_include_written_for_a_bigger_repository) {
    const Files before = {{"lib/a.cc", "#include \"big/tree/lib/a.h\"\nint f() { return 1; }\nint g() { return 2; }"}, {"lib/b.h", "#pragma once\nint z();"}};
    auto after = [&](const std::string& name) {
        return check(before, {{"lib/a.cc", "#include \"big/tree/lib/a.h\"\n#include \"" + name + "\"\nint g() { return 2; }"}, {"lib/b.h", "#pragma once\nint z();\ninline int f() { return 1; }"}});
    };
    EXPECT(yes(after("big/tree/lib/b.h")));
    EXPECT(no(after("big/tree/other/b.h")));
    EXPECT(no(after("big/tree/xlib/b.h")));
    EXPECT(rsmo::canMean("../lib/b.h", "src/lib/b.h"));
    EXPECT(!rsmo::canMean("one/b.h", "b.h"));
}

TEST(a_main_for_each_program) {
    const std::string main = "int main(int c, char** v) { return run(c, v); }";
    const Files before = {{"a_test.cpp", "void f() { g(1); }\nvoid h() { g(2); }\n" + main}};
    auto after = [&](const std::string& other) { return check(before, {{"a_test.cpp", "void h() { g(2); }\n" + main}, {"b_test.cpp", "void f() { g(1); }\n" + other}}); };
    EXPECT(yes(after(main)));
    EXPECT(mentions(after(main).notes, "a program of its own"));
    EXPECT(no(after("int main(int c, char** v) { return run(v, c); }")));
    EXPECT(no(after(main + "\nvoid h() { g(2); }")));
}

TEST(a_header_written_from_a_proto_file) {
    auto change = [](const std::string& from, const std::string& to) { return check({{"a.cpp", "#include \"" + from + "\"\nint f();"}}, {{"a.cpp", "#include \"" + to + "\"\nint f();"}}); };
    EXPECT(yes(change("one/x.pb.h", "proto/new/x.pb.h")));
    EXPECT(yes(change("one/x.grpc.pb.h", "proto/new/x.grpc.pb.h")));
    EXPECT(yes(change("one/y.mojom-blink.h", "proto/new/y.mojom-blink.h")));
    EXPECT(no(change("one/x.pb.h", "proto/other/x.pb.h")));   // no such x.proto
    EXPECT(no(change("one/y.pb.h", "proto/new/x.pb.h")));
    EXPECT(no(change("one/x.h", "proto/new/x.h")));
    // new in a file that received code
    const Files before = {{"a.cpp", "int f() { return 1; }\nint g() { return 2; }"}};
    auto after = [&](const std::string& name) { return check(before, {{"a.cpp", "int g() { return 2; }"}, {"b.cpp", "#include \"" + name + "\"\nint f() { return 1; }"}}); };
    const Report r = after("proto/new/x.pb.h");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "what it brings is not checked"));
    EXPECT(no(after("proto/new/z.pb.h")));
}

TEST(code_that_left_its_condition) {
    const std::string rest = "int g() { return 2; }\n";
    const Files before = {{"a.c", rest + "#ifdef CONFIG_X\nint f() { return 1; }\n#endif"}};
    const Report r = check(before, {{"a.c", rest}, {"x.c", "int f() { return 1; }"}});
    EXPECT(no(r));
    EXPECT(r.leftConditions.size() == 1);
    EXPECT(r.leftConditions[0].condition == "#ifdef CONFIG_X");
    EXPECT(r.leftConditions[0].file == "x.c");
    EXPECT(r.leftConditions[0].included.empty());
    const Report header = check(before, {{"a.c", rest + "#ifdef CONFIG_X\n#include \"x.h\"\n#endif"}, {"x.h", "#pragma once\nint f() { return 1; }"}});
    EXPECT(no(header));
    EXPECT(header.leftConditions.at(0).included.size() == 1);
    EXPECT(check(before, {{"a.c", rest + "int f() { return 1; }"}}).leftConditions.empty());                                       // same file
    EXPECT(check(before, {{"a.c", rest}, {"x.c", "#ifdef CONFIG_Y\nint f() { return 1; }\n#endif"}}).leftConditions.empty());  // another condition
    const Report inner = check({{"a.c", rest + "#if A\n#if B\nint f() { return 1; }\n#endif\n#endif"}}, {{"a.c", rest}, {"x.c", "#if A\nint f() { return 1; }\n#endif"}});
    EXPECT(inner.leftConditions.at(0).condition == "#if B");
}

// ---- names of parameters that only a declaration has

TEST(a_parameter_name_in_a_declaration) {
    auto change = [](const std::string& was, const std::string& now) { return check({{"a.h", "#pragma once\nint g();\n" + was}, {"b.h", "#pragma once\nint h();"}}, {{"a.h", "#pragma once\nint g();"}, {"b.h", "#pragma once\nint h();\n" + now}}); };
    const Report r = change("int f(const T& size, int);", "int f(const T&, int);");
    EXPECT(no(r));
    EXPECT(r.namesOnly == 1);
    EXPECT(mentions(r.differences, "declaration f moved, only a parameter name differs"));
    EXPECT(change("void f(char a[4], int (*done)(int));", "void f(char b[4], int (*ready)(int));").namesOnly == 1);
    EXPECT(change("int f(int w, int h);", "int f(int h, int w);").namesOnly == 0);  // the names changed places
    EXPECT(change("int f(const A);", "int f(const B);").namesOnly == 0);             // these are types
    EXPECT(change("int f(struct a);", "int f(struct b);").namesOnly == 0);
    EXPECT(change("int f(n::a);", "int f(n::b);").namesOnly == 0);
    EXPECT(change("int f(unsigned int);", "int f(unsigned);").namesOnly == 0);
    EXPECT(change("int f(int a);", "int f(int a, int b);").namesOnly == 0);
    EXPECT(change("int f(int a);", "long f(int);").namesOnly == 0);
    EXPECT(change("int f(int a = 1);", "int f(int b = 2);").namesOnly == 0);
    EXPECT(change("int f(int a) { return 1; }", "int f(int b) { return 1; }").namesOnly == 0);  // a body can use it
}

// ---- false alarms of the fifth count

TEST(a_new_declaration_with_other_names) {
    const std::string body = "int f(T* sa, int n) { return sa->x; }", rest = "#pragma once\nint n();";
    auto after = [&](const std::string& line, const std::string& now) {
        return check({{"a.h", "#pragma once\nint f(T* sa, int n);\nint g();"}, {"a.c", body + "\nint g() { return 2; }"}, {"n.h", rest}}, {{"a.h", "#pragma once\nint g();"}, {"a.c", "int g() { return 2; }"}, {"n.h", rest + "\n" + line}, {"u.c", now}});
    };
    const Report r = after("int f(T*, int);", body);
    EXPECT(yes(r));
    EXPECT(r.namesOnly == 0);
    EXPECT(mentions(r.adjusted, "declaration f added, with other parameter names than the function"));
    EXPECT(after("int f(T* sb, int);", body).namesOnly == 1);  // no is the answer, another name may be a slip
    EXPECT(no(after("int f(T* sb, int);", body)));
    EXPECT(no(after("int f(T* n, int sa);", body)));     // the names changed places
    EXPECT(no(after("int f(U*, int);", body)));
    EXPECT(no(after("int f(T*, int = 3);", body)));      // a new default
    EXPECT(no(after("int f(T*, int);", "int f(T* sa, int n) { return sa->y; }")));
    EXPECT(yes(check({{"a.c", "static int f(int b);\nint g() { return f(1); }\nstatic int f(int a) { return a; }"}}, {{"a.c", "static int f(int a) { return a; }\nint g() { return f(1); }"}})));
}

TEST(a_declaration_under_an_if_of_its_header) {
    const std::string body = "void f(int a) { go(a); }";
    const Files before = {{"a.h", "#pragma once\n#ifndef ASM\nvoid f(int a);\nvoid g();\n#endif"}, {"a.c", body + "\nvoid g() { go(2); }"}, {"b.c", "int b;"}};
    const std::string header = "#pragma once\n#ifndef ASM\nvoid g();\n#endif";
    EXPECT(yes(check(before, {{"a.h", header}, {"a.c", "void g() { go(2); }"}, {"b.c", "int b;\nstatic " + body}})));
    EXPECT(no(check(before, {{"a.h", header}, {"a.c", "void g() { go(2); }"}, {"b.c", "int b;\n#ifdef B\nstatic " + body + "\n#endif"}})));
}

TEST(macros_that_frame_a_file) {
    const std::string top = "#pragma once\nNS_ASSUME_NONNULL_BEGIN\n", end = "\nNS_ASSUME_NONNULL_END\n";
    const Report r = check({{"a.h", top + "int f(void);\nint g(void);" + end}}, {{"a.h", top + "int g(void);" + end}, {"b.h", top + "int f(void);" + end}});
    EXPECT(yes(r));
    EXPECT(no(check({{"a.h", "#pragma once\nMY_PACKED\nstruct A { int x; };\nstruct B { int y; };"}}, {{"a.h", "#pragma once\nMY_PACKED\nstruct B { int y; };\nstruct A { int x; };"}})));
}

TEST(the_same_question_twice) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const auto moved = [&](const std::string& inner, const std::string& end = "#endif\n") { return check({{"a.c", "#ifdef A\n" + g + inner + f + end + "#endif\n"}, {"b.c", "int b;\n"}}, {{"a.c", "#ifdef A\n" + g + "#endif\n"}, {"b.c", "int b;\n#ifdef A\n" + f + "#endif\n"}}); };
    EXPECT(yes(moved("#ifdef A\n")));
    EXPECT(yes(moved("#if defined(A)\n")));
    EXPECT(yes(check({{"a.c", "#include <stdio.h>\n#ifdef A\n#ifdef A\n" + f + "#endif\n" + g + "#endif\n"}}, {{"a.c", "#include <stdio.h>\n#ifdef A\n" + f + g + "#endif\n"}})));
    EXPECT(yes(check({{"a.c", "#include <stdio.h>\n#ifdef A\n" + f + "#else\n#error \"no A\"\n#endif\n" + g}}, {{"a.c", "#include <stdio.h>\n" + f + g + "#ifdef A\n#else\n#error \"no A\"\n#endif\n"}})));
    EXPECT(no(moved("#ifdef B\n")));
    EXPECT(no(moved("#undef A\n#ifdef A\n")));
    EXPECT(no(moved("#ifdef A\nint x;\n#else\n")));
}

TEST(the_directory_of_headers_that_are_not_there) {
    const std::string f = "int f() { return 1; }\n";
    const auto files = [&](const std::string& dir, const std::string& path, const std::string& seen, const std::string& other) {
        return Files{{path + "irq.h", "#pragma once\nint irq();\n"}, {path + "all.h", "#pragma once\n#include <" + dir + seen + ">\n#ifdef B\n#include <" + dir + other + ">\n#endif\n" + f}};
    };
    const Files before = files("asm/arch/", "include/asm/arch/", "irq.h", "boards/b.h");
    const Report r = check(before, files("mach/", "arch/include/mach/", "irq.h", "boards/b.h"));
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "'#include <mach/boards/b.h>' was '#include <asm/arch/boards/b.h>'. Neither is in the repository, but the directory changed as in other #include lines"));
    EXPECT(no(check(before, files("mach/", "arch/include/mach/", "irq.h", "boards/c.h"))));
    // no other line shows it
    const std::string old = "#pragma once\n#include <asm/arch/b.h>\n" + f;
    EXPECT(no(check({{"include/asm/arch/all.h", old}}, {{"arch/include/mach/all.h", "#pragma once\n#include <mach/b.h>\n" + f}})));
    // the old one was there
    Files had = before;
    had["include/asm/arch/boards/b.h"] = "#pragma once\nint b();\n";
    EXPECT(no(check(had, files("mach/", "arch/include/mach/", "irq.h", "boards/b.h"))));
}

TEST(a_macro_line_that_is_whole_by_its_definition) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", h = "int h() { return 3; }\n", line = "MAKE_FREE(T)\n";
    const auto where = [&](const std::string& define) { return check({{"a.c", f + line + g + h}}, {{"a.c", f + g}, {"b.c", line + h}}, false, {{"free.h", define}}); };
    const Report r = where("#define MAKE_FREE(T) \\\n    void free_##T(T* p) { free(p); }\n");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "macro line MAKE_FREE(T) now stands before function h, was before function g"));
    EXPECT(yes(where("#define MAKE_FREE(T) extern T* last_##T;\n")));
    // it can belong to the code after it, or nobody knows
    EXPECT(no(where("#define MAKE_FREE(T) __attribute__((section(#T)))\n")));
    EXPECT(no(where("#define MAKE_FREE(T)\n")));
    EXPECT(no(where("int x;\n")));
    EXPECT(no(where("#ifdef A\n#define MAKE_FREE(T) void free_##T(T* p) { free(p); }\n#else\n#define MAKE_FREE(T) static\n#endif\n")));
}

TEST(a_macro_line_that_ends_with_another_macro) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", h = "int h() { return 3; }\n", line = "MAKE_FREE(T)\n";
    const auto where = [&](const Files& headers) { return check({{"a.c", f + line + g + h}}, {{"a.c", f + g}, {"b.c", line + h}}, false, headers); };
    const std::string body = "(T, N) void N##_##T(T* p) { free(p); }\n";
    EXPECT(yes(where({{"free.h", "#define MAKE_FREE(T) MAKE_FREE_AS(T, free)\n"}, {"as.h", "#define MAKE_FREE_AS" + body}})));
    EXPECT(yes(where({{"free.h", "#define MAKE_FREE(T) extern int n_##T; MAKE_FREE_AS(T, f(1, (2)))\n#define MAKE_FREE_AS(T, N) MAKE_IT(T)\n#define MAKE_IT(T) int i_##T;\n"}})));
    EXPECT(yes(where({{"free.h", "#define MAKE_FREE MAKE_IT\n#define MAKE_IT(T) int i_##T;\n"}})));
    // every definition counts, and all of them need such an end
    EXPECT(yes(where({{"free.h", "#ifdef A\n#define MAKE_FREE(T) MAKE_IT(T)\n#else\n#define MAKE_FREE(T) int j_##T;\n#endif\n#define MAKE_IT(T) int i_##T;\n"}})));
    EXPECT(no(where({{"free.h", "#define MAKE_FREE(T) MAKE_IT(T)\n#ifdef A\n#define MAKE_IT(T) int i_##T;\n#else\n#define MAKE_IT(T) static\n#endif\n"}})));
    // no macro at the end, one that nobody knows, one that is put together, a parameter, and a ring
    EXPECT(no(where({{"free.h", "#define MAKE_FREE(T) __attribute__((section(#T)))\n"}})));
    EXPECT(no(where({{"free.h", "#define MAKE_FREE(T) MAKE_IT(T)\n"}})));
    EXPECT(no(where({{"free.h", "#define MAKE_FREE(T) MAKE_##IT(T)\n#define IT(T) int i_##T;\n"}})));
    EXPECT(no(where({{"free.h", "#define MAKE_FREE(IT) int x; IT\n#define IT int i;\n"}})));
    EXPECT(no(where({{"free.h", "#define MAKE_FREE(T) MAKE_IT(T)\n#define MAKE_IT(T) MAKE_FREE(T)\n"}})));
}

TEST(spaces_in_a_macro) {
    const auto same = [](const std::string& a, const std::string& b) { return yes(check({{"a.h", "#define " + a + "\nint x;"}}, {{"a.h", "int x;"}, {"b.h", "#define " + b + "\n"}})); };
    EXPECT(same("A (1<<8)", "A ( 1 << 8 )"));
    EXPECT(same("A ({int a = f(); a;})", "A   ({ int a = f(); a; })"));
    EXPECT(same("F(a,b) g(a,b)", "F( a, b ) g(a, b)"));
    EXPECT(same("F(a)g(a)", "F(a) g(a)"));
    EXPECT(same("F(a) a", "F(a) \\\n    a"));
    EXPECT(same("F(a, ...) while(0)", "F(a,...) while (0)"));
    EXPECT(same("A \"x\"B", "A \"x\" B"));
    // two forms with another meaning
    for (const auto& [a, b] : {std::pair<const char*, const char*>{"F(x) x", "F (x) x"}, {"A a b", "A ab"}, {"A a + + b", "A a ++ b"}, {"A a & &b", "A a &&b"}, {"A L \"x\"", "A L\"x\""}, {"A \"a  b\"", "A \"a b\""}, {"A(x) # x", "A(x) #x x"},
                               {"A > >", "A >>"}, {"A 1 .5", "A 1.5"}, {"A . 5", "A .5"}, {"A a - -1", "A a --1"}, {"A(a) a", "A (a) a"}, {"A ' '", "A '  '"}, {"A(a) -a", "A (a) -a"}, {"A(a)", "A (a)"}, {"A(a) (a)", "A (a) (a)"}, {"A x", "A"}})
        EXPECT(!same(a, b));
    // inside of a function, and in the name of a macro that a file asks for
    EXPECT(yes(check({{"a.c", "void f() {\n#define A (1<<2)\n}\nint x;"}}, {{"a.c", "int x;"}, {"b.c", "void f() {\n#define A (1 << 2)\n}\n"}})));
}

TEST(condition_around_extern_c) {
    const auto side = [](const std::string& open, const std::string& close) { return "#pragma once\n" + open + "int f(int a);\nint g(int a);\n" + close; };
    const auto under = [&](const std::string& condition) { return side(condition + "\nextern \"C\" {\n#endif\n", condition + "\n}\n#endif\n"); };
    const Files cpp = {{"main.cpp", "int main() { }\n"}};
    const auto to = [&](const std::string& a, const std::string& b, const Files& others) { return check({{"a.h", a}}, {{"a.h", "#pragma once\n#include \"b.h\"\n"}, {"b.h", b}}, others.empty(), others); };
    const std::string plain = under("#ifdef __cplusplus");
    EXPECT(yes(to(plain, under("#if defined(__cplusplus) || defined(c_plusplus)"), cpp)));
    EXPECT(yes(to(plain, side("extern \"C\" {\n", "}\n"), cpp)));
    EXPECT(no(to(plain, under("#ifdef _cplusplus"), cpp)));
    EXPECT(no(to(plain, under("#ifdef __cplusplus__"), cpp)));
    EXPECT(no(to(plain, side("#ifdef cplusplus\nextern \"C\" {\n#else\nextern int h;\n#endif\n", "#ifdef cplusplus\n}\n#endif\n"), cpp)));
    EXPECT(yes(to(under("#ifdef LIB_CPP"), under("#ifdef LIB_CPP"), cpp)));
    EXPECT(yes(to(plain, under("#ifdef _cplusplus"), {})));  // nothing but C
}

TEST(a_space_between_two_brackets) {
    const auto to = [](const std::string& a, const std::string& b) { return check({{"a.cpp", a + "\nint x;\n"}}, {{"a.cpp", "int x;\n"}, {"b.cpp", b + "\n"}}); };
    EXPECT(yes(to("std::vector<std::vector<int> > v;", "std::vector<std::vector<int>> v;")));
    EXPECT(yes(to("A<B<C<int> > > v;", "A<B<C<int>>> v;")));
    EXPECT(yes(to("A<B<C<int>> > v;", "A<B<C<int> >> v;")));
    EXPECT(yes(to("A<B<C<D<int> > > > v;", "A<B<C<D<int>>>\n> v;")));
    EXPECT(yes(to("template <class T, class = A<T> >\nstruct S { T f(); };", "template <\n  class T,\n  class = A<T>\n>\nstruct S { T f(); };")));
    EXPECT(yes(to("template <class T> void f(A<A<T> > a) { }", "template <class T> void f(A<A<T>> a) { }")));
    EXPECT(no(to("std::vector<std::vector<int> > v;", "std::vector<std::vector<int>*> v;")));
    // names with two brackets at their end
    const std::string special = "template <> struct A<B<int>> {\n  int f();\n  bool operator==(int);\n};\n", body = "int A<B<int>>::f() { return 1; }\nbool A<B<int>>::operator==(int) { return true; }\n";
    const Report r = check({{"a.h", special}, {"a.cpp", "#include \"a.h\"\n" + body}}, {{"a.h", special}, {"a.cpp", "#include \"a.h\"\nint A<B<long>>::f() { return 1; }\nbool A<B<int>>::operator==(int) { return false; }\n"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "function A<B<int>>::operator== changed"));
    const auto list = [](const std::string& line, const std::string& f, const std::string& after) { return Files{{"l.h", "#pragma once\n" + line + "\nstruct L {\n  int f()" + f + "\n};\n" + after}}; };
    for (const char* line : {"template <class T, class U = A<T> >", "template <class T, class U = A<T>>", "template <class T, class U = A<B<T>>>"}) {
        EXPECT(yes(check(list(line, " { return 1; }", ""), list(line, ";", "template <class T, class U>\nint L<T, U>::f() { return 1; }\n"))));
        EXPECT(no(check(list(line, " { return 1; }", ""), list(line, ";", "template <class T, int U>\nint L<T, U>::f() { return 1; }\n"))));
    }
    EXPECT(no(to("A<&B::operator> > v;", "A<&B::operator>> v;")));
    EXPECT(no(to("int f() { return a > b; }", "int f() { return a >> b; }")));
}

TEST(spaces_in_a_condition) {
    auto change = [](const std::string& was, const std::string& now) { return check({{"a.c", "int g;\n" + was + "\nint f;\n#endif"}}, {{"a.c", "int g;"}, {"b.c", now + "\nint f;\n#endif"}}); };
    EXPECT(yes(change("#if defined( A )", "#if defined(A)")));
    EXPECT(yes(change("#if defined A", "#ifdef A")));
    EXPECT(yes(change("#if defined(A)&&(B>1)", "#if defined( A ) && ( B > 1 )")));
    EXPECT(no(change("#if defined(A) && B", "#if defined(A) || B")));
    EXPECT(no(change("#if A B", "#if AB")));
}

TEST(a_nested_class_that_leaves_its_class) {
    const std::string inner = " {\n  int x;\n public:\n  int y();\n};";
    auto change = [&](const std::string& line, const std::string& head) {
        return check({{"a.h", "#pragma once\nclass A {\npublic:\n  int a;\n  class B" + inner + "\n};"}}, {{"a.h", "#pragma once\nclass A {\npublic:\n  int a;\n" + line + "\n};\nclass " + head + inner}});
    };
    const Report r = change("  class B;", "A::B");
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "class A::B is now written outside its class"));
    EXPECT(no(change("private:\n  class B;", "A::B")));
    EXPECT(no(change("  class B;", "A::B : C")));
    EXPECT(no(change("  class C;", "A::C")));
}

TEST(extern_c_means_nothing_for_types) {
    const std::string open = "#pragma once\nextern \"C\" {\nint g();\n", close = "\n}";
    auto change = [&](const std::string& code) { return check({{"a.h", "#pragma once\nint h();\n" + code}, {"b.h", open + close}}, {{"a.h", "#pragma once\nint h();"}, {"b.h", open + code + close}}); };
    EXPECT(yes(change("enum E { x, y };")));
    EXPECT(yes(change("struct S { int x; int f(); };")));
    EXPECT(no(change("int f();")));
    EXPECT(no(change("typedef int (*F)(int);")));
}

TEST(a_macro_line_before_an_include) {
    const std::string line = "FILE_VERSION(\"1\")\n", rest = "int g() { return 2; }\n";
    EXPECT(yes(check({{"a.c", line + "#include \"a.h\"\n#include <vector>\n" + rest + "int f() { return 1; }"}, {"b.c", "int b;"}}, {{"a.c", line + "#include <vector>\n" + rest}, {"b.c", "int b;\nint f() { return 1; }"}})));
    EXPECT(no(check({{"a.c", "A_LINE(1)\n#include <vector>\n" + rest + "int f() { return 1; }"}}, {{"a.c", "A_LINE(1)\n#include <map>\nint f() { return 1; }\n" + rest}})));
}

// ---- false alarms of the sixth count

// #define X(a) int a;   #include "list.h"   #define X(a) use(a);   #include "list.h"   reads the list only once with a guard
TEST(a_guard_that_comes) {
    const std::string list = "X(a)\nX(b)\n", f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const std::string twice = "#define X(a) int a;\n#include \"list.h\"\n#undef X\n#define X(a) use(a);\n#include \"list.h\"\n";
    for (const std::string& guarded : {"#pragma once\n" + list, "#ifndef LIST_H\n#define LIST_H\n" + list + "#endif\n"}) {
        const Files before = {{"list.h", list}, {"a.cpp", f + g}}, after = {{"list.h", guarded}, {"a.cpp", g}, {"b.cpp", f}};
        const Report r = check(before, after, false, {{"u.cpp", twice}});
        EXPECT(no(r));
        EXPECT(mentions(r.differences, "list.h has an include guard now, and u.cpp includes it more than once"));
        const Report once = check(before, after, false, {{"u.cpp", "#include \"list.h\"\n"}});
        EXPECT(yes(once));
        EXPECT(mentions(once.notes, "list.h has an include guard now"));
    }
}

TEST(a_guard_that_is_not_the_first_line) {
    const std::string f = "int f();\n", g = "int g();\n";
    const auto moved = [&](const std::string& top, const std::string& end) {
        return check({{"a.h", top + f + g + end}, {"b.h", "#pragma once\nint h();"}}, {{"a.h", top + g + end}, {"b.h", "#pragma once\nint h();\n" + f}});
    };
    const std::string guard = "#ifndef A_H\n#define A_H\n";
    EXPECT(yes(moved("#include <x.h>\n" + guard, "#endif\n#include <y.h>\n")));
    EXPECT(yes(moved("#ifdef BIG_H\n" + guard, "#endif\n#else\n#error \"use big.h\"\n#endif\n")));
    EXPECT(no(moved("#ifndef A_H\n#define B_H\n", "#endif\n")));
    EXPECT(no(moved("#ifdef BIG_H\n" + guard, "#endif\n#else\nint z;\n#endif\n")));
    // in a source file it is no include guard
    EXPECT(no(check({{"a.c", "#include <x.h>\n" + guard + "int f() { return 1; }\n#endif"}, {"b.c", "int b;"}}, {{"a.c", "#include <x.h>\n" + guard + "#endif"}, {"b.c", "int b;\nint f() { return 1; }"}})));
}

TEST(conditions_that_are_always_true) {
    const std::string f = "int f() { return 1; }\n";
    const auto now = [&](const std::string& code) { return check({{"a.c", f + "int a;"}}, {{"a.c", "int a;\n" + code}}); };
    EXPECT(yes(now("#if 1\n" + f + "#endif")));
    EXPECT(yes(now("#if 1\n" + f + "#else\n#endif")));
    EXPECT(no(now("#if 1\n#else\n" + f + "#endif")));
    EXPECT(no(now("#if 2\n" + f + "#endif")));
    // without A nothing was built before either
    const auto was = [&](const std::string& code) { return check({{"a.c", code + "int a;"}, {"b.c", "int b;"}}, {{"a.c", "#ifdef A\n#else\n#error \"no A\"\n#endif\nint a;"}, {"b.c", "int b;\n" + f}}); };
    EXPECT(yes(check({{"a.c", "#ifdef A\n" + f + "#else\n#error \"no A\"\n#endif\nint a;"}}, {{"a.c", "int a;\n" + f + "#ifdef A\n#else\n#error \"no A\"\n#endif"}})));
    EXPECT(yes(was("#ifdef A\n" + f + "#else\n#error \"no A\"\n#endif\n")));
    EXPECT(no(was("#ifdef A\n" + f + "#else\nint c;\n#endif\n")));
    EXPECT(no(was("#ifdef A\n" + f + "#elif B\nint c;\n#else\n#error \"no A\"\n#endif\n")));
}

TEST(lines_for_an_editor) {
    EXPECT(yes(check({{"a.c", "#pragma mark - One\nint f() { return 1; }"}}, {{"a.c", "int f() { return 1; }\n#pragma mark Two\n#pragma region x\n#pragma endregion"}})));
    EXPECT(no(check({{"a.c", "int f() { return 1; }"}}, {{"a.c", "int f() { return 1; }\n#pragma marker"}})));
    EXPECT(yes(check({{"a.c", "#pragma - Two\nint f() { return 1; }"}}, {{"a.c", "int f() { return 1; }"}})));
}

TEST(two_slashes_in_an_include) {
    EXPECT(yes(check({{"a.c", "#include \"dir//a.h\"\nint a;"}}, {{"a.c", "#include \"dir/a.h\"\nint a;"}})));
    EXPECT(no(check({{"a.c", "#include \"dir//gone.h\"\nint a;"}}, {{"a.c", "#include \"dir/gonn.h\"\nint a;"}})));
}

TEST(a_macro_that_frames_a_namespace) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const std::string top = "#include <x.h>\nMY_SECTION_BEGIN\nnamespace n {\n", end = "}\nMY_SECTION_END\n";
    const auto moved = [&](const std::string& code) { return check({{"a.cc", top + f + g + end}, {"b.cc", top + "int h;\n" + end}}, {{"a.cc", top + g + end}, {"b.cc", top + "int h;\n" + code + end}}); };
    EXPECT(yes(moved(f)));
    EXPECT(no(moved("int f() { return 3; }\n")));
    EXPECT(yes(check({{"a.cc", top + f + g + end}}, {{"a.cc", top + g + end}, {"b.cc", top + f + end}})));
    // before a function it may belong to the function
    EXPECT(no(check({{"a.cc", "MY_EXPORT\n" + f + g}}, {{"a.cc", "MY_EXPORT\n" + g + f}})));
}

TEST(tests_that_end_in_a_macro) {
    const std::string one = "START_TEST(one)\n{\n  a();\n}\nEND_TEST\n", help = "static int help(int x)\n{\n  return x;\n}\n";
    EXPECT(yes(check({{"a.c", one + help}}, {{"a.c", help + one}})));
    EXPECT(no(check({{"a.c", one + help}}, {{"a.c", help + "START_TEST(one)\n{\n  a();\n}\n"}})));
}

TEST(extern_c_where_nothing_is_cpp) {
    const std::string open = "#pragma once\nextern \"C\" {\nint g();\n", close = "}\n";
    const auto change = [&](bool leaves, bool onlyC) {
        const Files plain = {{"a.h", "#pragma once\nint h();\nint f();\n"}, {"b.h", open + close}}, inside = {{"a.h", "#pragma once\nint h();\n"}, {"b.h", open + "int f();\n" + close}};
        return leaves ? check(inside, plain, onlyC) : check(plain, inside, onlyC);
    };
    EXPECT(yes(change(true, true)));
    EXPECT(mentions(change(true, true).notes, "left extern \"C\""));
    EXPECT(yes(change(false, true)));
    EXPECT(no(change(true, false)));
    EXPECT(no(change(false, false)));
    // a static function of a .c file gets a line in such a header
    const auto shared = [&](const std::string& end) {
        return check({{"a" + end, "static int f() { return 1; }\nint a;"}, {"b.h", open + close}}, {{"a" + end, "int a;"}, {"b" + end, "#include \"b.h\"\nint f() { return 1; }"}, {"b.h", open + "int f();\n" + close}});
    };
    EXPECT(yes(shared(".c")));
    EXPECT(no(shared(".cpp")));
    // and the line leaves it, while the function stays in its .c file
    const auto left = [&](const std::string& end) {
        const std::string body = "int f() { return 1; }\nint a;";
        return check({{"a" + end, body}, {"b.h", open + "MY_API\nint f();\n" + close}, {"c.h", "#pragma once\nint h();\n"}}, {{"a" + end, body}, {"b.h", open + close}, {"c.h", "#pragma once\nint h();\nMY_API\nint f();"}});
    };
    EXPECT(yes(left(".c")) && mentions(left(".c").notes, "left extern \"C\""));
    EXPECT(no(left(".cpp")));
    EXPECT(yes(check({{"a.h", "#pragma once\nint h();\ntypedef int num;"}, {"b.h", open + close}}, {{"a.h", "#pragma once\nint h();"}, {"b.h", open + "typedef int num;\n" + close}})));
}

TEST(extern_c_around_code) {
    const std::string start = "#pragma once\n", more = "int k;\n";
    const auto in = [](const std::string& s) { return "extern \"C\" {\n" + s + "}\n"; };
    for (const std::string code : {"int f() { return 1; }\n", "inline int f() { return 1; }\n", "int v = 3;\n", "int v;\n"})
        for (const char* to : {"a.h", "b.h"}) {
            EXPECT(no(check({{"a.h", start + in(code)}, {"k.cpp", more}}, {{to, start + code}, {"k.cpp", more}})));
            EXPECT(no(check({{"a.h", start + code}, {"k.cpp", more}}, {{to, start + in(code)}, {"k.cpp", more}})));
            EXPECT(yes(check({{"a.h", start + in(code)}, {"k.cpp", more}}, {{to, start + code}, {"k.cpp", more}}, true)));
        }
    for (const std::string code : {"static int f() { return 1; }\n", "static int v = 3;\n", "const int v = 3;\n", "int A::f() { return 1; }\n"}) EXPECT(yes(check({{"a.cpp", in(code)}}, {{"a.cpp", code}})));
    const std::string declared = start + in("LIB_API int f();\nextern int v;\n");
    for (const std::string code : {"int f() { return 1; }\n", "int v = 3;\n"}) EXPECT(yes(check({{"a.h", declared + in(code)}, {"k.cpp", more}}, {{"a.h", declared + code}, {"k.cpp", more}})));
    // a header says it already
    const std::string f = "int f() { return 1; }\n";
    EXPECT(yes(check({{"a.cpp", in(f)}}, {{"a.cpp", f}}, false, {{"f.h", start + in("int f();\n")}})));
    EXPECT(no(check({{"a.cpp", in(f)}}, {{"a.cpp", f}}, false, {{"f.h", start + "int f();\n"}})));
    EXPECT(yes(check({{"a.cpp", in(f)}, {"f.h", start + in("int f();\n")}}, {{"b.cpp", f}, {"f.h", start + in("int f();\n")}})));
}

TEST(a_forward_declaration_in_c) {
    const std::string body = "static int f(struct big *b, int n)\n{\n  return n;\n}\n", user = "int g(big_t *b) { return f(b, 1); }\n";
    const auto change = [&](const std::string& line, const std::string& end) { return check({{"a" + end, line + user + body}}, {{"a" + end, body + user}}); };
    EXPECT(yes(change("static int f(big_t *, int);\n", ".c")));
    EXPECT(no(change("static int f(big_t *, int);\n", ".cpp")));  // may be another function there
    EXPECT(no(change("static int f(big_t *, int) __attribute__((noreturn));\n", ".c")));
    EXPECT(no(change("static int e(big_t *, int);\n", ".c")));
    EXPECT(no(check({{"a.c", body + user}}, {{"a.c", "static int f(big_t *, int);\n" + user + body}})));  // a new line is something to read
}

TEST(a_declaring_macro_for_a_defining_one) {
    const auto change = [](const std::string& line) {
        return check({{"a.cpp", "LOG_DEFINE(One)\nint g() { return 2; }\nint f() { return 1; }"}}, {{"a.cpp", "LOG_DEFINE(One)\nint g() { return 2; }"}, {"b.cpp", line + "\nint f() { return 1; }"}});
    };
    EXPECT(yes(change("LOG_DECLARE(One)")));
    EXPECT(mentions(change("LOG_DECLARE(One)").notes, "the line that defines it is on both sides"));
    EXPECT(no(change("LOG_DECLARE(Two)")));
    EXPECT(no(change("LOG_PRINT(One)")));
    EXPECT(yes(check({{"a.cc", "DEFINE_int32(n, 3, \"text\");\nint f() { return FLAGS_n; }\nint g;"}}, {{"a.cc", "DEFINE_int32(n, 3, \"text\");\nint g;"}, {"b.cc", "DECLARE_int32(n);\nint f() { return FLAGS_n; }"}})));
}

TEST(a_nested_class_with_a_base_from_its_class) {
    const std::string members = " {\n  int x;\n};";
    const auto change = [&](const std::string& now) {
        return check({{"a.h", "#pragma once\nclass A {\npublic:\n  class Base;\n  class B : public Base, public Shared<B>" + members + "\n};"}}, {{"a.h", "#pragma once\nclass A {\npublic:\n  class Base;\n  class B;\n};\n" + now + members}});
    };
    EXPECT(yes(change("class A::B : public A::Base, public Shared<A::B>")));
    EXPECT(no(change("class A::B : public C::Base, public Shared<A::B>")));
    EXPECT(no(change("class A::B : public N::A::Base, public Shared<A::B>")));
}

TEST(a_function_that_only_its_library_sees) {
    const auto change = [](const std::string& word) {
        return check({{"a.c", "static int f(int a) { return a; }\nint g() { return 2; }"}}, {{"a.c", "int g() { return 2; }"}, {"b.c", "#include \"b.h\"\nint f(int a) { return a; }"}, {"b.h", "#pragma once\n" + word + "int f(int a);"}});
    };
    EXPECT(yes(change("G_GNUC_INTERNAL\n")));
    EXPECT(no(change("G_GNUC_NORETURN\n")));
}

TEST(an_include_for_a_new_declaration) {
    const Files before = {{"a.c", "static int f(int a) { return a; }"}, {"b.c", "int b;"}, {"b.h", "#pragma once\nint g();"}};
    const auto after = [&](const std::string& include, const std::string& line) { return check(before, {{"a.c", ""}, {"b.c", "int b;\nint f(int a) { return a; }"}, {"b.h", "#pragma once\n" + include + "\nint g();\n" + line}}); };
    EXPECT(yes(after("#include <outside/known.h>", "int f(int a);")));
    EXPECT(no(after("#include <outside/new.h>", "int f(int a);")));
    EXPECT(no(after("#include <outside/known.h>", "")));
}

// ---- methods and categories

TEST(a_method_in_another_category) {
    const std::string f = "- (void)f { [self g]; }\n", g = "- (void)g { h(1); }\n", end = "@end\n", a = "@implementation A\n", b = "@implementation A (B)\n";
    const Report r = check({{"a.m", a + f + g + end}}, {{"a.m", a + g + end}, {"b.m", b + f + end}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "function -f of @implementation A is now in @implementation A (B), the class is the same"));
    EXPECT(mentions(r.adjusted, "@implementation A (B) added"));
    EXPECT(yes(check({{"a.m", a + g + end}, {"b.m", b + f + end}}, {{"a.m", a + f + g + end}})));
    EXPECT(yes(check({{"a.m", b + f + g + end}}, {{"a.m", "@implementation A (C)\n" + f + g + end}})));
    EXPECT(yes(check({{"a.h", "@interface A : O\n- (void)f;\n- (void)g;\n@end"}}, {{"a.h", "@interface A : O\n- (void)g;\n@end\n@interface A (B)\n- (void)f;\n@end"}})));
    EXPECT(yes(check({{"a.m", a + "- (void)f;\n{ [self g]; }\n" + g + end}}, {{"a.m", a + g + end + b + "- (void)f;\n{ [self g]; }\n" + end}})));
    // no, because there is more to it
    EXPECT(no(check({{"a.m", a + f + g + end}}, {{"a.m", a + g + end}, {"b.m", "@implementation C (B)\n" + f + end}})));
    EXPECT(no(check({{"a.m", a + f + g + end}}, {{"a.m", a + g + end}, {"b.m", b + "- (void)f { [self h]; }\n" + end}})));
    EXPECT(no(check({{"a.m", a + f + g + end}}, {{"a.m", a + g + end}, {"b.m", "#if X\n" + b + f + end + "#endif"}})));
    EXPECT(no(check({{"a.m", a + f + g + end + "@implementation A (C)\n" + f + end}}, {{"a.m", a + g + end + "@implementation A (C)\n" + f + end}, {"b.m", b + f + end}})));  // two of them, and one wins
    EXPECT(no(check({{"a.m", a + "+ (void)load { x(); }\n" + g + end}}, {{"a.m", a + g + end + b + "+ (void)load { x(); }\n" + end}})));
    EXPECT(no(check({{"a.h", "@interface A : O\n- (void)f;\n@end"}}, {{"a.h", "@interface A : O\n@end\n@interface A (B) <P>\n- (void)f;\n@end"}})));
}

TEST(a_property_in_another_category) {
    const std::string p = "@property int x;\n", end = "@end\n";
    EXPECT(yes(check({{"a.h", "@interface A : O\n" + end}, {"a.m", "@interface A ()\n" + p + end}}, {{"a.h", "@interface A : O\n" + p + end}, {"a.m", ""}})));
    EXPECT(no(check({{"a.h", "@interface A : O\n" + p + end}}, {{"a.h", "@interface A : O\n" + end + "@interface A (B)\n" + p + end}})));
    // a named category, when nothing is left for the compiler to write
    const std::string get = "- (int)x { return y; }\n", set = "- (void)setX:(int)a { y = a; }\n";
    const auto moved = [&](const std::string& line, const std::string& methods, const std::string& more = "") {
        return check({{"a.h", "@interface A : O\n" + line + end}, {"a.m", "@implementation A\n" + methods + more + end}},
                     {{"a.h", "@interface A : O\n" + end + "@interface A (B)\n" + line + end}, {"a.m", "@implementation A\n" + more + end + "@implementation A (B)\n" + methods + end}});
    };
    EXPECT(yes(moved(p, get + set)));
    EXPECT(yes(moved(p, get, set)));
    EXPECT(no(moved(p, get)));
    EXPECT(yes(moved("@property (readonly) int x;\n", get)));
    EXPECT(yes(moved("@property (nonatomic, getter=isX, setter=putX:) int x;\n", "- (int)isX { return y; }\n- (void)putX:(int)a { y = a; }\n")));
    EXPECT(no(moved("@property (nonatomic, getter=isX) int x;\n", get + set)));
    EXPECT(no(moved("@property (class) int x;\n", get + set)));
    EXPECT(yes(moved("@property (class, readonly) int x;\n", "+ (int)x { return y; }\n")));
}

// ---- false alarms of the seventh count

TEST(a_guard_around_a_part_of_a_header) {
    const std::string f = "static const int f[2] = {1, 2};\n", g = "inline int g() { return 2; }\n", guard = "#ifndef DIR_A_PART_H\n#define DIR_A_PART_H\n", rest = "int main() { return g(); }";
    const auto after = [&](const std::string& code) { return check({{"m.c", f + g + rest}}, {{"m.c", "#include \"a_part.h\"\n" + rest}, {"a_part.h", code}}); };
    EXPECT(yes(after(guard + f + "#endif\n" + g)));
    EXPECT(yes(after("#ifndef DIR_A_PART_H_INCLUDED\n#define DIR_A_PART_H_INCLUDED\n" + f + "#endif\n" + g)));
    EXPECT(no(after("#ifndef HAVE_F\n#define HAVE_F\n" + f + "#endif\n" + g)));  // a question, no guard
    EXPECT(no(after("#ifndef DIR_A_PART_H\n#define DIR_A_PART_H\n" + f + "#else\n#endif\n" + g)));
    // the guard itself may not go
    const std::string h = "int h;\n";
    EXPECT(yes(check({{"a_part.h", guard + f + "#endif\n" + h + g}}, {{"a_part.h", guard + f + "#endif\n" + g + h}})));
    EXPECT(mentions(check({{"a_part.h", guard + f + "#endif\n" + h + g}}, {{"a_part.h", f + g + h}}).differences, "the include guard is gone"));
}

TEST(a_macro_line_that_ends_a_table) {
    const std::string table = "BEGIN_EVENT_TABLE(A, B)\n    EVT_MENU(1, A::f)\nEND_EVENT_TABLE()\n", f = "void A::f() { x(); }\n", g = "void A::g() { y(); }\n";
    EXPECT(yes(check({{"a.cpp", table + f + g}}, {{"a.cpp", table + g}, {"b.cpp", f}})));
    EXPECT(no(check({{"a.cpp", "FAST_CODE(1)\n" + f + g}}, {{"a.cpp", "FAST_CODE(1)\n" + g}, {"b.cpp", f}})));
    EXPECT(no(check({{"a.cpp", table + f}}, {{"a.cpp", "BEGIN_EVENT_TABLE(A, B)\nEND_EVENT_TABLE()\n    EVT_MENU(1, A::f)\n" + f}})));
    // a macro that stands before a namespace or another table once needs nothing after it
    const Report r = check({{"a.cpp", "IMPLEMENT_APP(A)\nBEGIN_TABLE(A)\nEND_TABLE()\n" + f}}, {{"a.cpp", "BEGIN_TABLE(A)\nEND_TABLE()\nIMPLEMENT_APP(A)\n" + f}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "macro line IMPLEMENT_APP(A) now stands before function A::f"));
    EXPECT(yes(check({{"a.h", "ENCODER(A)\nnamespace q = x::y;\n" + g}}, {{"a.h", "namespace q = x::y;\nENCODER(A)\n" + g}})));
}

TEST(frames_that_end_with_a_semicolon) {
    const std::string on = "_SD_BEGIN_DECLARATIONS;\n", off = "_SD_END_DECLARATIONS;\n";
    EXPECT(yes(check({{"a.h", "#pragma once\n" + on + "int f(void);\nint g(void);\n" + off}}, {{"a.h", "#pragma once\n" + on + "int f(void);\n" + off}, {"b.h", "#pragma once\n" + on + "int g(void);\n" + off}})));
    EXPECT(no(check({{"a.h", "#pragma once\nLIMIT;\nint f(void);\nint g(void);"}}, {{"a.h", "#pragma once\nLIMIT;\nint f(void);"}, {"b.h", "#pragma once\nLIMIT;\nint g(void);"}})));
}

TEST(hidden_functions) {
    const std::string body = "int f(int a)\n{ return a; }\n", g = "int g(void) { return f(1); }";
    EXPECT(yes(check({{"a.c", "static " + body + g}}, {{"a.c", "#include \"b.h\"\n" + g}, {"b.h", "#pragma once\nint f(int a) DECLSPEC_HIDDEN;"}, {"b.c", "#include \"b.h\"\n" + body}})));
    EXPECT(yes(check({{"a.c", "static " + body + g}}, {{"a.c", "#include \"b.h\"\n" + g}, {"b.h", "#pragma once\nQ_DECL_HIDDEN int f(int a);"}, {"b.c", "#include \"b.h\"\n" + body}})));
    EXPECT(no(check({{"a.c", "static " + body + g}}, {{"a.c", "#include \"b.h\"\n" + g}, {"b.h", "#pragma once\nint f(int a) DEPRECATED;"}, {"b.c", "#include \"b.h\"\n" + body}})));
}

TEST(an_error_line_in_a_new_header) {
    const std::string check1 = "#ifndef BUILD_CORE\n#error \"needs BUILD_CORE\"\n#endif\n", old = "#pragma once\n" + check1 + "int f(void);\nint g(void);\n";
    const auto after = [&](const std::string& b) { return check({{"a.h", old}}, {{"a.h", "#pragma once\n" + check1 + "int f(void);\n"}, {"b.h", "#pragma once\n" + b}}); };
    const Report r = after(check1 + "int g(void);\n");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "is copied into a new file, so that one stops the build too"));
    EXPECT(no(after("#ifndef BUILD_CORE\n#error \"needs more\"\n#endif\nint g(void);\n")));
    EXPECT(no(after("#ifdef BUILD_CORE\n#error \"needs BUILD_CORE\"\n#endif\nint g(void);\n")));
    EXPECT(no(check({{"a.h", old}, {"b.h", "int h;"}}, {{"a.h", "#pragma once\n" + check1 + "int f(void);\n"}, {"b.h", check1 + "int h;\nint g(void);\n"}})));  // not a new file
    // static_assert(false, ...) is another way to write it
    for (const std::string stop : {"static_assert(false, \"needs BUILD_CORE\");", "static_assert(false);", "_Static_assert(0, \"needs BUILD_CORE\");"}) {
        const std::string top = "#pragma once\n#ifndef BUILD_CORE\n" + stop + "\n#endif\n";
        EXPECT(yes(check({{"a.h", top + "int f(void);\nint g(void);\n"}}, {{"a.h", top + "int f(void);\n"}, {"b.h", top + "int g(void);\n"}})));
        EXPECT(no(check({{"a.h", top + "int f(void);\nint g(void);\n"}}, {{"a.h", top + "int f(void);\n"}, {"b.h", "#pragma once\n" + stop + "\nint g(void);\n"}})));
    }
    const std::string size = "static_assert(sizeof(int) == 4, \"int\");\n";
    EXPECT(no(check({{"a.h", "#pragma once\n" + size + "int f(void);\nint g(void);\n"}}, {{"a.h", "#pragma once\n" + size + "int f(void);\n"}, {"b.h", "#pragma once\n" + size + "int g(void);\n"}})));
}

// using std::abs;  decides which abs the code of the file calls. A copy in another file does not help code that stayed
TEST(a_using_line_that_changes_code_that_stayed) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", h = "double h(double x) { return abs(x); }\n";
    for (const std::string line : {"using std::abs;\n", "using namespace std;\n", "typedef int abs;\n", "using abs = int;\n", "typedef A<int, 3> abs;\n", "namespace abs = lib;\n"}) {
        const Files with = {{"a.cpp", line + h}, {"c.cpp", line + f + g}}, without = {{"a.cpp", h}, {"c.cpp", line + f + g}};
        const Files later = {{"a.cpp", h}, {"c.cpp", line + g}, {"d.cpp", f}}, laterWith = {{"a.cpp", line + h}, {"c.cpp", line + g}, {"d.cpp", f}};
        const Report gone = check(with, later), came = check(without, laterWith);
        EXPECT(yes(gone));
        EXPECT(mentions(gone.notes, "is gone, and code that stayed in a.cpp"));
        EXPECT(yes(came));
        EXPECT(mentions(came.notes, "is new, and code that stayed in a.cpp"));
        EXPECT(check({{"a.cpp", line + h + f}}, {{"a.cpp", line + f}, {"b.cpp", line + h}}).notes.empty());  // h took its line along
    }
    EXPECT(check({{"a.cpp", "using std::max;\n" + h}, {"c.cpp", "using std::max;\n" + f + g}}, {{"a.cpp", h}, {"c.cpp", "using std::max;\n" + g}, {"d.cpp", f}}).notes.empty());  // not used
    EXPECT(check({{"a.cpp", "typedef A<int, 3> num;\n" + h}, {"c.cpp", "typedef A<int, 3> num;\n" + f + g}}, {{"a.cpp", h}, {"c.cpp", "typedef A<int, 3> num;\n" + g}, {"d.cpp", f}}).notes.empty());
}

TEST(a_using_line_that_nobody_needs) {
    const std::string f = "int f() { return Map().size(); }\n", g = "int g() { return 2; }\n";
    EXPECT(yes(check({{"a.cpp", "using lib::Map;\n" + f + g}}, {{"a.cpp", g}, {"b.cpp", "using namespace lib;\n" + f}, {"c.cpp", "using namespace lib;\nint c;"}})) == false);  // using namespace came from nowhere
    EXPECT(yes(check({{"a.cpp", "using lib::Map;\nusing lib::Set;\n" + f + g}}, {{"a.cpp", g}, {"b.cpp", "using lib::Map;\n" + f}})));
    EXPECT(no(check({{"a.cpp", "using lib::Set;\n" + f + g + "Set s;"}}, {{"a.cpp", g + "Set s;"}, {"b.cpp", f}})));  // still used
    EXPECT(no(check({{"a.cpp", "using lib::Set;\n" + g}}, {{"a.cpp", g}})));                                            // no code left
    EXPECT(no(check({{"a.cpp", "using namespace lib::Set;\n" + f + g}}, {{"a.cpp", g}, {"b.cpp", f}})));
    EXPECT(no(check({{"a.cpp", "using Set = lib::Set;\n" + f + g}}, {{"a.cpp", g}, {"b.cpp", f}})));
}

TEST(includes_that_go_after_a_split) {
    const std::string f = "int f();\n", g = "int g();\n";
    // x.cpp gets the new header in the place of an old one that did not change
    const Report r = check({{"a.h", "#pragma once\n" + f + g}, {"x.cpp", "#include \"a.h\"\n#include <other/big.h>\nint x;"}}, {{"a.h", "#pragma once\n" + f}, {"b.h", "#pragma once\n" + g}, {"x.cpp", "#include \"b.h\"\nint x;"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "'#include <other/big.h>' is gone, what it brought is not checked"));
    EXPECT(no(check({{"a.h", "#pragma once\n" + f + g}, {"x.cpp", "#include <other/big.h>\nint x;"}}, {{"a.h", "#pragma once\n" + g + f}, {"x.cpp", "int x;"}})));
    // the same line twice
    EXPECT(yes(check({{"a.cpp", "#include <x.h>\n#include <x.h>\nint f() { return 1; }\nint g;"}}, {{"a.cpp", "#include <x.h>\nint g;"}, {"b.cpp", "int f() { return 1; }"}})));
    EXPECT(no(check({{"a.cpp", "#include <x.h>\nint f() { return 1; }\nint g;"}}, {{"a.cpp", "#include <x.h>\n#include <x.h>\nint g;"}, {"b.cpp", "int f() { return 1; }"}})));
}

TEST(a_macro_with_two_forms_is_copied) {
    const std::string two = "#ifdef X\n#define UNUSED(a)\n#else\n#define UNUSED(a) a\n#endif\n", f = "int f(int UNUSED(a)) { return 1; }\n", g = "int g(int UNUSED(a)) { return 2; }\n";
    EXPECT(yes(check({{"a.cpp", two + f + g}}, {{"a.cpp", two + f}, {"b.cpp", two + g}})));
    EXPECT(no(check({{"a.cpp", two + f + g}}, {{"a.cpp", two + f}, {"b.cpp", "#ifdef X\n#define UNUSED(a)\n#else\n#define UNUSED(a) (a)\n#endif\n" + g}})));
    // a #define that is taken back at the end
    const std::string on = "#define dout_context g\n", off = "#undef dout_context\n", use = "inline void h() { dout_context(); }\n";
    EXPECT(yes(check({{"a.cpp", on + "void k() { dout_context(); }\n" + use}}, {{"a.cpp", on + "void k() { dout_context(); }\n"}, {"b.h", "#pragma once\n" + on + use + off}})));
    EXPECT(no(check({{"a.cpp", on + "void k() { dout_context(); }\n" + use}}, {{"a.cpp", on + "void k() { dout_context(); }\n"}, {"b.h", "#pragma once\n" + off + on + use}})));
}

TEST(preprocessor_lines_inside_extern_c) {
    const std::string line = "#undef MIN\n", f = "int f(void);\n";
    EXPECT(yes(check({{"a.h", "#pragma once\n" + line + "extern \"C\" {\n" + f + "}"}}, {{"a.h", "#pragma once\nextern \"C\" {\n" + line + f + "}"}})));
}

TEST(a_function_that_left_its_if_and_its_static) {
    const Report r = check({{"a.c", "#ifdef NEON\nstatic inline int f(int a) { return a; }\n#endif\nint g;"}}, {{"a.c", "#ifdef NEON\nint f(int a);\n#endif\nint g;"}, {"b.c", "int f(int a) { return a; }"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "function f stands under no #if, was under '#ifdef NEON'"));
    EXPECT(r.leftConditions.size() == 1);
}

TEST(an_error_line_with_the_name_of_the_header) {
    const std::string f = "int f(void);\n";
    const auto header = [&](const std::string& guard, const std::string& inside, const std::string& name) {
        return "#ifndef " + guard + "\n#define " + guard + "\n#ifndef " + inside + "\n#error \"Only include " + name + " from core.h.\"\n#endif\n" + f + "#endif\n";
    };
    const std::string old = header("OLD_INL_H", "OLD_INSIDE", "old_inl.h");
    const auto after = [&](const std::string& code) { return check({{"dir/old_inl.h", old}}, {{"dir/new_inl.h", code}}); };
    const Report r = after(header("NEW_INL_H", "NEW_INSIDE", "new_inl.h"));
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "has the new name of the header, under another #if"));
    EXPECT(yes(after(header("NEW_INL_H", "OLD_INSIDE", "dir/new_inl.h"))));
    EXPECT(no(after(header("NEW_INL_H", "NEW_INSIDE", "other.h"))));
    EXPECT(no(after("#ifndef NEW_INL_H\n#define NEW_INL_H\n#ifdef OLD_INSIDE\n#error \"Only include new_inl.h from core.h.\"\n#endif\n" + f + "#endif\n")));
    EXPECT(no(after("#ifndef NEW_INL_H\n#define NEW_INL_H\n" + f + "#endif\n")));
    EXPECT(no(check({{"old.h", old}, {"new_inl.h", "int x;"}}, {{"new_inl.h", header("NEW_INL_H", "NEW_INSIDE", "new_inl.h") + "int x;"}})));  // it was there before
}

// ---- whole pull requests and code that left its #if

TEST(headers_that_qapi_writes) {
    const std::string f = "int f(void) { return 1; }\n", g = "int g(void) { return 2; }\n";
    const auto after = [&](const std::string& name) { return check({{"a.c", "#include \"qapi/qapi-commands-misc.h\"\n" + f + g}}, {{"a.c", g}, {"b.c", "#include \"qapi/" + name + "\"\n" + f}}); };
    EXPECT(yes(after("qapi-commands-dump.h")));
    EXPECT(yes(after("qapi-types-dump.h")));
    EXPECT(no(after("qapi-commands-dumps.h")));
    EXPECT(no(after("qapi-other-dump.h")));
}

TEST(who_includes_a_header_without_its_if) {
    const std::string f = "int f(void);\n", g = "int g(void);\n";
    const Report r = check({{"a.h", "#pragma once\n" + g + "#ifdef X\n" + f + "#endif"}, {"a.c", "#include \"a.h\""}, {"c.c", "#include \"a.h\""}},
                           {{"a.h", "#pragma once\n" + g}, {"b.h", "#pragma once\n" + f}, {"a.c", "#include \"a.h\"\n#ifdef X\n#include \"b.h\"\n#endif"}, {"c.c", "#include \"b.h\""}});
    EXPECT(no(r));
    EXPECT(r.leftConditions.size() == 1);
    EXPECT(r.leftConditions.at(0).included.size() == 1);
    EXPECT(r.leftConditions.at(0).includedElse.size() == 1);
    EXPECT(r.leftConditions.at(0).includedElse.at(0).place.file == "c.c");
    EXPECT(r.leftConditions.at(0).includedElse.at(0).condition.empty());
}

// ---- wrong yes answers that were found by copying lines, and by changes behind odd characters

TEST(an_object_that_looks_like_a_declaration) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const auto copied = [&](const std::string& line) { return yes(check({{"a.cpp", line + f + g}}, {{"a.cpp", line + g}, {"b.cpp", f + line}})); };
    for (const char* line : {"static Registrar r(&foo);\n", "static Registrar r(make());\n", "static Registrar r(make<Foo>());\n", "static Registrar r(foo, &bar);\n", "static Registrar r(a.b);\n",
                             "static Registrar r(a + b);\n", "static Registrar r(!foo);\n", "static Registrar r(n::foo, [] { go(); });\n", "static Registrar r(A::b<int>);\n", "static Registrar r(a * b);\n",
                             "static Registrar r(foo[1]);\n", "static Registrar r((foo));\n", "std::thread t(&A::run, a);\n", "template int h<int>(int);\n", "int h(int) __attribute__((alias(\"f\")));\n"})
        EXPECT(!copied(line));
    for (const char* line : {"void h(Foo);\n", "void h(Foo* a, Bar& b);\n", "int h(Foo* a);\n", "Foo* h(Foo& a);\n", "Foo h(const Foo&);\n", "Foo h(Foo a);\n", "Foo h(Foo&&);\n", "Foo h(std::vector<int> a);\n",
                             "Foo h(int (*go)(int));\n", "Foo h();\n", "Foo h(...);\n", "uint32_t h(Foo* a);\n", "Foo h(::Foo a);\n", "Foo h([[maybe_unused]] int a);\n"})
        EXPECT(copied(line));
}

TEST(a_member_that_only_names_something) {
    for (const std::string line : {"using Base::show;", "using Row = int;", "typedef int Row;", "class Part;"}) {
        const std::string a = "struct A : Base {\n" + line + "\nPart* p;\n};\n", b = "struct B : Base {\nint x;\n};\n", more = "struct B : Base {\n" + line + "\nint x;\n};\n";
        EXPECT(no(check({{"a.h", "#pragma once\n" + a + b}}, {{"a.h", "#pragma once\n" + a + more}})));
        EXPECT(no(check({{"a.h", "#pragma once\n" + a + more}}, {{"a.h", "#pragma once\n" + a + b}})));
        EXPECT(yes(check({{"a.h", "#pragma once\n" + a + more}}, {{"a.h", "#pragma once\n" + a}, {"b.h", "#pragma once\n" + more}})));
    }
    // Q_OBJECT went lost when the class got a file of its own
    const std::string a = "class A {\nQ_OBJECT\nint x;\n};\n", b = "class B {\nQ_OBJECT\nint y;\n};\n";
    EXPECT(yes(check({{"a.h", "#pragma once\n" + a + b}}, {{"a.h", "#pragma once\n" + a}, {"b.h", "#pragma once\n" + b}})));
    EXPECT(no(check({{"a.h", "#pragma once\n" + a + b}}, {{"c.h", "#pragma once\n" + a}, {"b.h", "#pragma once\nclass B {\nint y;\n};\n"}})));
    EXPECT(no(check({{"a.h", "#pragma once\n" + a + "int f();\n"}, {"b.h", "#pragma once\nclass B {\nint y;\n};\n"}}, {{"a.h", "#pragma once\n" + a}, {"b.h", "#pragma once\n" + b + "int f();\n"}})));
}

TEST(a_using_line_under_an_if) {
    const std::string two = "#ifdef W\ntypedef long T;\n#else\ntypedef int T;\n#endif\n", f = "T f() { return 0; }\n", g = "T g() { return 1; }\n";
    EXPECT(yes(check({{"a.cpp", two + f + g}}, {{"a.cpp", two + f}, {"b.cpp", two + g}})));
    EXPECT(no(check({{"a.cpp", two + f + g}}, {{"a.cpp", two + f}, {"b.cpp", "typedef int T;\n" + g}})));
    // without an #if on the old side it may get one
    EXPECT(yes(check({{"a.cpp", "typedef int T;\n#ifdef W\n" + f + g + "#endif\n"}}, {{"a.cpp", "typedef int T;\n#ifdef W\n" + f + "#endif\n"}, {"b.cpp", "#ifdef W\ntypedef int T;\n" + g + "#endif\n"}})));
}

TEST(pragma_pack_around_a_class) {
    const std::string s = "struct S { char a; int b; };\n", push = "#pragma pack(push, 1)\n", pop = "#pragma pack(pop)\n", once = "#pragma once\n";
    const Report r = check({{"a.h", once + push + s + pop}}, {{"a.h", once + push + pop + s}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "class S stands under no #pragma pack, was under #pragma pack 1"));
    EXPECT(no(check({{"a.h", once + push + s + pop}, {"b.h", once}}, {{"a.h", once + s}, {"b.h", once + push + pop}})));
    EXPECT(no(check({{"a.h", once + push + s + pop}, {"b.h", once + push + pop}}, {{"a.h", once + push + pop}, {"b.h", once + push + pop + s}})));
    EXPECT(yes(check({{"a.h", once + push + s + pop}, {"b.h", once + push + pop}}, {{"a.h", once + push + pop}, {"b.h", once + push + s + pop}})));
    // a function can have a class in it
    const std::string inside = "int f() { struct { char a; int b; } s; return sizeof(s); }\n", plain = "int g(struct S* s) { return s->b; }\n";
    EXPECT(no(check({{"a.c", push + inside + pop}}, {{"a.c", push + pop + inside}})));
    EXPECT(yes(check({{"a.c", push + plain + pop}}, {{"a.c", push + pop + plain}})));
    // the same place, asked for in another way
    EXPECT(yes(check({{"a.h", once + "#pragma pack(1)\n" + s + "#pragma pack()\nint x;\n"}, {"b.h", once + push + pop}}, {{"a.h", once + "#pragma pack(1)\n#pragma pack()\nint x;\n"}, {"b.h", once + push + s + pop}})));
    const std::string each = "#ifdef W\n#pragma pack(push, 1)\n#else\n#pragma pack(push, 2)\n#endif\n", t = "struct T { char c; int d; };\n";
    EXPECT(yes(check({{"a.h", once + each + s + pop + t}, {"b.h", once}}, {{"a.h", once + each + s + pop}, {"b.h", once + t}})));
    EXPECT(no(check({{"a.h", once + each + s + pop + t}, {"b.h", once}}, {{"a.h", once + each + pop + t}, {"b.h", once + s}})));
    EXPECT(no(check({{"a.h", once + "#include <pshpack1.h>\n" + s + "#include <poppack.h>\n"}}, {{"a.h", once + "#include <pshpack1.h>\n#include <poppack.h>\n" + s}})));
}

TEST(an_include_under_another_if) {
    const std::string x = "#include \"x.h\"\n", y = "#include \"y.h\"\n", f = "int f() { return 1; }\n";
    const Report r = check({{"a.c", "#ifdef A\n" + x + "#endif\n" + f}}, {{"a.c", x + f}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "'#include \"x.h\"' stands under no #if, was under '#ifdef A'"));
    EXPECT(no(check({{"a.c", "#ifdef A\n" + x + "#else\n" + y + "#endif\n" + f}}, {{"a.c", "#ifdef A\n" + y + "#else\n" + x + "#endif\n" + f}})));
}

TEST(words_in_front_of_a_namespace) {
    const std::string f = "int f(int a) { return a; }\n", g = "int g(int a) { return a + 1; }\n";
    EXPECT(no(check({{"a.h", "#pragma once\ninline namespace v1 {\n" + f + "}\n"}}, {{"a.h", "#pragma once\nnamespace v1 {\n" + f + "}\n"}})));
    EXPECT(no(check({{"a.h", "#pragma once\nnamespace v1 {\n" + f + "}\n"}}, {{"a.h", "#pragma once\ninline namespace v1 {\n" + f + "}\n"}})));
    EXPECT(no(check({{"a.h", "#pragma once\nnamespace [[deprecated]] v1 {\n" + f + "}\n"}}, {{"a.h", "#pragma once\nnamespace v1 {\n" + f + "}\n"}})));
    // once is enough
    EXPECT(yes(check({{"a.h", "#pragma once\ninline namespace v1 {\n" + f + g + "}\n"}}, {{"a.h", "#pragma once\ninline namespace v1 {\n" + f + "}\n"}, {"b.h", "#pragma once\nnamespace v1 {\n" + g + "}\n"}})));
}

TEST(lines_that_mean_something_to_the_code_that_stayed) {
    const std::string one = "static int k(void) { return 1; }\n", two = "static int k(void) { return 2; }\n", u = "int u(void) { return k(); }\n", v = "int v(void) { return k(); }\n";
    const Report swapped = check({{"a.c", one + u}, {"b.c", two + v}}, {{"a.c", two + u}, {"b.c", one + v}});
    EXPECT(yes(swapped));
    EXPECT(mentions(swapped.notes, "function u stayed, but 'k' means something else there now"));
    const std::string w = "int w(void) { return K; }\n";
    EXPECT(mentions(check({{"a.c", "#define K 1\n" + w + "#undef K\n#define K 2\n"}}, {{"a.c", "#define K 2\n" + w + "#undef K\n#define K 1\n"}}).notes, "'K' means something else"));
    EXPECT(mentions(check({{"a.c", "#define NDEBUG\n#include <assert.h>\n" + w}}, {{"a.c", "#include <assert.h>\n#define NDEBUG\n" + w}}).notes, "macro NDEBUG stands after '#include <assert.h>' now"));
    // one of two overloads that leaves is a plain move
    const std::string p = "static void p(int) {}\n", q = "static void p(char) {}\n", use = "void m() { p(1); }\n";
    EXPECT(check({{"a.cpp", p + q + use}}, {{"a.cpp", p + use}, {"b.cpp", q}}).notes.empty());
}

TEST(members_that_a_binary_interface_counts) {
    const Report r = check({{"a.h", "struct A { virtual void f(); virtual void g(); };"}}, {{"a.h", "struct A { virtual void g(); virtual void f(); };"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "virtual functions of A are in another order: f came before g"));
    EXPECT(mentions(check({{"a.h", "struct A { union { int a; char b; }; int c; };"}}, {{"a.h", "struct A { int c; union { int a; char b; }; };"}}).notes, "data members of A are in another order"));
}

TEST(a_macro_that_is_the_main_of_a_program) {
    const std::string f = "TEST(f) { run(1); }\n", g = "TEST(g) { run(2); }\n";
    const auto copied = [&](const std::string& line, const std::string& path = "b.c") { return check({{"a.c", f + g + line}}, {{"a.c", f + line}, {path, g + line}}); };
    for (const char* line : {"DEFINE_TEST_MAIN(LOG_DEBUG);\n", "DEFINE_TEST_MAIN_WITH_INTRO(LOG_DEBUG, intro);\n", "UNIT_MAIN(\"name\", 3);\n", "QTEST_MAIN(T)\n", "TEST_HARNESS_MAIN\n", "QTEST_MAIN(T)\n#include \"a.moc\"\n"}) {
        const Report r = copied(line);
        EXPECT(yes(r));
        EXPECT(mentions(r.notes, "is copied to the end of a new file. By its name it is a main"));
    }
    EXPECT(no(copied("DEFINE_TEST_DOMAIN(LOG_DEBUG);\n")));
    EXPECT(no(copied("REGISTER(x);\n")));
    EXPECT(no(copied("DEFINE_TEST_MAIN(LOG_DEBUG);\n", "b.h")));
    const std::string line = "DEFINE_TEST_MAIN(LOG_DEBUG);\n";
    EXPECT(no(check({{"a.c", f + g + "int h;\n" + line}}, {{"a.c", f + line}, {"b.c", g + line + "int h;\n"}})));              // not at the end
    EXPECT(no(check({{"a.c", f + g + line}}, {{"a.c", f + line}, {"b.c", g + "DEFINE_TEST_MAIN(LOG_INFO);\n"}})));             // another one
    EXPECT(no(check({{"a.c", f + g + line}}, {{"a.c", f + line}, {"b.c", g + line + line}})));                                // twice
    EXPECT(no(check({{"a.c", f + g + line}, {"b.c", "int x;\n"}}, {{"a.c", f + line}, {"b.c", "int x;\n" + g + line}})));      // the file was there
    EXPECT(no(check({{"a.c", f + g + line}, {"c.c", "int main() { return 0; }\n"}}, {{"a.c", f + line}, {"b.c", "int main() { return 0; }\n" + g + line}})));
}

// ---- which word of a #define changed

TEST(a_changed_define_shows_its_words) {
    const std::string f = "int f() { return 1; }\n";
    const Report r = check({{"a.h", "#pragma once\n#define LIST(X) \\\n  X(one, 1) \\\n  X(two, 2) /* a\n   note */ \\\n  X(three, 3)\n" + f}}, {{"b.h", "#pragma once\n\n#define LIST(X) \\\n  X(one, 1) \\\n  X(two, 2) \\\n  X(three, 4)\n" + f}});
    EXPECT(no(r));
    EXPECT(r.differences.size() == 1);
    EXPECT(r.differences.at(0).title == "macro LIST moved and changed");
    EXPECT(r.differences.at(0).edits.size() == 1);
    const rsmo::Edit& e = r.differences.at(0).edits.at(0);
    EXPECT(e.oldCode == "3" && e.newCode == "4");
    EXPECT(e.oldAt.line == 6 && e.newAt.line == 6);
    EXPECT(e.oldLine == "X(three, 3)");
    // a space that turns a macro with an argument into one without
    const Report space = check({{"a.h", "#define F(x) 1\n" + f}}, {{"a.h", "#define F (x) 1\n" + f}});
    EXPECT(no(space));
    EXPECT(space.differences.at(0).edits.size() == 1);
    // a line that is no C, and a line inside a function
    EXPECT(check({{"a.h", "#define SAY don't stop\n" + f}}, {{"a.h", "#define SAY don't start\n" + f}}).differences.at(0).edits.at(0).newCode == "start");
    EXPECT(check({{"a.c", "int g() {\n#define N 10\n  return N;\n}\n"}}, {{"a.c", "int g() {\n#define N 12\n  return N;\n}\n"}}).differences.at(0).edits.at(0).newCode == "12");
    // another name is another macro
    EXPECT(check({{"a.h", "#define A 1\n" + f}}, {{"a.h", "#define B 1\n" + f}}).differences.size() == 2);
}

TEST(a_change_in_a_very_long_line) {
    std::string was = "#define ALL(X)", now = was;
    for (int i = 0; i < 100; ++i) {
        was += " X(setting_" + std::to_string(i) + ", int)";
        now += " X(setting_" + std::to_string(i) + (i == 70 ? ", long)" : ", int)");
    }
    const Report r = check({{"a.h", was + "\nint a;"}}, {{"a.h", now + "\nint a;"}});
    EXPECT(r.differences.at(0).edits.size() == 1);
    EXPECT(r.differences.at(0).edits.at(0).newLine.find("setting_70, long") != std::string::npos);
}

TEST(two_changes_far_apart_in_a_long_define) {
    std::string was = "#define ALL(X) \\\n", now = was;
    for (int i = 0; i < 9000; ++i) {
        const std::string line = "  X(setting_" + std::to_string(i) + ", int, " + std::to_string(i % 7) + ") \\\n";
        was += line;
        now += i == 10 ? "  X(setting_10, long, 3) \\\n" : i == 8990 ? line + "  X(late, int, 1) \\\n" : line;
    }
    const Report r = check({{"a.h", was + "\nint a;"}}, {{"a.h", now + "\nint a;"}});
    EXPECT(r.differences.size() == 1);
    EXPECT(r.differences.at(0).edits.size() == 2);
    EXPECT(r.differences.at(0).edits.at(0).oldCode == "int" && r.differences.at(0).edits.at(0).newCode == "long");
    EXPECT(r.differences.at(0).edits.at(1).newCode.find("late, int, 1") != std::string::npos);
}

// ---- wrong yes answers that were found by thinking, not in a commit

TEST(a_copied_include_loses_its_if) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const auto copied = [&](const std::string& was, const std::string& now) { return check({{"a.cpp", was + f + g}}, {{"a.cpp", was + f}, {"b.cpp", now + g}}); };
    const std::string line = "#include <windows.h>\n", guarded = "#ifdef _WIN32\n" + line + "#endif\n";
    EXPECT(no(copied(guarded, line)));
    EXPECT(mentions(copied(guarded, line).differences, "'#include <windows.h>' stands under no #if, was under '#ifdef _WIN32'"));
    EXPECT(yes(copied(guarded, guarded)));
    EXPECT(yes(copied(line, line)));
    EXPECT(yes(copied(line, guarded)));
    EXPECT(yes(copied(guarded + line, line)));  // one of them stood under nothing
    EXPECT(no(copied(guarded, "#ifdef WIN32\n" + line + "#endif\n")));
    EXPECT(yes(copied(guarded, "#ifdef _WIN32\n#ifdef B\n" + line + "#endif\n#endif\n")));
    // a header of the language does no harm, but may not be there in each version of it
    const Report span = copied("#ifdef NEW\n#include <span>\n#endif\n", "#include <span>\n");
    EXPECT(yes(span));
    EXPECT(mentions(span.notes, "<span>' stands under no #if"));
    // so does a header of the repository, which is there for sure
    const std::string own = "#include \"own.h\"\n";
    const Report ours = check({{"a.cpp", "#ifdef A\n" + own + "#endif\n" + f + g}, {"own.h", "int o;\n"}}, {{"a.cpp", "#ifdef A\n" + own + "#endif\n" + f}, {"b.cpp", own + g}, {"own.h", "int o;\n"}});
    EXPECT(yes(ours));
    EXPECT(mentions(ours.notes, "own.h\"' stands under no #if, was under '#ifdef A'"));
}

TEST(quotes_and_angle_brackets) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const auto in = [&](const std::string& was, const std::string& now, const std::string& own) {
        rsmo::Report r = check({{"d/a.c", was + f}, {"d/c.c", g}, {own, "int own;\n"}}, {{"d/a.c", now + f + g}, {own, "int own;\n"}});
        return r;
    };
    EXPECT(no(in("#include \"string.h\"\n", "#include <string.h>\n", "d/string.h")));
    EXPECT(no(in("#include <string.h>\n", "#include \"string.h\"\n", "d/string.h")));
    EXPECT(yes(in("#include \"string.h\"\n", "#include <string.h>\n", "d/other.h")));
    EXPECT(yes(in("#include \"d/own.h\"\n", "#include <d/own.h>\n", "d/own.h")));
    EXPECT(yes(in("#include \"own.h\"\n", "#include <own.h>\n", "d/own.h")));
    // the same when the code went to another file
    EXPECT(no(check({{"d/a.c", "#include \"string.h\"\n" + f + g}, {"d/string.h", "int own;\n"}}, {{"d/a.c", "#include \"string.h\"\n" + f}, {"d/b.c", "#include <string.h>\n" + g}, {"d/string.h", "int own;\n"}})));
    EXPECT(yes(check({{"d/a.c", "#include \"string.h\"\n" + f + g}, {"d/string.h", "int own;\n"}}, {{"d/a.c", "#include \"string.h\"\n" + f}, {"d/b.c", "#include <string.h>\n#include \"string.h\"\n" + g}, {"d/string.h", "int own;\n"}})));
    // and inside a function
    EXPECT(no(check({{"d/a.c", "int f() {\n#include \"math.h\"\n return 1; }\n"}, {"d/math.h", "int own;\n"}}, {{"d/a.c", "int f() {\n#include <math.h>\n return 1; }\n"}, {"d/math.h", "int own;\n"}})));
}

TEST(import_reads_a_header_once) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const Report r = check({{"a.m", "#import \"x.h\"\n" + f}, {"c.m", "#import \"x.h\"\n" + g}, {"x.h", "int x;\n"}}, {{"a.m", "#include \"x.h\"\n" + f + g}, {"x.h", "int x;\n"}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "#import reads a file once"));
}

TEST(somebody_asks_for_an_old_guard) {
    const std::string body = "int f();\n#endif\n";
    const std::string old = "#ifndef A_H\n#define A_H\n" + body, now = "#ifndef B_H\n#define B_H\n" + body;
    const std::string asks = "#ifdef A_H\nint more;\n#endif\n";
    EXPECT(yes(check({{"a.h", old}, {"c.c", "int c;\n"}}, {{"b.h", now}, {"c.c", "int c; /* A_H */\n"}})));
    const Report r = check({{"a.h", old}, {"c.c", "#include \"a.h\"\n" + asks}}, {{"b.h", now}, {"c.c", "#include \"b.h\"\n" + asks}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "c.c asks for A_H"));
    EXPECT(no(check({{"a.h", old}, {"c.c", "#include \"a.h\"\nint g() {\n#if defined(A_H) && X\n return 1;\n#endif\n return 2; }\n"}}, {{"b.h", now}, {"c.c", "#include \"b.h\"\nint g() {\n#if defined(A_H) && X\n return 1;\n#endif\n return 2; }\n"}})));
    // the guard is still in a header
    EXPECT(yes(check({{"a.h", old}, {"c.c", asks}}, {{"b.h", old}, {"c.c", asks}})));
}

TEST(an_unchanged_file_asks_for_an_old_guard) {
    const std::string body = "int f();\n#endif\n";
    const std::string old = "#ifndef A_H\n#define A_H\n" + body, now = "#ifndef B_H\n#define B_H\n" + body;
    const auto beside = [&](const std::string& path, const std::string& text) { return check({{"a.h", old}}, {{"b.h", now}}, false, {{path, text}}); };
    EXPECT(yes(beside("c.c", "int c; /* A_H */\n")));
    EXPECT(yes(beside("c.c", "#ifdef A_H_\nint more;\n#endif\n")));
    EXPECT(no(beside("c.c", "#ifdef A_H\nint more;\n#endif\n")));
    EXPECT(mentions(beside("c.c", "#ifdef A_H\nint more;\n#endif\n").differences, "c.c did not change and asks for A_H, the old include guard of a.h"));
    EXPECT(no(beside("c.c", "int g() {\n#if X || \\\n  defined(A_H)\n return 1;\n#endif\n return 2; }\n")));
    EXPECT(no(beside("c.h", "#ifndef A_H\n#error \"include a.h first\"\n#endif\n")));
    EXPECT(no(beside("c.h", "#pragma once\n#ifdef A_H\n#define WITH_A 1\n#endif\n")));
    // the header has the same path and only another guard
    EXPECT(no(check({{"a.h", old}}, {{"a.h", now}}, false, {{"c.c", "#ifdef A_H\nint more;\n#endif\n"}})));
    // a guard around the include of a header that has one itself saves time and says nothing else
    EXPECT(yes(check({{"a.h", old}}, {{"a.h", now}}, false, {{"c.c", "#ifndef A_H\n#include \"a.h\"\n#endif\n"}})));
    EXPECT(yes(check({{"a.h", old}, {"c.c", "#ifndef A_H\n#include \"a.h\"\n#endif\n"}}, {{"a.h", now}, {"c.c", "#ifndef A_H\n#include \"a.h\"\n#endif\n"}})));
    EXPECT(no(check({{"a.h", old}}, {{"a.h", now}}, false, {{"c.c", "#ifndef A_H\n#include \"other.h\"\n#endif\n"}})));
    const std::string saves = "#ifndef A_H\n#include \"a.h\"\n#endif\n", b = "#pragma once\nint f();\n";
    EXPECT(!mentions(check({{"a.h", old}}, {{"a.h", "#include \"b.h\"\n"}, {"b.h", b}}, false, {{"c.c", saves}}).differences, "asks for A_H"));  // it only includes now
    EXPECT(mentions(check({{"a.h", old}}, {{"a.h", "#include \"b.h\"\nint a;\n"}, {"b.h", b}}, false, {{"c.c", saves}}).differences, "asks for A_H"));
    // another header has the same guard, so nobody knows which one is meant
    const Report two = check({{"a.h", old}}, {{"b.h", now}}, false, {{"x/a.h", old}, {"c.c", "#ifdef A_H\nint more;\n#endif\n"}});
    EXPECT(yes(two));
    EXPECT(mentions(two.notes, "c.c did not change and asks for A_H"));
    EXPECT(mentions(two.notes, "x/a.h has the guard A_H too, which a.h had"));
    EXPECT(mentions(check({{"a.h", old}, {"d.h", old + "int d;\n"}}, {{"a.h", now}, {"d.h", old + "int d;\n"}}).notes, "d.h has the guard A_H too, which a.h had"));
    // one file made of many headers has their guards
    const std::string all = "#if X\n#ifndef A_H\n#define A_H\nint f();\n#endif  // A_H\n#endif\n";
    EXPECT(yes(beside("all.cpp", all)));
    EXPECT(beside("all.cpp", all).notes.empty());
    EXPECT(yes(check({{"a.h", old}, {"all.cpp", all + "int c;\nint d;\n"}}, {{"b.h", now}, {"all.cpp", all + "int d;\nint c;\n"}})));
    EXPECT(mentions(check({{"a.h", old}, {"all.cpp", all}, {"c.c", "#ifdef A_H\nint more;\n#endif\n"}}, {{"b.h", now}, {"all.cpp", all}, {"c.c", "#ifdef A_H\nint more;\n#endif\n"}}).notes, "c.c asks for A_H"));
    // a file that cannot be read, and one that is not C
    EXPECT(no(beside("c.c", "#ifdef A_H\nint more(;\n#endif\n")));
    EXPECT(yes(beside("c.c", "// #ifdef A_H\nint more(;\n")));
    EXPECT(yes(beside("c.S", "#ifdef A_H\n.globl x\n#endif\n")));
    EXPECT(mentions(beside("c.S", "#ifdef A_H\n.globl x\n#endif\n").notes, "c.S is not read by this tool and asks for A_H"));
    const Report many = check({{"a.h", old}, {"d.h", "#ifndef D_H\n#define D_H\n#endif\n"}}, {{"b.h", now}}, false, {{"c.c", "#ifdef A_H\nint a;\n#endif\n#ifdef D_H\nint d;\n#endif\n"}});
    EXPECT(many.differences.size() == 1);
    EXPECT(mentions(many.differences, "c.c did not change and asks for A_H, the old include guard of a.h, and for 1 more"));
    // a partial clone cannot tell
    EXPECT(yes(beside("partial clone", "")));
    EXPECT(mentions(beside("partial clone", "").notes, "A_H, the include guard of a.h, is gone"));
}

TEST(a_macro_goes_where_the_question_does_not_reach_it) {
    const std::string once = "#pragma once\n", x = "#define WITH_X 1\n", f = "int f();\n", asks = "#ifdef WITH_X\nint more;\n#endif\n";
    const Files old = {{"a.h", once + x + f}};
    const auto beside = [&](const Files& now, const Files& unchanged) { return check(old, now, false, unchanged); };
    const Files moved = {{"a.h", once + f}, {"b.h", once + x}};
    const Report r = beside(moved, {{"c.c", "#include \"a.h\"\n" + asks}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "c.c asks for WITH_X, which went from a.h to b.h, and it does not get it any more"));
    const auto silent = [](const Report& report) { return yes(report) && !mentions(report.notes, "asks for"); };
    EXPECT(silent(beside(moved, {{"c.c", "#include \"a.h\"\nint c;\n"}})));
    EXPECT(silent(beside(moved, {{"c.c", asks}})));                                              // it had no answer before
    EXPECT(silent(beside(moved, {{"c.c", "#include \"a.h\"\n#include \"b.h\"\n" + asks}})));
    EXPECT(silent(beside(moved, {{"c.c", "#include \"a.h\"\n#include \"z.h\"\n" + asks}, {"z.h", x}})));  // from another file
    EXPECT(silent(beside(moved, {{"partial clone", ""}, {"c.c", "#include \"a.h\"\n" + asks}})));
    EXPECT(silent(beside({{"a.h", once + "#include \"b.h\"\n" + f}, {"b.h", once + x}}, {{"c.c", "#include \"a.h\"\n" + asks}})));
    // through other files, and in a header that does not include anything itself
    EXPECT(mentions(beside(moved, {{"d.h", "#include <lib/a.h>\n"}, {"lib/x.h", ""}, {"c.c", "#include \"d.h\"\n" + asks}}).notes, "c.c asks for WITH_X") == false);  // lib/a.h is not a.h
    EXPECT(mentions(beside(moved, {{"d.h", "#include \"a.h\"\n"}, {"c.c", "#include \"d.h\"\n" + asks}}).notes, "c.c asks for WITH_X"));
    EXPECT(mentions(beside(moved, {{"d.h", asks}, {"c.c", "#include \"a.h\"\n#include \"d.h\"\n"}}).notes, "d.h asks for WITH_X, which went from a.h to b.h, and c.c, which reads this file, does not"));
    // #if, #elif and a default, but not a helper for a few lines
    EXPECT(mentions(beside(moved, {{"c.c", "#include \"a.h\"\nint g() {\n#if A\n#elif defined(WITH_X) && !B\n return 1;\n#endif\n return 2; }\n"}}).notes, "c.c asks for WITH_X"));
    EXPECT(mentions(beside(moved, {{"c.c", "#include \"a.h\"\n#ifndef WITH_X\n#define WITH_X 0\n#endif\n"}}).notes, "c.c asks for WITH_X"));
    EXPECT(silent(check({{"a.h", once + x + f}, {"c.c", "#include \"a.h\"\n" + asks}}, {{"a.h", once + f}, {"c.c", "#include \"a.h\"\n" + x + asks}})));  // the define went to the file itself
    const std::string usual = "#ifndef WITH_X\n" + x + "#endif\n";
    EXPECT(silent(check({{"a.h", once + usual + f}, {"c.c", "#include \"a.h\"\nint c;\n"}, {"d.h", "int d;\n"}}, {{"a.h", once + f}, {"c.c", "#include \"a.h\"\nint c;\n"}, {"d.h", once + usual + "int d;\n"}}, false, {{"e.c", "#include \"d.h\"\n"}})));
    const std::string helper = once + x + "#undef WITH_X\n";
    EXPECT(!mentions(check({{"a.h", helper + f}}, {{"a.h", once + f}, {"b.h", helper}}, false, {{"c.c", "#include \"a.h\"\n" + asks}}).notes, "asks for"));
    // the other way round: a file that never had it gets it
    const Report gets = check({{"a.h", once + x + f}, {"b.h", once + "int b;\n"}}, {{"a.h", once + f}, {"b.h", once + x + "int b;\n"}}, false, {{"c.c", "#include \"b.h\"\n" + asks}});
    EXPECT(mentions(gets.notes, "c.c asks for WITH_X, which went from a.h to b.h, and it gets it only now"));
    // two files can have the name of the include, so nobody knows
    EXPECT(silent(beside({{"a.h", once + f}, {"one/b.h", once + x}}, {{"two/b.h", ""}, {"src/c.c", "#include \"a.h\"\n#include \"b.h\"\n" + asks}})));
    // many questions in one file
    const Report many = check({{"a.h", once + x + "#define WITH_Y 1\n" + f}}, {{"a.h", once + f}, {"b.h", once + x + "#define WITH_Y 1\n"}}, false, {{"c.c", "#include \"a.h\"\n" + asks + "#ifdef WITH_Y\nint y;\n#endif\n"}});
    EXPECT(mentions(many.notes, "does not get it any more. The same for 1 more"));
}

TEST(a_question_goes_where_its_macro_does_not_reach_it) {
    const std::string x = "#define WITH_X 1\n", g = "int g() { return 5; }\n", config = "#include \"config.h\"\n";
    const std::string f = "int f() {\n#ifdef WITH_X\n    return 1;\n#endif\n    return 2;\n}\n";
    const std::string value = "int f() {\n#if WITH_X > 1\n    return 1;\n#endif\n    return 2;\n}\n";
    const auto move = [&](const std::string& newStart, const Files& unchanged, const std::string& what, const std::string& oldStart) {
        return check({{"a.c", oldStart + what + g}}, {{"a.c", oldStart + g}, {"b.c", newStart + what}}, false, unchanged);
    };
    const auto silent = [](const Report& report) { return yes(report) && !mentions(report.notes, "asks for"); };
    const Files has = {{"config.h", x}};
    const Report r = move("", has, f, config);
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "b.c asks for WITH_X now, which a.c has from config.h. b.c does not get it"));
    EXPECT(silent(move(config, has, f, config)));
    EXPECT(silent(move("", has, f, "")));                                     // it had no answer before
    EXPECT(silent(move("", {{"other.h", "int x;\n"}}, f, "#include \"other.h\"\n")));  // the build may define it
    EXPECT(silent(move("", {{"config.h", x + "#undef WITH_X\n"}}, f, config)));  // a helper for a few lines
    EXPECT(silent(move("", {{"partial clone", ""}, {"config.h", x}}, f, config)));
    EXPECT(silent(move("", {{"one/config.h", x}, {"two/config.h", x}}, f, config)));  // nobody knows which one
    // the #if stands around the code
    const std::string around = "#ifdef WITH_X\nint f() { return 1; }\n#endif\n";
    EXPECT(mentions(move("", has, around, config).notes, "b.c asks for WITH_X now"));
    // the build writes the header
    for (const char* line : {"#undef WITH_X\n", "#cmakedefine WITH_X 1\n", "#mesondefine WITH_X\n", "#define WITH_X @WITH_X@\n"})
        EXPECT(mentions(move("", {{"config.h.in", line}}, f, config).notes, "which a.c has from config.h.in. b.c does not get it"));
    EXPECT(mentions(move("", {{"src/config.h.cmake", "#cmakedefine WITH_X\n"}}, f, "#include <config.h>\n").notes, "from src/config.h.cmake"));
    EXPECT(silent(move(config, {{"config.h.in", "#undef WITH_X\n"}}, f, config)));
    // the change touches the template
    const std::string undef = "#undef WITH_X\n";
    EXPECT(silent(check({{"a.c", config + f + g}, {"old/config.h.in", undef}}, {{"a.c", config + g}, {"b.c", config + f}, {"new/config.h.in", undef}})));
    EXPECT(mentions(check({{"a.c", config + f + g}, {"config.h.in", undef}}, {{"a.c", config + g}, {"b.c", f}, {"config.h.in", undef + "#undef Y\n"}}).notes, "b.c does not get it"));
    EXPECT(mentions(check({{"a.c", config + f + g}, {"config.h.in", "#undef Y\n"}}, {{"a.c", config + g}, {"b.c", config + f}, {"config.h.in", undef}}).notes, "which a.c did not have. b.c gets it from config.h.in"));
    // the build writes it, and there is not even a template
    const std::string have = "int f() {\n#ifdef HAVE_X\n    return 1;\n#endif\n    return 2;\n}\n";
    EXPECT(mentions(move("", {}, have, config).notes, "b.c asks for HAVE_X now, which no file of the repository defines. config.h is not in it either, so the build may write it. a.c has it, b.c does not"));
    EXPECT(silent(move(config, {}, have, config)));
    EXPECT(silent(move("", {}, f, config)));     // WITH_X may come from the command line
    EXPECT(silent(move("", {}, have, "#include \"nothing.h\"\n")));
    EXPECT(silent(move("", {{"config.h", x}}, have, config)));  // it is there and says nothing
    EXPECT(mentions(move("", {}, have, "#include \"../config.h\"\n").notes, "b.c asks for HAVE_X"));
    // nobody defines it any more
    EXPECT(mentions(check({{"a.c", config + f + g}, {"config.h", x}}, {{"a.c", config + g}, {"b.c", f}, {"config.h", "\n"}}).notes, "b.c asks for WITH_X now, which a.c has from config.h. No file defines it any more"));
    // the old file defines it itself, and so does the new one later
    EXPECT(mentions(move("", {}, f, x).notes, "which a.c defines. b.c does not get it"));
    // the other way round
    EXPECT(mentions(move(config, has, f, "").notes, "b.c asks for WITH_X now, which a.c did not have. b.c gets it from config.h"));
    // another value counts only for a question about the value
    const Files two = {{"config.h", x}, {"present.h", "#define WITH_X 2 // more\n"}};
    EXPECT(silent(move("#include \"present.h\"\n", two, f, config)));
    EXPECT(mentions(move("#include \"present.h\"\n", two, value, config).notes, "b.c asks for the value of WITH_X now, which a.c has from config.h. b.c has another one from present.h"));
    EXPECT(silent(move("#include \"present.h\"\n", {{"config.h", x}, {"present.h", "#define  WITH_X\t1 /* yes */\n"}}, value, config)));
    EXPECT(silent(move("#include \"present.h\"\n", {{"config.h", x}, {"present.h", "#ifdef B\n#define WITH_X 2\n#else\n#define WITH_X 1\n#endif\n"}}, value, config)));
    // a header needs its readers
    const auto header = [&](const std::string& reader, const std::string& start) {
        return check({{"a.h", "#pragma once\n" + config + around + "int g();\n"}}, {{"a.h", "#pragma once\n" + config + "#include \"b.h\"\nint g();\n"}, {"b.h", "#pragma once\n" + start + around}}, false,
                     {{"config.h", x}, {"c.c", "#include \"a.h\"\n"}, {"d.c", reader}});
    };
    EXPECT(silent(header("int d;\n", "")));
    EXPECT(silent(header("#include \"b.h\"\n", config)));
    EXPECT(mentions(header("#include \"b.h\"\n", "").notes, "b.h asks for WITH_X now, which a.h has from config.h. d.c, which reads this file, does not get it"));
    // two questions
    EXPECT(mentions(move("", {{"config.h", x + "#define WITH_Y 1\n"}}, f + "#ifdef WITH_Y\nint y;\n#endif\n", config).notes, "does not get it. The same for 1 more"));
}

TEST(a_pragma_for_the_next_function) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", low = "#pragma optimize=low\n";
    EXPECT(yes(check({{"a.c", low + f + g}}, {{"a.c", low + f}, {"b.c", g}})));
    const Report r = check({{"a.c", low + f + g}}, {{"a.c", low + g}, {"b.c", f}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "function f stands under no #pragma optimize, was under #pragma optimize =low"));
    EXPECT(no(check({{"a.c", "_Pragma(\"optimize=low\")\n" + f + g}}, {{"a.c", "_Pragma(\"optimize=low\")\n" + g}, {"b.c", f}})));
}

TEST(pragmas_that_belong_to_one_function) {
    const std::string f = "int f(int a) { return a; }\n", g = "int g(int a) { return a + 1; }\n";
    const auto left = [&](const std::string& line) { return check({{"a.c", line + f + g}}, {{"a.c", line + g}, {"b.c", f}}); };
    const auto along = [&](const std::string& line) { return check({{"a.c", line + f + g}}, {{"a.c", g}, {"b.c", line + f}}); };
    for (const char* line : {"#pragma omp declare simd\n", "#pragma omp declare simd notinbranch\n#pragma omp declare simd inbranch\n", "#pragma acc routine seq\n", "#pragma INTERRUPT\n", "#pragma always_inline\n", "#pragma inline = forced\n",
                             "#pragma type_attribute = __interrupt\n"}) {
        EXPECT(no(left(line)));
        EXPECT(yes(along(line)));
    }
    EXPECT(mentions(left("#pragma omp declare simd notinbranch\n").differences, "function f stands under no #pragma omp declare, was under #pragma omp declare simd notinbranch"));
    EXPECT(yes(check({{"a.c", "#pragma omp declare simd\n" + f + g}}, {{"a.c", "#pragma omp declare simd\n" + f}, {"b.c", g}})));
    // the name says which one, and the line can stand anywhere in the file
    for (const char* line : {"#pragma weak f\n", "#pragma weak old_f = f\n", "#pragma alloc_text(PAGE, e, f)\n", "#pragma init (f)\n", "#pragma acc routine(f) seq\n", "#pragma INTERRUPT(f, IRQ)\n", "#pragma CODE_SECTION(f, \".fast\")\n"}) {
        EXPECT(no(left(line)));
        EXPECT(yes(along(line)));
        EXPECT(no(check({{"a.c", f + g + line}}, {{"a.c", g + line}, {"b.c", f}})));
        EXPECT(yes(check({{"a.c", f + g + line}}, {{"a.c", f + line}, {"b.c", g}})));
    }
    EXPECT(mentions(left("#pragma weak f\n").differences, "function f stands under no #pragma weak, was under #pragma weak f"));
    EXPECT(no(check({{"a.c", "#pragma alloc_text(PAGE, f, g)\n" + f + g}}, {{"a.c", "#pragma alloc_text(PAGE, g)\n" + g}, {"b.c", "#pragma alloc_text(PAGE, f)\n" + f}})));  // the lines themselves differ
    EXPECT(!mentions(check({{"a.c", "#pragma alloc_text(PAGE, f, g)\n" + f + g}}, {{"a.c", "#pragma alloc_text(PAGE, g)\n" + g}, {"b.c", "#pragma alloc_text(PAGE, f)\n" + f}}).differences, "stands under"));
    // and some hold from their line on
    const std::pair<std::string, std::string> states[] = {{"#pragma managed(push, off)\n", "#pragma managed(pop)\n"}, {"#pragma unmanaged\n", "#pragma managed\n"}, {"#pragma omp declare target\n", "#pragma omp end declare target\n"},
                                                          {"#pragma omp begin declare target device_type(any)\n", "#pragma omp end declare target\n"}, {"#pragma fenv_access (on)\n", "#pragma fenv_access (off)\n"}, {"#pragma fp_contract (off)\n", "#pragma fp_contract (on)\n"}};
    for (const auto& [on, off] : states) {
        EXPECT(no(check({{"a.c", on + f + g + off}}, {{"a.c", on + f + off}, {"b.c", g}})));
        EXPECT(yes(check({{"a.c", on + f + off + g}}, {{"a.c", on + f + off}, {"b.c", g}})));
    }
}

TEST(a_push_with_a_name) {
    const std::string s = "struct S { char a; int b; };\n", t = "struct T { char a; int b; };\n";
    // the name says nothing about the layout
    EXPECT(yes(check({{"a.h", "#pragma pack(push, before)\n" + s + "#pragma pack(pop, before)\n" + t}}, {{"a.h", "#pragma pack(push, before)\n#pragma pack(pop, before)\n" + t}, {"b.h", s}})));
    EXPECT(no(check({{"a.h", "#pragma pack(push, before, 1)\n" + s + "#pragma pack(pop, before)\n" + t}}, {{"a.h", "#pragma pack(push, before, 1)\n#pragma pack(pop, before)\n" + t}, {"b.h", s}})));
    EXPECT(no(check({{"a.h", "#pragma pack(push, ALIGNMENT)\n" + s + "#pragma pack(pop)\n" + t}}, {{"a.h", "#pragma pack(push, ALIGNMENT)\n#pragma pack(pop)\n" + t}, {"b.h", s}})));
    EXPECT(yes(check({{"a.h", "#pragma pack(1)\n" + s + "#pragma pack(0)\n" + t}}, {{"a.h", "#pragma pack(1)\n" + s + "#pragma pack(0)\n"}, {"b.h", t}})));
    EXPECT(yes(check({{"a.h", "#pragma pack(__push, 1)\n" + s + "#pragma pack(__pop)\n" + t}}, {{"a.h", "#pragma pack(__push, 1)\n" + s + "#pragma pack(__pop)\n"}, {"b.h", t}})));
}

TEST(pragmas_about_objects_strings_and_layout) {
    const auto left = [](const std::string& on, const std::string& a, const std::string& b, const std::string& off = "") { return check({{"a.cpp", on + a + b + off}}, {{"a.cpp", on + a + off}, {"b.cpp", b}}); };
    const std::string f = "int f() { return 1; }\n";
    // init_seg says when objects are made
    const std::string first = "#pragma init_seg(lib)\n";
    for (const std::string object : {"Log log;\n", "static Log log(\"x\");\n", "Log log = make();\n", "Log Log::one;\n", "std::string name = \"x\";\n"}) EXPECT(no(left(first, f, object)));
    EXPECT(mentions(left(first, f, "Log log;\n").differences, "stands under no #pragma init_seg, was under #pragma init_seg lib"));
    for (const std::string plain : {"int g() { return 2; }\n", "int n = 1;\n", "extern Log log;\n", "constexpr int n = max(1, 2);\n", "const char* s = \"x\";\n", "struct S { Log log; };\n"}) EXPECT(yes(left(first, f, plain)));
    // execution_character_set changes strings with other characters than ASCII
    const std::string utf8 = "#pragma execution_character_set(\"utf-8\")\n";
    for (const std::string text : {"const char* s = \"\xc3\xa4\";\n", "const char* g() { return \"\\u00e4\"; }\n", "int g() { return '\xc3\xa4'; }\n"}) {
        EXPECT(no(left(utf8, f, text)));
        EXPECT(yes(left("#pragma execution_character_set(push, \"utf-8\")\n#pragma execution_character_set(pop)\n", f, text)));
    }
    for (const std::string text : {"const char* s = \"a\";\n", "const wchar_t* s = L\"\xc3\xa4\";\n", "const char8_t* s = u8\"\xc3\xa4\";\n"}) EXPECT(yes(left(utf8, f, text)));
    // options align is another way to write pack
    const std::string packed = "#pragma options align=packed\n", reset = "#pragma options align=reset\n", s = "struct S { char a; int b; };\n", t = "struct T { char a; int b; };\n";
    EXPECT(no(left(packed, s, t, reset)));
    EXPECT(no(left("#pragma options align = mac68k\n", s, t, "#pragma options align= reset\n")));
    EXPECT(yes(left(packed + s + reset, f, t)));
    EXPECT(yes(left(packed, s, f, reset)));
}

TEST(a_header_leaves_a_pragma_open) {
    const std::string s = "struct S { char a; int b; };\n", t = "struct T { char c; int d; };\n", f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const std::string on = "#include \"on.h\"\n", off = "#include \"off.h\"\n";
    const Files pack = {{"on.h", "#pragma pack(push, 1)\n"}, {"off.h", "#pragma pack(pop)\n"}};
    const Report r = check({{"a.h", on + s + t + off}}, {{"a.h", on + s + off}, {"b.h", t}}, false, pack);
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "class T stands under no #pragma pack, was under #pragma pack 1 from on.h"));
    EXPECT(yes(check({{"a.h", on + s + off + t}}, {{"a.h", on + s + off}, {"b.h", t}}, false, pack)));
    EXPECT(yes(check({{"a.h", on + s + t + off}}, {{"a.h", on + s + off}, {"b.h", on + t + off}}, false, pack)));
    EXPECT(no(check({{"a.h", on + s + off + t}}, {{"a.h", on + s + off}, {"b.h", on + t + off}}, false, pack)));
    // a second pair around the class in a file that has one
    EXPECT(yes(check({{"a.h", on + s + t + off}, {"b.h", on + "struct U { char u; };\n" + off}}, {{"a.h", on + s + off}, {"b.h", on + "struct U { char u; };\n" + off + on + t + off}}, false, pack)));
    EXPECT(no(check({{"a.h", on + s + off + t}, {"b.h", on + "struct U { char u; };\n" + off}}, {{"a.h", on + s + off}, {"b.h", on + "struct U { char u; };\n" + off + on + t + off}}, false, pack)));
    // the same state, written in another way
    EXPECT(yes(check({{"a.h", on + s + t + off}, {"b.h", "#pragma pack(push, 1)\nstruct U;\n#pragma pack(pop)\n"}}, {{"a.h", on + s + off}, {"b.h", "#pragma pack(push, 1)\nstruct U;\n" + t + "#pragma pack(pop)\n"}}, false, pack)));
    // without push, and with a guard
    const Files open = {{"on.h", "#ifndef ON_H\n#define ON_H\n#pragma pack(1)\n#endif\n"}};
    EXPECT(no(check({{"a.h", on + s + t}}, {{"a.h", on + s}, {"b.h", t}}, false, open)));
    EXPECT(yes(check({{"a.h", s + on + t}}, {{"a.h", on + t}, {"b.h", s}}, false, open)));
    // a header that closes what it opens says nothing
    for (const std::string text : {"#pragma pack(push, 1)\nstruct X { char a; };\n#pragma pack(pop)\n", "#pragma pack(1)\nstruct X { char a; };\n#pragma pack()\n",
                                   "#ifdef W\n#pragma pack(push, 1)\n#endif\nstruct X { char a; };\n#ifdef W\n#pragma pack(pop)\n#endif\n"})
        EXPECT(yes(check({{"a.h", on + s + t}}, {{"a.h", on + s}, {"b.h", t}}, false, {{"on.h", text}})));
    // one header for both ends: a macro decides what it does, so nobody can tell
    EXPECT(yes(check({{"a.h", on + s + t}}, {{"a.h", on + s}, {"b.h", t}}, false, {{"on.h", "#ifdef PACK_IT\n#pragma pack(push, 1)\n#else\n#pragma pack(pop)\n#endif\n"}})));
    // two files with this name, and only one leaves something. The one next to the file is meant
    EXPECT(yes(check({{"a.h", "#include <on.h>\n" + s + t}}, {{"a.h", "#include <on.h>\n" + s}, {"b.h", t}}, false, {{"x/on.h", "#pragma pack(1)\n"}, {"y/on.h", "int y;\n"}})));
    EXPECT(no(check({{"x/a.h", on + s + t}}, {{"x/a.h", on + s}, {"x/b.h", t}}, false, {{"x/on.h", "#pragma pack(1)\n"}, {"y/on.h", "int y;\n"}})));
    // an #include between the class and its semicolon
    const Files inside = {{"on.h", "#pragma pack(push, 1)\n"}, {"off.h", "#pragma pack(pop)\n"}};
    EXPECT(yes(check({{"a.h", on + "struct S { char a; int b; }\n" + off + ";\n" + t}}, {{"a.h", on + "struct S { char a; int b; }\n" + off + ";\n"}, {"b.h", t}}, false, inside)));
    // the header itself changes
    EXPECT(no(check({{"a.h", on + s}, {"on.h", "#pragma pack(push, 1)\n" + t}}, {{"a.h", on + s}, {"on.h", t + "#pragma pack(push, 1)\n"}})));
    // the new file may get the same header through another one, but on.h can be two files there
    const Files way = {{"on.h", "#pragma once\n#pragma pack(1)\n"}, {"x/on.h", "int x;\n"}, {"way.h", "#pragma once\n#include <on.h>\n"}};
    const Report through = check({{"a.h", on + s + t}, {"b.h", "#include \"way.h\"\n"}}, {{"a.h", on + s}, {"b.h", "#include \"way.h\"\n" + t}}, false, way);
    EXPECT(yes(through));
    EXPECT(mentions(through.notes, "b.h can get that header through another one"));
    EXPECT(yes(check({{"b.h", on + s}, {"a.h", "#include \"way.h\"\n" + t}}, {{"b.h", on + s + t}, {"a.h", "#include \"way.h\"\n"}}, false, way)));
    // options of functions add up
    const std::pair<const char*, const char*> states[] = {{"#pragma GCC push_options\n#pragma GCC optimize(\"O3\")\n", "#pragma GCC pop_options\n"},
                                                          {"#pragma GCC visibility push(hidden)\n", "#pragma GCC visibility pop\n"},
                                                          {"#pragma optimize(\"\", off)\n", "#pragma optimize(\"\", on)\n"},
                                                          {"#pragma clang attribute push(__attribute__((annotate(\"x\"))), apply_to = function)\n", "#pragma clang attribute pop\n"}};
    for (const auto& [push, pop] : states) {
        const Files both = {{"on.h", push}, {"off.h", pop}};
        EXPECT(no(check({{"a.c", on + f + g + off}}, {{"a.c", on + f + off}, {"b.c", g}}, false, both)));
        EXPECT(yes(check({{"a.c", on + f + off + g}}, {{"a.c", on + f + off}, {"b.c", g}}, false, both)));
        EXPECT(yes(check({{"a.c", push + f + g + pop}, {"b.c", on + off}}, {{"a.c", push + f + pop}, {"b.c", on + g + off}}, false, both)));
    }
}

TEST(a_header_between_two_pragma_lines) {
    const std::string guard = "#pragma once\n", s = "struct S { char a; int b; };\n", t = "struct T { char a; int b; };\n";
    const std::string push = "#pragma pack(push, 1)\n", pop = "#pragma pack(pop)\n", types = "#include \"types.h\"\n", moved = "#include \"moved.h\"\n";
    const Files before = {{"types.h", guard + s + t}}, after = {{"types.h", guard + s}, {"moved.h", guard + t}};
    // T is packed only while it stands in types.h
    for (const Files& around : {Files{{"a.c", push + types + pop}, {"b.c", moved}}, Files{{"a.c", "#include \"on.h\"\n" + types + "#include \"off.h\"\n"}, {"on.h", push}, {"off.h", pop}, {"b.c", moved}},
                                Files{{"a.h", push + "#include \"middle.h\"\n" + pop}, {"middle.h", types}, {"b.c", moved}}}) {
        const Report r = check(before, after, false, around);
        EXPECT(no(r));
        EXPECT(mentions(r.differences, "class T stands under no #pragma pack, was under #pragma pack 1 from a."));
        EXPECT(mentions(r.differences, ", which includes types.h"));
    }
    // both headers stand between the lines, or types.h includes the new one
    EXPECT(yes(check(before, after, false, {{"a.c", push + types + moved + pop}})));
    EXPECT(yes(check(before, {{"types.h", guard + moved + s}, {"moved.h", guard + t}}, false, {{"a.c", push + types + pop}})));
    // nobody has such a line, or it ends before the #include
    EXPECT(yes(check(before, after, false, {{"a.c", push + "int a;\n" + pop + types}, {"b.c", moved}})));
    // some files have it and others do not
    const Report some = check(before, after, false, {{"a.c", push + types + pop}, {"b.c", types}, {"c.c", moved}});
    EXPECT(yes(some));
    EXPECT(some.notes.empty());
    const Report other = check({{"a.c", push + s + t + pop}}, {{"a.c", push + s + moved + pop}, {"moved.h", guard + t}}, false, {{"b.c", moved}});
    EXPECT(yes(other));
    EXPECT(mentions(other.notes, "Some of the files that include moved.h have such a line, and others do not"));
    // under an #if it is a note
    const Report maybe = check(before, after, false, {{"a.c", "#ifdef _MSC_VER\n" + push + "#endif\n" + types + "#ifdef _MSC_VER\n" + pop + "#endif\n"}, {"b.c", moved}});
    EXPECT(yes(maybe));
    EXPECT(mentions(maybe.notes, "was under #pragma pack 1 under '#ifdef _MSC_VER' from a.c, which includes types.h"));
}

TEST(code_goes_to_a_header_between_the_same_lines) {
    const std::string guard = "#pragma once\n", s = "struct S { char a; int b; };\n", t = "struct T { char a; int b; };\n";
    const std::string push = "#pragma pack(push, 1)\n", pop = "#pragma pack(pop)\n", moved = "#include \"moved.h\"\n";
    EXPECT(yes(check({{"a.h", push + s + t + pop}}, {{"a.h", push + s + moved + pop}, {"moved.h", guard + t}})));
    EXPECT(no(check({{"a.h", push + s + t + pop}}, {{"a.h", push + s + pop + moved}, {"moved.h", guard + t}})));
    EXPECT(no(check({{"a.h", push + s + pop + t}}, {{"a.h", push + s + moved + pop}, {"moved.h", guard + t}})));
    // its own lines come after the ones around it
    EXPECT(yes(check({{"a.h", push + s + pop + "#pragma pack(push, 2)\n" + t + pop}}, {{"a.h", push + s + moved + pop}, {"moved.h", guard + "#pragma pack(push, 2)\n" + t + pop}})));
    const std::string hide = "#pragma GCC visibility push(hidden)\n", show = "#pragma GCC visibility pop\n", f = "int f();\n", g = "int g();\n";
    EXPECT(yes(check({{"a.h", hide + f + g + show}}, {{"a.h", hide + f + moved + show}, {"moved.h", guard + g}})));
    EXPECT(no(check({{"a.h", hide + f + g + show}}, {{"a.h", hide + f + show + moved}, {"moved.h", guard + g}})));
    const std::string fast = "#pragma GCC push_options\n#pragma GCC optimize(\"O3\")\n", end = "#pragma GCC pop_options\n", h = "int h() { return 1; }\n", k = "int k() { return 2; }\n";
    EXPECT(yes(check({{"a.h", fast + h + k + end}}, {{"a.h", fast + h + moved + end}, {"moved.h", guard + k}})));
    EXPECT(no(check({{"a.h", fast + h + k + end}}, {{"a.h", fast + h + end + moved}, {"moved.h", guard + k}})));
}

TEST(an_include_leaves_the_lines_around_it) {
    const std::string s = "struct S { char a; int b; };\n", push = "#pragma pack(push, 1)\n", pop = "#pragma pack(pop)\n", types = "#include \"types.h\"\n";
    const Files unchanged = {{"types.h", "#pragma once\nstruct T { char a; int b; };\n"}};
    const Report r = check({{"a.h", push + types + s + pop}}, {{"a.h", types + push + s + pop}}, false, unchanged);
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "stands under no #pragma pack, was under #pragma pack 1"));
    EXPECT(no(check({{"a.h", types + push + s + pop}}, {{"a.h", push + types + s + pop}}, false, unchanged)));
    EXPECT(yes(check({{"a.h", push + types + s + pop}}, {{"a.h", push + s + types + pop}}, false, unchanged)));
    // a header without a class does not care, and a new one or one under an #if is something else
    EXPECT(yes(check({{"a.h", push + types + s + pop}}, {{"a.h", types + push + s + pop}}, false, {{"types.h", "#pragma once\nint f();\n"}})));
    EXPECT(no(check({{"a.h", "#include \"on.h\"\n" + types + s + pop}}, {{"a.h", types + "#include \"on.h\"\n" + s + pop}}, false, {{"types.h", unchanged.at("types.h")}, {"on.h", push}})));
    const Report maybe = check({{"a.h", "#include \"on.h\"\n" + types + s}}, {{"a.h", types + "#include \"on.h\"\n" + s}}, false, {{"types.h", unchanged.at("types.h")}, {"on.h", "#include \"far.h\"\n"}, {"far.h", "#pragma once\n#ifdef _MSC_VER\n#pragma pack(1)\n#endif\n"}});
    EXPECT(yes(maybe));
    EXPECT(mentions(maybe.notes, "stands under no #pragma pack, was under #pragma pack 1 under '#ifdef _MSC_VER' from far.h through on.h"));
    const Report other = check({{"a.c", push + types + s + pop + "int f() { return 1; }\nint g() { return 1; }\n"}}, {{"a.c", push + types + s + pop + "int f() { return 1; }\n"}, {"b.c", types + "int g() { return 1; }\n"}}, false, unchanged);
    EXPECT(yes(other));
}

TEST(a_header_that_did_not_change_leaves_the_lines) {
    const std::string s = "struct S { char a; int b; };\n", push = "#pragma pack(push, 1)\n", pop = "#pragma pack(pop)\n", types = "#include \"types.h\"\n", more = "#include \"more.h\"\n";
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", once = "#pragma once\n";
    const Files before = {{"types.h", once + more + s}, {"b.c", f}}, after = {{"types.h", once + s}, {"b.c", more + f}};
    const Files around = {{"a.c", push + types + pop}, {"more.h", once + "struct T { char a; int b; };\n"}};
    const Report r = check(before, after, false, around);
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "more.h did not change, but it stands under no #pragma pack, was under #pragma pack 1 from a.c"));
    EXPECT(mentions(check(after, before, false, around).differences, "more.h did not change, but it stands under #pragma pack 1 from a.c, was under no #pragma pack"));
    // over one more header, and with a macro for the line that no changed file has
    EXPECT(no(check(before, after, false, {{"a.c", push + types + pop}, {"more.h", "#include \"deep.h\"\n"}, {"deep.h", once + "struct T { char a; int b; };\n"}})));
    EXPECT(no(check(before, after, false, {{"pack.h", "#define PACK_BEGIN _Pragma(\"pack(push, 1)\")\n#define PACK_END _Pragma(\"pack(pop)\")\n"}, {"a.c", "#include \"pack.h\"\nPACK_BEGIN\n" + types + "PACK_END\n"}, {"more.h", around.at("more.h")}})));
    // the line around types.h goes away, and types.h has no class itself
    const Files outer = {{"types.h", once + more}, {"more.h", around.at("more.h")}};
    EXPECT(no(check({{"a.c", push + types + pop + f + g}}, {{"a.c", types + f}, {"b.c", g}}, false, outer)));
    EXPECT(yes(check({{"a.c", push + types + pop + f + g}}, {{"a.c", push + types + pop + f}, {"b.c", g}}, false, outer)));
    // the lines themselves come or go, and nothing else in the repository has one
    const Report off = check({{"a.c", push + types + pop + f + g}}, {{"a.c", types + f}, {"b.c", g}}, false, outer);
    EXPECT(mentions(off.differences, "types.h did not change") || mentions(off.differences, "more.h did not change, but it stands under no #pragma pack, was under #pragma pack 1"));
    EXPECT(mentions(check({{"a.c", types + f + g}}, {{"a.c", push + types + pop + f}, {"b.c", g}}, false, outer).differences, "more.h did not change, but it stands under #pragma pack 1 from a.c, was under no #pragma pack"));
    // more.h has such lines itself
    const std::string own = "struct T { char a; int b; };\n", pack = "#define PACK_BEGIN _Pragma(\"pack(push, 1)\")\n#define PACK_END _Pragma(\"pack(pop)\")\n";
    EXPECT(yes(check(before, after, false, {{"a.c", push + types + pop}, {"more.h", once + push + own + pop}})));
    EXPECT(yes(check(before, after, false, {{"a.c", push + types + pop}, {"pack.h", pack}, {"more.h", once + "#include \"pack.h\"\nPACK_BEGIN\n" + own + "PACK_END\n"}})));
    EXPECT(yes(check(before, after, false, {{"a.c", push + types + pop}, {"on.h", push}, {"off.h", pop}, {"more.h", once + "#include \"on.h\"\n" + own + "#include \"off.h\"\n"}})));
    EXPECT(yes(check(before, after, false, {{"a.c", push + types + pop}, {"more.h", once + "#ifdef A\n" + push + own + pop + "#endif\n"}})));
    EXPECT(no(check(before, after, false, {{"a.c", push + types + pop}, {"more.h", once + "#ifdef A\n#pragma pack(push, 2)\n#endif\n" + own + "#ifdef A\n" + pop + "#endif\n"}})));
    // a build step writes more.h
    EXPECT(yes(check(before, after, false, {{"a.c", push + types + pop}, {"more.h.in", once + "int t();\n"}})));
    // b.c has the same line, nothing in the header cares, or others include it too
    EXPECT(yes(check(before, after, false, {{"a.c", push + types + pop}, {"more.h", once + "int t();\n"}})));
    EXPECT(yes(check(before, {{"types.h", once + s}, {"b.c", more + f}}, false, {{"a.c", push + types + pop}, {"more.h", around.at("more.h")}, {"c.c", more}})));
    EXPECT(yes(check(before, {{"types.h", once + s}, {"a2.h", once + more + f}}, false, {{"a.c", push + types + "#include \"a2.h\"\n" + pop}, {"more.h", around.at("more.h")}})));
    EXPECT(yes(check(before, after, false, {{"a.c", types}, {"more.h", around.at("more.h")}})));
    // under an #if it is a note
    const Report maybe = check(before, after, false, {{"a.c", "#ifdef _MSC_VER\n" + push + "#endif\n" + types + "#ifdef _MSC_VER\n" + pop + "#endif\n"}, {"more.h", around.at("more.h")}});
    EXPECT(yes(maybe));
    EXPECT(mentions(maybe.notes, "more.h did not change, but it stands under no #pragma pack, was under #pragma pack 1 under '#ifdef _MSC_VER' from a.c"));
    // under an #if on both sides, only another one
    const auto under = [&](const std::string& condition, const std::string& include) { return "#ifdef " + condition + "\n" + push + "#endif\n" + include + "#ifdef " + condition + "\n" + pop + "#endif\n"; };
    const Report both = check(before, {{"types.h", once + s}, {"b.h", once + more + f}}, false, {{"a.c", under("A", types)}, {"c.c", under("B", "#include \"b.h\"\n")}, {"more.h", around.at("more.h")}});
    EXPECT(!mentions(both.notes, "more.h did not change"));
}

TEST(a_long_list_of_conditions_is_cut) {
    std::string many;
    for (int i = 0; i < 40; ++i) many += "#ifdef COMPILER_" + std::to_string(i) + "\n";
    const std::string s = "struct S { char a; int b; };\n", t = "struct T { char a; int b; };\n", ends = [] { std::string all; for (int i = 0; i < 40; ++i) all += "#endif\n"; return all; }();
    const auto packed = [&](const std::string& last) { return many + "#ifdef " + last + "\n#pragma pack(1)\n#endif\n" + ends; };
    const Report r = check({{"a.h", packed("X") + s + t}}, {{"a.h", packed("X") + s}, {"b.h", packed("Y") + t}});
    EXPECT(no(r));
    for (const rsmo::Finding& x : r.differences) EXPECT(x.title.size() < 600);
    EXPECT(mentions(r.differences, "#ifdef Y"));
    EXPECT(mentions(r.differences, "#ifdef X"));
}

TEST(equal_macro_lines_in_files_with_new_paths) {
    const std::string line = "FORWARD(a, B)\n", f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    EXPECT(yes(check({{"m/a.cpp", line + f}, {"t/b.cpp", line + g}}, {{"n/z.cpp", line + f}, {"n/b.cpp", line + g}})));
    EXPECT(yes(check({{"m/a.cpp", line + f}, {"t/b.cpp", line + g}}, {{"n/c.cpp", line + g}, {"n/z.cpp", line + f}})));
    EXPECT(no(check({{"m/a.cpp", line + f}, {"t/b.cpp", line + g}}, {{"n/c.cpp", line + "int h;\n" + g}, {"n/z.cpp", line + f}})));
    EXPECT(no(check({{"m/a.cpp", line + f}, {"t/b.cpp", "#if A\n" + line + "#endif\n" + g}}, {{"n/c.cpp", line + g}, {"n/z.cpp", "#if A\n" + line + "#endif\n" + f}})));
}

TEST(a_new_include_of_a_source_file) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", line = "#include \"x.c\"\n";
    const Files x = {{"x.c", "int x() { return 3; }\n"}, {"x.h", "int x();\n"}};
    const Report r = check({{"a.c", f + g}, {"t.c", "#include \"x.h\"\nint t;\n"}}, {{"a.c", f}, {"b.c", g}, {"t.c", line + "int t;\n"}}, false, x);
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "'#include \"x.c\"' is new and brings the code of a file that did not change"));
    EXPECT(no(check({{"a.c", f + g}}, {{"a.c", f}, {"b.c", line + g}}, false, x)));
    // the old file had it, or the code in it moved
    EXPECT(yes(check({{"a.c", line + f + g}}, {{"a.c", line + f}, {"b.c", line + g}}, false, x)));
    EXPECT(yes(check({{"a.c", f + g}}, {{"a.c", "#include \"b.c\"\n" + f}, {"b.c", g}})));
    // Qt writes this one from w.h
    const Report moc = check({{"a.c", f + g}, {"w.cpp", "int w;\n"}}, {{"a.c", f}, {"b.c", g}, {"w.cpp", "int w;\n#include \"moc_w.cpp\"\n"}}, false, {{"w.h", "int q();\n"}});
    EXPECT(!mentions(moc.differences, "brings the code"));
}

TEST(a_backslash_and_a_slash_in_an_include) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const Files here = {{"common/x.h", "int x;\n"}};
    for (const std::string name : {"common//x.h", "common\\/x.h", "common\\\\x.h"}) EXPECT(yes(check({{"a.c", f + g}}, {{"a.c", f}, {"b.c", "#include \"" + name + "\"\n" + g}}, false, here)));
    EXPECT(no(check({{"a.c", f + g}}, {{"a.c", f}, {"b.c", "#include \"common//y.h\"\n" + g}}, false, here)));
}

TEST(cpp_modules) {
    const std::string line = "import parts;\n", f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    EXPECT(yes(check({{"a.hpp", line + f + g}}, {{"a.hpp", line + f}, {"b.hpp", line + g}})));
    EXPECT(no(check({{"a.hpp", line + f + g}}, {{"a.hpp", line + f}, {"b.hpp", "import other;\n" + g}})));
    EXPECT(no(check({{"a.hpp", f + g}}, {{"a.hpp", f}, {"b.hpp", line + g}})));
    EXPECT(no(check({{"a.cpp", "struct S {\nimport parts;\n};\n"}}, {{"a.cpp", "struct S {\nimport parts;\nimport parts;\n};\n"}})));
}

TEST(a_written_header_in_a_directory_with_a_new_name) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", h = "int h() { return 3; }\n";
    const Files before = {{"src/a.c", f}, {"src/b.c", g}, {"pub/c.c", "#include \"../src/conf.h\"\n" + h}};
    const Report r = check(before, {{"lib/a.c", f}, {"lib/b.c", g}, {"pub/c.c", "#include \"../lib/conf.h\"\n" + h}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "Neither is in the repository"));
    EXPECT(no(check(before, {{"lib/a.c", f}, {"src/b.c", g}, {"pub/c.c", "#include \"../lib/conf.h\"\n" + h}})));
    EXPECT(no(check(before, {{"lib/a.c", f}, {"lib/b.c", g}, {"pub/c.c", "#include \"../lib/other.h\"\n" + h}})));
    EXPECT(no(check(before, {{"lib/a.c", f}, {"lib/b.c", g}, {"pub/c.c", "#include \"../more/conf.h\"\n" + h}})));
}

TEST(macros_around_an_include_in_a_file_that_did_not_change) {
    const std::string s = "struct S { char a; int b; };\n", t = "struct T { char a; int b; };\n", once = "#pragma once\n";
    const std::string pack = "#define PACK_BEGIN _Pragma(\"pack(push, 1)\")\n#define PACK_END _Pragma(\"pack(pop)\")\n";
    const std::string user = "#include \"pack.h\"\nPACK_BEGIN\n#include \"types.h\"\nPACK_END\n";
    const Files before = {{"types.h", once + s + t}}, after = {{"types.h", once + s}, {"moved.h", once + t}};
    const Report r = check(before, after, false, {{"pack.h", pack}, {"a.c", user}, {"b.c", "#include \"moved.h\"\n"}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "class T stands under no #pragma pack, was under #pragma pack 1 from a.c, which includes types.h"));
    EXPECT(yes(check(before, after, false, {{"pack.h", pack}, {"a.c", "#include \"pack.h\"\nPACK_BEGIN\n#include \"types.h\"\n#include \"moved.h\"\nPACK_END\n"}})));
    // macros that only switch warnings
    const std::string quiet = "#define PACK_BEGIN _Pragma(\"GCC diagnostic push\")\n#define PACK_END _Pragma(\"GCC diagnostic pop\")\n";
    EXPECT(yes(check(before, after, false, {{"pack.h", quiet}, {"a.c", user}, {"b.c", "#include \"moved.h\"\n"}})));
}

TEST(a_file_that_is_included_twice_gets_a_new_name) {
    const std::string part = "int NAME(f)() { return WIDTH; }\n", line = "#include \"part.h\"\n", now = "#include \"piece.h\"\n";
    const auto user = [](const std::string& include) { return "#define NAME(x) x##8\n#define WIDTH 8\n" + include + "#undef NAME\n#undef WIDTH\n#define NAME(x) x##16\n#define WIDTH 16\n" + include; };
    const Report r = check({{"part.h", part}, {"a.c", user(line)}}, {{"piece.h", part}, {"a.c", user(now)}});
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "'#include \"part.h\"' is now '#include \"piece.h\"'"));
    EXPECT(yes(check({{"part.h", part}, {"x/a.c", user(line)}}, {{"y/piece.h", part}, {"x/a.c", user("#include \"../y/piece.h\"\n")}})));
    // one more, one less, another file, or a file that changed as well
    EXPECT(no(check({{"part.h", part}, {"a.c", user(line)}}, {{"piece.h", part}, {"a.c", user(now) + now}})));
    EXPECT(no(check({{"part.h", part}, {"a.c", user(line)}}, {{"piece.h", part}, {"a.c", user("#include \"other.h\"\n")}})));
    EXPECT(no(check({{"part.h", part}, {"a.c", user(line)}}, {{"piece.h", "int NAME(f)() { return WIDTH + 1; }\n"}, {"a.c", user(now)}})));
    // a list inside of an enum
    const std::string list = "ENTRY(a)\nENTRY(b)\n";
    const auto names = [](const std::string& include) { return "enum E {\n#define ENTRY(x) x,\n" + include + "#undef ENTRY\n  last };\nconst char* all[] = {\n#define ENTRY(x) #x,\n" + include + "#undef ENTRY\n};\n"; };
    EXPECT(yes(check({{"list.inc", list}, {"a.c", names("#include \"list.inc\"\n")}}, {{"entries.inc", list}, {"a.c", names("#include \"entries.inc\"\n")}})));
    EXPECT(no(check({{"list.inc", list}, {"a.c", names("#include \"list.inc\"\n")}}, {{"entries.inc", list + "ENTRY(c)\n"}, {"a.c", names("#include \"entries.inc\"\n")}})));
    EXPECT(no(check({{"list.inc", list}, {"a.c", names("#include \"list.inc\"\n")}}, {{"entries.inc", list}, {"a.c", names("#include \"other.inc\"\n")}}, false, {{"other.inc", "ENTRY(a)\n"}})));
}

TEST(a_copied_header_gets_a_new_name) {
    const std::string x = "int x;\n", a = "int a() { return 1; }\n";
    // the build copies src/deep/part.h to lib/
    EXPECT(yes(check({{"src/deep/part.h", x}, {"src/a.h", "#include <lib/part.h>\n" + a}}, {{"src/deep/piece.h", x}, {"src/a.h", "#include <lib/piece.h>\n" + a}})));
    EXPECT(no(check({{"src/deep/part.h", x}, {"src/a.h", "#include <lib/part.h>\n" + a}}, {{"src/deep/piece.h", x}, {"src/a.h", "#include <other/piece.h>\n" + a}})));
    EXPECT(no(check({{"src/deep/part.h", x}, {"src/a.h", "#include <lib/part.h>\n" + a}}, {{"src/deep/piece.h", x}, {"src/a.h", "#include <lib/piece.h>\n" + a}}, false, {{"src/part.h", "int y;\n"}})));
}

TEST(a_new_include_of_a_copied_header) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", line = "#include <lib/part.h>\n", known = "#include <lib/known.h>\n";
    const Files one = {{"src/deep/part.h", "#pragma once\nint x;\n"}, {"src/known.h", "#pragma once\nint y;\n"}};
    EXPECT(no(check({{"a.c", f + g}}, {{"a.c", f}, {"b.c", line + g}}, false, one)));  // nothing says that lib/ is a copy
    EXPECT(yes(check({{"a.c", f + g}, {"c.h", "int c;\n"}}, {{"a.c", f}, {"b.c", g}, {"c.h", "#include \"config.h\"\nint c;\n"}}, false, {{"config.h.in", "#undef X\n"}})));
    const Report r = check({{"a.c", known + f + g}, {"c.h", "int c;\n"}}, {{"a.c", known + f}, {"b.c", line + g}, {"c.h", line + "int c;\n"}}, false, one);
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "'#include <lib/part.h>' was in none of the old files, what it brings is not checked"));
    EXPECT(no(check({{"a.c", known + f + g}}, {{"a.c", known + f}, {"b.c", line + g}}, false, {{"src/known.h", "int z;\n"}, {"src/deep/part.h", "int x;\n"}, {"src/other/part.h", "int y;\n"}})));
    EXPECT(no(check({{"a.c", known + f + g}}, {{"a.c", known + f}, {"b.c", "#include <lib/none.h>\n" + g}}, false, one)));
}

TEST(a_check_in_front_of_an_include_guard) {
    const std::string s = "struct S { int a; };\n";
    const std::string through = "#if !defined(INSIDE_LIB) && !defined(BUILDS_LIB)\n#error \"include lib.h\"\n#endif\n";
    const auto guard = [&](const std::string& name) { return "#ifndef " + name + "\n#define " + name + "\n" + s + "#endif\n"; };
    EXPECT(yes(check({{"sort.h", through + guard("OLD_NAME_H")}}, {{"strcmp.h", through + guard("NEW_NAME_H")}})));
    EXPECT(no(check({{"sort.h", through + guard("OLD_NAME_H")}}, {{"strcmp.h", guard("NEW_NAME_H")}})));
    EXPECT(no(check({{"sort.h", "int x;\n" + guard("HAVE_S")}}, {{"sort.h", "int x;\n" + guard("HAVE_T")}})));
}

TEST(words_behind_an_include) {
    const std::string f = "int f(void) { return 1; }\n", g = "int g(void) { return 2; }\n";
    EXPECT(yes(check({{"a.c", "#include \"x.h\"\n" + f + g}}, {{"a.c", "#include \"x.h\"\n" + f}, {"b.c", "#include \"d/x.h\"\"\n" + g}}, false, {{"d/x.h", "int x;\n"}})));
    EXPECT(yes(check({{"a.c", "#include \"x.h\" for S\n" + f + g}}, {{"a.c", "#include \"x.h\" for S\n" + f}, {"b.c", "#include \"x.h\" for T\n" + g}}, false, {{"x.h", "struct S; struct T;\n"}})));
    EXPECT(yes(check({{"q/a.h", "class A { Q_OBJECT };\n"}, {"q/a.cpp", "#include \"a_moc.cpp\"\n" + f}}, {{"q/b.h", "class A { Q_OBJECT };\n"}, {"q/b.cpp", "#include \"b_moc.cpp\"\n" + f}})));
    EXPECT(no(check({{"q/a.h", "class A { Q_OBJECT };\n"}, {"q/a.cpp", "#include \"a_moc.cpp\"\n" + f}}, {{"q/b.h", "class A { Q_OBJECT };\n"}, {"q/b.cpp", "#include \"c_moc.cpp\"\n" + f}})));
}

TEST(an_include_names_a_header_that_only_includes_the_old_one) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const Files real = {{"old/x.h", "#pragma once\n#include \"../new/x.h\"\n"}, {"new/x.h", "#pragma once\nint x;\n"}};
    const auto change = [&](const std::string& was, const std::string& now, const Files& unchanged) { return check({{"a.c", was + f + g}}, {{"a.c", now + f}, {"b.c", now + g}}, false, unchanged); };
    const Report r = change("#include \"old/x.h\"\n", "#include \"new/x.h\"\n", real);
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "old/x.h has nothing but an #include of the other one"));
    EXPECT(yes(change("#include \"new/x.h\"\n", "#include \"old/x.h\"\n", real)));
    EXPECT(no(change("#include \"old/x.h\"\n", "#include \"new/x.h\"\n", {{"old/x.h", "#include \"../new/x.h\"\nint y;\n"}, {"new/x.h", "int x;\n"}})));
    EXPECT(no(change("#include \"old/x.h\"\n", "#include \"new/x.h\"\n", {{"old/x.h", "#ifdef A\n#include \"../new/x.h\"\n#endif\n"}, {"new/x.h", "int x;\n"}})));
    EXPECT(no(change("#include \"old/x.h\"\n", "#include \"new/x.h\"\n", {{"old/x.h", "#include \"../third/x.h\"\n"}, {"new/x.h", "int x;\n"}, {"third/x.h", "int x;\n"}})));
}

TEST(a_header_gets_an_open_pragma_from_another_header) {
    const std::string s = "struct S { char a; int b; };\n", t = "struct T { char c; int d; };\n", f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const std::string far = "#include \"far.h\"\n", on = "#include \"on.h\"\n";
    const Files pack = {{"on.h", "#pragma once\n#pragma pack(1)\n"}, {"way.h", "#pragma once\n" + on}, {"far.h", "#pragma once\n#include \"way.h\"\nint far();\n"}};
    const Report r = check({{"a.h", far + s + t}}, {{"a.h", far + s}, {"b.h", t}}, false, pack);
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "class T stands under no #pragma pack, was under #pragma pack 1 from on.h through far.h"));
    EXPECT(no(check({{"b.h", s}, {"c.h", t}}, {{"b.h", s}, {"c.h", far + t}}, false, pack)));
    EXPECT(yes(check({{"a.h", s + far + t}}, {{"a.h", far + t}, {"b.h", s}}, false, pack)));
    // the same header on another way
    const Report same = check({{"a.h", far + s + t}, {"b.h", on}}, {{"a.h", far + s}, {"b.h", on + t}}, false, pack);
    EXPECT(yes(same));
    EXPECT(same.notes.empty());
    // one header opens it and another one closes it, and a third one has both
    const std::string both = "#pragma once\n#include \"push.h\"\nstruct X { char x; };\n#include \"pop.h\"\n";
    EXPECT(yes(check({{"a.h", far + s + t}}, {{"a.h", far + s}, {"b.h", t}}, false, {{"push.h", "#pragma pack(push, 1)\n"}, {"pop.h", "#pragma pack(pop)\n"}, {"far.h", both}})));
    // options add up, but a header with a guard is read once
    const Files fast = {{"fast.h", "#pragma once\n#pragma GCC optimize(\"Ofast\")\n"}, {"one.h", "#include \"fast.h\"\n"}, {"two.h", "#include \"fast.h\"\n"}};
    const std::string one = "#include \"one.h\"\n", two = "#include \"two.h\"\n";
    EXPECT(yes(check({{"a.c", one + two + f + g}, {"b.c", two}}, {{"a.c", one + two + f}, {"b.c", two + g}}, false, fast)));
    EXPECT(no(check({{"a.c", one + two + f + g}, {"b.c", ""}}, {{"a.c", one + two + f}, {"b.c", g}}, false, fast)));
    // headers that include each other
    const Files ring = {{"x.h", "#pragma once\n#include \"y.h\"\n"}, {"y.h", "#pragma once\n#include \"x.h\"\n#pragma pack(1)\n"}};
    EXPECT(no(check({{"a.h", "#include \"x.h\"\n" + s + t}}, {{"a.h", "#include \"x.h\"\n" + s}, {"b.h", t}}, false, ring)));
    // under an #if and through another header it is only a note, once for all classes that go the same way
    const Files msvc = {{"on.h", "#pragma once\n#ifdef _MSC_VER\n#pragma pack(1)\n#endif\n"}, {"far.h", "#pragma once\n" + on}};
    const Report maybe = check({{"a.h", far + "int a;\n" + s + t}}, {{"a.h", far + "int a;\n"}, {"b.h", s + t}}, false, msvc);
    EXPECT(yes(maybe));
    EXPECT(mentions(maybe.notes, "was under #pragma pack 1 under '#ifdef _MSC_VER' from on.h through far.h"));
    EXPECT(!mentions(maybe.notes, "class T"));
    // also between a pair in the file itself and behind it, and once for the header
    const std::string pair = "#pragma pack(push, 4)\nstruct P { int p; };\n#pragma pack(pop)\n";
    const Report behind = check({{"a.h", far + pair + s + "int a;\n"}, {"c.h", far + t + "int c;\n"}}, {{"a.h", far + pair + "int a;\n"}, {"c.h", far + "int c;\n"}, {"b.h", s}, {"d.h", t}}, false, msvc);
    EXPECT(yes(behind));
    EXPECT(mentions(behind.notes, "class S stands under no #pragma pack"));
    EXPECT(!mentions(behind.notes, "class T stands"));
    // a header that closes it in one branch with a pop and in the other one without
    EXPECT(yes(check({{"a.h", on + s + t}}, {{"a.h", on + s}, {"b.h", t}}, false, {{"on.h", "#pragma once\n#ifdef M\n#pragma pack(1)\n#endif\nstruct X { char x; };\n#ifdef M\n#ifdef _AIX\n#pragma pack(pop)\n#else\n#pragma pack()\n#endif\n#endif\n"}})));
    EXPECT(no(check({{"a.h", on + "int a;\n" + s + t}}, {{"a.h", on + "int a;\n"}, {"b.h", s + t}}, false, msvc)));
    // xpshpack4.h is no pshpack4.h, and a copy of pshpack4.h in the repository counts once
    for (const std::string name : {"xpshpack4.h", "pshpack4.h"}) {
        const std::string four = "#include \"" + name + "\"\n", pop = "#include \"pop.h\"\n";
        EXPECT(yes(check({{"a.h", four + s + pop + t}}, {{"a.h", four + s + pop}, {"b.h", t}}, false, {{name, "#pragma pack(push, 4)\n"}, {"pop.h", "#pragma pack(pop)\n"}})));
    }
    // two headers with the name, and only one leaves something
    EXPECT(yes(check({{"a.h", far + s + t}}, {{"a.h", far + s}, {"b.h", t}}, false, {{"far.h", "#include <on.h>\n"}, {"x/on.h", "#pragma pack(1)\n"}, {"y/on.h", "int y;\n"}})));
}

TEST(includes_that_say_little) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    // a second line for a header of the language does nothing, apart from <assert.h>
    const auto twice = [&](const std::string& line) { return check({{"a.c", line + f + g}, {"b.c", line}}, {{"a.c", line + f}, {"b.c", line + line + g}}); };
    EXPECT(yes(twice("#include <utility>\n")));
    EXPECT(yes(twice("#include \"stdlib.h\"\n")));
    EXPECT(no(twice("#include <assert.h>\n")));
    EXPECT(no(twice("#include <outside/known.h>\n")));
    EXPECT(no(check({{"a.c", "#include \"stdlib.h\"\n" + f + g}, {"stdlib.h", "int s;\n"}}, {{"a.c", "#include \"stdlib.h\"\n" + f}, {"b.c", "#include \"stdlib.h\"\n#include \"stdlib.h\"\n" + g}, {"stdlib.h", "int s;\n"}})));
    // ./x.h is x.h
    EXPECT(yes(check({{"m/all.c", "#include \"./sub/old.c\"\n"}, {"m/sub/old.c", f}}, {{"m/all.c", "#include \"./sub/new.c\"\n"}, {"m/sub/new.c", f}})));
    // a header that the repository does not have and nobody included, but another one of the same library is in use
    const auto add = [&](const std::string& line) { return check({{"a.c", f + g}}, {{"a.c", f}, {"b.c", line + g}}); };
    const Report used = add("#include <library/other.h>\n");
    EXPECT(yes(used));
    EXPECT(mentions(used.notes, "'#include <library/other.h>' was in none of the old files, but other headers of library/ were. What it brings is not checked"));
    EXPECT(no(add("#include <news/other.h>\n")));
    EXPECT(no(add("#include <nowhere.h>\n")));
    // and what every Unix has
    const Report posix = add("#include <sys/stat.h>\n");
    EXPECT(yes(posix));
    EXPECT(mentions(posix.notes, "'#include <sys/stat.h>' was in none of the old files, it is a header of the system"));
    // only where code went
    EXPECT(no(check({{"a.c", f + g}, {"c.c", "int c;\n"}}, {{"a.c", f}, {"b.c", g}, {"c.c", "#include <sys/stat.h>\nint c;\n"}})));
}

TEST(an_if_with_an_else_is_the_other_way_round) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const auto same = [&](const std::string& was, const std::string& now) { return yes(check({{"a.c", was + f + "#endif\n" + g}}, {{"a.c", g}, {"b.c", now + f + "#endif\n"}})); };
    EXPECT(same("#if A\n#else\n", "#if !A\n"));
    EXPECT(same("#if !A\n#else\n", "#if A\n"));
    EXPECT(same("#if 0\nint x;\n#else\n", "#if 1\n"));
    EXPECT(same("#if 0\nint x;\n#elif defined(A)\n", "#ifdef A\n"));
    EXPECT(!same("#if 1\n#else\n", "#if 1\n"));
    EXPECT(!same("#if A\n#else\n", "#if A\n"));
    EXPECT(!same("#if A\n#else\n", "#ifndef A\n"));
    EXPECT(!same("#if !A || B\n#else\n", "#if A || B\n"));
    EXPECT(!same("#if A\n#elif B\n#else\n", "#if !A\n"));
}

TEST(a_new_header_with_a_macro_for_extern_c) {
    const std::string f = "int f(int a) { return a; }\n", g = "int g() { return f(2); }\n";
    const auto split = [&](const std::string& end, const std::string& header) { return check({{"a" + end, "static " + f + g}}, {{"a" + end, "#include \"b.h\"\n" + g}, {"b.h", "#pragma once\n" + header}, {"b" + end, "#include \"b.h\"\n" + f}}); };
    const std::string line = "int f(int a);\n";
    EXPECT(yes(split(".c", line)));
    EXPECT(yes(split(".c", "__BEGIN_DECLS\n" + line + "__END_DECLS\n")));
    EXPECT(yes(split(".c", "G_BEGIN_DECLS\n" + line + "G_END_DECLS\n")));
    EXPECT(no(split(".cpp", "__BEGIN_DECLS\n" + line + "__END_DECLS\n")));
    EXPECT(no(split(".c", "__BEGIN_DECLS\n" + line)));
    EXPECT(no(split(".c", "__BEGIN_DECLS\n" + line + "int h();\n__END_DECLS\n")));
    EXPECT(no(split(".c", "MY_BEGIN_DECLS\n" + line + "MY_END_DECLS\n")));
}

TEST(a_missing_header_of_the_repository) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const auto add = [&](const std::string& line) { return check({{"a.c", f + g}}, {{"a.c", f}, {"b.c", line + g}}); };
    EXPECT(yes(add("#include <library/other/x.h>\n")));
    const Report r = add("#include <library/own/upd.h>\n");
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "'#include <library/own/upd.h>' was in none of the old files. The repository has the other headers of library/own/ and not this one"));
}

TEST(headers_that_nobody_can_look_up) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    // neither is in the repository, and one path is the end of the other
    const auto swap = [&](const std::string& was, const std::string& now) { return check({{"a.c", was + f + g}}, {{"a.c", now + f}, {"b.c", now + g}}); };
    const Report shorter = swap("#include <lib/lib-endian.h>\n", "#include \"lib-endian.h\"\n");
    EXPECT(yes(shorter));
    EXPECT(mentions(shorter.notes, "'#include \"lib-endian.h\"' was '#include <lib/lib-endian.h>'. Neither is in the repository, and one path is the end of the other"));
    EXPECT(yes(swap("#include \"lib/x.h\"\n", "#include <new/lib/x.h>\n")));
    EXPECT(yes(check({{"a.c", f + g}, {"c.c", "#include <lib/x.h>\nint c;\n"}}, {{"a.c", f}, {"b.c", g}, {"c.c", "#include \"x.h\"\nint c;\n"}})));
    EXPECT(no(swap("#include <lib/x.h>\n", "#include <new/x.h>\n")));
    EXPECT(no(swap("#include <lib/ax.h>\n", "#include \"x.h\"\n")));
    EXPECT(no(swap("#include <outside/time.h>\n", "#include <assert.h>\n")));
    // a build step writes it from a file that is there
    const auto add = [&](const std::string& path) { return check({{"a.c", f + g}, {"n/m.h", "int m;\n"}}, {{"a.c", f}, {"b.c", "#include \"n/made.h\"\n" + g}, {"n/m.h", "int m;\n"}, {path, "#define M @M@\n"}}); };
    EXPECT(yes(add("n/made.h.in")));
    EXPECT(yes(add("src/n/made.h.cmake")));
    EXPECT(no(add("n/other.h.in")));
    // a header with nothing but includes goes away
    const Report wrapper = check({{"a.c", f + g}, {"all.h", "#pragma once\n#include OTHER\n#include <news/x.h>\n"}}, {{"a.c", f}, {"b.c", g}});
    EXPECT(yes(wrapper));
    EXPECT(mentions(wrapper.notes, "all.h is gone. It had nothing but includes"));
    EXPECT(no(check({{"a.c", f + g}, {"all.c", "#include <news/x.h>\n"}}, {{"a.c", f}, {"b.c", g}})));
    // Visual C++ takes both slashes
    EXPECT(yes(check({{"d/a.c", "#include \"sub\\x.h\"\n" + f + g}, {"d/sub/x.h", "int x;\n"}}, {{"d/a.c", "#include \"sub/x.h\"\n" + f}, {"d/b.c", "#include \"..\\d\\sub\\x.h\"\n" + g}, {"d/sub/x.h", "int x;\n"}})));
}

TEST(includes_of_files_without_other_changes) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", c = "int c;\n";
    const auto with = [&](const std::string& was, const std::string& now) { return check({{"a.c", f + g}, {"c.c", was + c}}, {{"a.c", f}, {"b.c", g}, {"c.c", now + c}}); };
    const Report added = with("", "#include \"present.h\"\n");
    EXPECT(yes(added));
    EXPECT(mentions(added.notes, "'#include \"present.h\"' is new in c.c, where no code came or went. What it brings is not checked"));
    const Report gone = with("#include <news/x.h>\n", "");
    EXPECT(yes(gone));
    EXPECT(mentions(gone.notes, "'#include <news/x.h>' is gone, what it brought is not checked"));
    // another file with the same name is no new header
    const Report other = with("#include \"one/twin.h\"\n", "#include \"two/twin.h\"\n");
    EXPECT(no(other));
    EXPECT(mentions(other.differences, "'#include \"two/twin.h\"' is another file than '#include \"one/twin.h\"'"));
    // not when no code goes to another file, and not for a header that the repository does not have
    EXPECT(no(check({{"a.c", f + g}, {"c.c", c}}, {{"a.c", g + f}, {"c.c", "#include \"present.h\"\n" + c}})));
    EXPECT(no(check({{"a.c", f + g}, {"c.c", "#include <news/x.h>\n" + c}}, {{"a.c", g + f}, {"c.c", c}})));
    EXPECT(no(with("", "#include <outside/known.h>\n")));
    EXPECT(no(with("", "#include \"present.h\"\n#include \"present.h\"\n")));
}

TEST(a_second_include_of_a_header_that_did_not_change) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", line = "#include \"u.h\"\n";
    const auto with = [&](const Files& headers) { return check({{"a.c", line + f + g}}, {{"a.c", line + f}, {"b.c", line + line + g}}, false, headers); };
    EXPECT(yes(with({{"u.h", "#pragma once\nint u;\n"}})));
    EXPECT(yes(with({{"x/u.h", "#pragma once\nint u;\n"}, {"y/u.h", "#ifndef U_H\n#define U_H\nint u;\n#endif\n"}})));
    EXPECT(no(with({{"u.h", "int u;\n"}})));
    EXPECT(no(with({{"x/u.h", "#pragma once\nint u;\n"}, {"y/u.h", "int u;\n"}})));
    EXPECT(no(with({{"other/v.h", "#pragma once\n"}})));
}

TEST(macros_that_stand_for_a_pragma) {
    const std::string s = "struct S { char a; int b; };\n", t = "struct T { char c; int d; };\n", f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const Files pack = {{"pack.h", "#define PACK_BEGIN __pragma(pack(push, 1))\n#define PACK_END \\\n    __pragma(pack(pop))\n"}};
    const std::string on = "PACK_BEGIN\n", off = "PACK_END\n";
    const Report r = check({{"a.h", on + s + t + off}}, {{"a.h", on + s + off}, {"b.h", t}}, false, pack);
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "class T stands under no #pragma pack, was under #pragma pack 1"));
    // code after the last line has nothing to do with it
    EXPECT(yes(check({{"a.h", on + s + off + t}}, {{"a.h", on + s + off}, {"b.h", t}}, false, pack)));
    EXPECT(yes(check({{"a.h", "PACK_BEGIN struct S { char a; } PACK_END;\n" + t}}, {{"a.h", "PACK_BEGIN struct S { char a; } PACK_END;\n"}, {"b.h", t}}, false, pack)));
    EXPECT(yes(check({{"a.h", on + s + t + off}}, {{"a.h", on + t + s + off}}, false, pack)));
    // the same state, written in another way
    EXPECT(yes(check({{"a.h", on + s + t + off}, {"b.h", "#pragma pack(push, 1)\nint b;\n#pragma pack(pop)\n"}}, {{"a.h", on + s + off}, {"b.h", "#pragma pack(push, 1)\nint b;\n" + t + "#pragma pack(pop)\n"}}, false, pack)));
    // a new file gets a copy of the two lines, and the state of each class is looked at
    EXPECT(yes(check({{"a.h", on + s + t + off}}, {{"a.h", on + s + off}, {"b.h", on + t + off}}, false, pack)));
    EXPECT(no(check({{"a.h", on + s + off + t}}, {{"a.h", on + s + off}, {"b.h", on + t + off}}, false, pack)));
    // more than one pragma in a macro, and a macro in the change
    const std::string own = "#define FAST_BEGIN _Pragma(\"GCC push_options\") _Pragma(\"GCC optimize(\\\"O3\\\")\")\n#define FAST_END _Pragma(\"GCC pop_options\")\n";
    EXPECT(no(check({{"a.c", own + "FAST_BEGIN\n" + f + g + "FAST_END\n"}}, {{"a.c", own + "FAST_BEGIN\n" + f + "FAST_END\n"}, {"b.c", g}})));
    EXPECT(yes(check({{"a.c", own + "FAST_BEGIN\n" + f + "FAST_END\n" + g}}, {{"a.c", own + "FAST_BEGIN\n" + f + "FAST_END\n"}, {"b.c", g}})));
    // a macro with more in it than pragmas stays with its code
    const Files more = {{"pack.h", "#define PACK_BEGIN __pragma(pack(push, 1)) typedef\n"}};
    EXPECT(no(check({{"a.h", "PACK_BEGIN " + s + t}}, {{"a.h", "PACK_BEGIN " + t}, {"b.h", s}}, false, more)));
}

TEST(pragmas_written_as_operators) {
    const std::string s = "struct S { char a; int b; };\n", t = "struct T { char c; int d; };\n", f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const std::pair<std::string, std::string> packs[] = {{"_Pragma(\"pack(push, 1)\")\n", "_Pragma(\"pack(pop)\")\n"}, {"__pragma(pack(push, 1))\n", "__pragma(pack(pop))\n"}, {"_Pragma(\"pack(push, 1)\") ", "_Pragma(\"pack(pop)\");\n"}};
    for (const auto& [push, pop] : packs) {
        const Report r = check({{"a.h", push + s + t + pop}}, {{"a.h", push + s + pop}, {"b.h", t}});
        EXPECT(no(r));
        EXPECT(mentions(r.differences, "class T stands under no #pragma pack, was under #pragma pack 1"));
        EXPECT(yes(check({{"a.h", push + s + pop + t}}, {{"a.h", push + s + pop}, {"b.h", t}})));
        // the same state, written the usual way in the other file
        EXPECT(yes(check({{"a.h", push + s + t + pop}, {"b.h", "#pragma pack(push, 1)\nstruct U;\n#pragma pack(pop)\n"}}, {{"a.h", push + s + pop}, {"b.h", "#pragma pack(push, 1)\nstruct U;\n" + t + "#pragma pack(pop)\n"}})));
    }
    const std::string quoted = "_Pragma(\"GCC optimize(\\\"O0\\\")\")\n";
    const Report r = check({{"a.c", "_Pragma(\"GCC push_options\")\n" + quoted + f + g + "_Pragma(\"GCC pop_options\")\n"}}, {{"a.c", "_Pragma(\"GCC push_options\")\n" + quoted + f + "_Pragma(\"GCC pop_options\")\n"}, {"b.c", g}});
    EXPECT(no(r));
    EXPECT(mentions(r.differences, "function g stands under no #pragma GCC optimize, was under #pragma GCC optimize \"O0\""));
    EXPECT(no(check({{"a.c", "__pragma(optimize(\"\", off))\n" + f + g}}, {{"a.c", "__pragma(optimize(\"\", off))\n" + f}, {"b.c", g}})));
    // others belong to the code after them, and inside a function a pragma is code like the rest
    EXPECT(no(check({{"a.c", "_Pragma(\"omp declare simd\")\n" + f + g}}, {{"a.c", "_Pragma(\"omp declare simd\")\n" + g}, {"b.c", f}})));
    const std::string inside = "int h() {\n_Pragma(\"GCC diagnostic push\")\n    return 3;\n_Pragma(\"GCC diagnostic pop\")\n}\n";
    EXPECT(yes(check({{"a.c", f + inside}}, {{"a.c", f}, {"b.c", inside}})));
}

TEST(code_leaves_push_macro_and_pop_macro) {
    const std::string push = "#pragma push_macro(\"min\")\n#undef min\n", pop = "#pragma pop_macro(\"min\")\n", once = "#pragma once\n";
    const std::string f = "int f(int a) { return std::min(a, 1); }\n", g = "int g() { return 2; }\n";
    const auto move = [&](const std::string& inside, const std::string& what, const std::string& there) {
        return check({{"a.h", once + push + what + inside + pop}, {"b.h", once + there}}, {{"a.h", once + push + inside + pop}, {"b.h", once + there + what}});
    };
    const Report r = move("", f, "");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "function f uses 'min', and '#undef min' does not hold there any more"));
    EXPECT(!mentions(move("", g, "").notes, "uses 'min'"));
    EXPECT(!mentions(move("", f, "#undef min\n").notes, "uses 'min'"));  // gone there too
    // into the lines, and out of them in the same file
    EXPECT(mentions(check({{"a.h", once + f + push + pop}}, {{"a.h", once + push + f + pop}}).notes, "function f uses 'min', and '#undef min' holds there now"));
    EXPECT(mentions(check({{"a.h", once + push + f + pop}}, {{"a.h", once + push + pop + f}}).notes, "function f uses 'min', and '#undef min' does not hold"));
    EXPECT(!mentions(check({{"a.h", once + push + f + g + pop}}, {{"a.h", once + push + g + f + pop}}).notes, "uses 'min'"));
    // the lines go with the code
    EXPECT(!mentions(check({{"a.h", once + g + push + f + pop}}, {{"a.h", once + g}, {"b.h", once + push + f + pop}}).notes, "uses 'min'"));
    // another macro for a few lines
    const std::string other = "#pragma push_macro(\"min\")\n#define min(a, b) 7\n";
    EXPECT(mentions(check({{"a.h", once + other + f + pop}, {"b.h", once}}, {{"a.h", once + other + pop}, {"b.h", once + f}}).notes, "'#define min(a, b) 7' does not hold there"));
    // assert(x) asks for NDEBUG
    const std::string h = "void h(int a) { assert(a > 1); }\n", assertions = "#include <assert.h>\n";
    EXPECT(mentions(check({{"a.c", "#undef NDEBUG\n" + assertions + h + g}}, {{"a.c", "#undef NDEBUG\n" + assertions + g}, {"b.c", assertions + h}}).notes, "function h uses 'assert', and '#undef NDEBUG' does not hold there any more"));
    EXPECT(mentions(check({{"a.c", "#define NDEBUG\n" + assertions + h + g}}, {{"a.c", "#define NDEBUG\n" + assertions + g}, {"b.c", assertions + h}}).notes, "function h uses 'assert', and '#define NDEBUG' does not"));
    EXPECT(!mentions(check({{"a.c", "#undef NDEBUG\n" + assertions + h + g}}, {{"a.c", "#undef NDEBUG\n" + assertions + h}, {"b.c", g}}).notes, "assert"));
    // __pragma is the same
    EXPECT(mentions(check({{"a.h", once + "__pragma(push_macro(\"min\"))\n#undef min\n" + f + "__pragma(pop_macro(\"min\"))\n"}, {"b.h", once}}, {{"a.h", once + "__pragma(push_macro(\"min\"))\n#undef min\n__pragma(pop_macro(\"min\"))\n"}, {"b.h", once + f}}).notes, "function f uses 'min'"));
}

TEST(an_include_names_the_file_next_to_it) {
    const std::string line = "#include \"twin.h\"\n", f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";  // one/twin.h and two/twin.h exist
    const Report r = check({{"one/a.c", line + f + g}}, {{"one/a.c", line + g}, {"two/b.c", line + f}});
    EXPECT(yes(r));  // a copy of the line
    EXPECT(mentions(r.notes, "'#include \"twin.h\"' in two/b.c is two/twin.h, in one/a.c it is one/twin.h"));
    const Report whole = check({{"one/a.c", line + f}}, {{"two/a.c", line + f}});
    EXPECT(no(whole));
    EXPECT(mentions(whole.differences, "in two/a.c is two/twin.h, in one/a.c it is one/twin.h"));
    EXPECT(yes(check({{"one/a.c", line + f + g}}, {{"one/a.c", line + g}, {"one/b.c", line + f}})));
    EXPECT(yes(check({{"one/a.c", line + f}}, {{"three/a.c", line + f}})));  // nothing there, so the include paths decide
    const std::string up = "#include \"../one/twin.h\"\n";
    EXPECT(yes(check({{"one/a.c", up + f}}, {{"two/a.c", up + f}})));
    // inside a function
    const std::string inner = "int h() {\n#include \"twin.h\"\n    return 3;\n}\n";
    EXPECT(no(check({{"one/a.c", inner + g}}, {{"one/a.c", g}, {"two/b.c", inner}})));
    // the header goes too, or leaves only an include behind
    const std::string x = "#pragma once\nint x();\n", own = "#include \"x.h\"\n";
    EXPECT(yes(check({{"p/a.c", own + f}, {"p/x.h", x}}, {{"q/a.c", own + f}, {"q/x.h", x}})));
    EXPECT(yes(check({{"p/a.c", own + f}, {"p/x.h", x}}, {{"q/a.c", own + f}, {"q/x.h", x}, {"p/x.h", "#include \"../q/x.h\"\n"}})));
    const Report part = check({{"p/a.c", own + f}, {"p/x.h", x + "int y();\n"}}, {{"q/a.c", own + f}, {"q/x.h", x}, {"p/x.h", "#pragma once\nint y();\n"}});
    EXPECT(yes(part));
    EXPECT(mentions(part.notes, "in q/a.c is q/x.h, in p/a.c it is p/x.h"));
    EXPECT(check({{"p/a.c", line + f}, {"p/inc/twin.h", x}}, {{"q/a.c", line + f}, {"q/twin.h", x}}).notes.empty());
    // the include paths gave the old file one, and nobody knows which
    const Report path = check({{"p/a.c", line + f}}, {{"two/a.c", line + f}});
    EXPECT(yes(path));
    EXPECT(mentions(path.notes, "in two/a.c is two/twin.h, and p/a.c may have had another file with that name"));
}

TEST(a_string_in_two_parts) {
    const std::string one = "const char* f() { return \"abc def\"; }\n", two = "const char* f() {\n    return \"abc \"\n           \"def\";\n}\n";
    EXPECT(yes(check({{"a.c", one}}, {{"b.c", two}})));
    EXPECT(no(check({{"a.c", one}}, {{"b.c", "const char* f() { return \"abc \" \"deg\"; }\n"}})));
    EXPECT(no(check({{"a.c", one}}, {{"b.c", "const char* f() { return \"abc\" \"def\"; }\n"}})));
    for (const char* part : {"\\x1", "\\x1f", "\\1", "\\12"})  // "\x1" "2" has two characters
        EXPECT(no(check({{"a.c", "const char* f() { return \"" + std::string(part) + "\" \"2\"; }\n"}}, {{"b.c", "const char* f() { return \"" + std::string(part) + "2\"; }\n"}})));
    EXPECT(yes(check({{"a.c", "const char* f() { return \"\\n\" \"2\"; }\n"}}, {{"b.c", "const char* f() { return \"\\n2\"; }\n"}})));
    EXPECT(no(check({{"a.c", "const wchar_t* f() { return L\"a\" \"b\"; }\n"}}, {{"b.c", "const wchar_t* f() { return \"ab\"; }\n"}})));
}

TEST(a_relative_include_from_another_directory) {
    const std::string f = "int f() { return 1; }\n";
    const Report r = check({{"t/a.c", "#include \"../src/config.h\"\n" + f}}, {{"t/new/a.c", "#include \"../../src/config.h\"\n" + f}});  // nobody has the file, so a build step writes it
    EXPECT(yes(r));
    EXPECT(mentions(r.adjusted, "'#include \"../../src/config.h\"' is '#include \"../src/config.h\"' from another directory"));
    EXPECT(no(check({{"t/a.c", "#include \"../src/config.h\"\n" + f}}, {{"t/new/a.c", "#include \"../src/configs.h\"\n" + f}})));
    EXPECT(no(check({{"t/a.c", "#include \"../src/config.h\"\n" + f}}, {{"t/new/a.c", "#include \"../../lib/config.h\"\n" + f}})));
}

TEST(lines_that_only_switch_warnings) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n";
    const std::pair<std::string, std::string> frames[] = {{"#pragma warning(push)\n#pragma warning(disable: 4996)\n", "#pragma warning(pop)\n"}, {"#pragma GCC diagnostic push\n#pragma GCC diagnostic ignored \"-Wunused\"\n", "#pragma GCC diagnostic pop\n"}};
    for (const auto& [on, off] : frames) {
        EXPECT(yes(check({{"a.c", on + f + g + off}}, {{"a.c", on + f + off}, {"b.c", on + g + off}})));
        EXPECT(yes(check({{"a.c", on + f + off + on + g + off}}, {{"a.c", on + f + off}, {"b.c", on + g + off}})));
        EXPECT(no(check({{"a.c", f + g}}, {{"a.c", f}, {"b.c", on + g + off}})));  // new lines
    }
    EXPECT(no(check({{"a.c", "#pragma pack(push, 1)\n" + f + g + "#pragma pack(pop)\n"}}, {{"a.c", "#pragma pack(push, 1)\n" + f + "#pragma pack(pop)\n"}, {"b.c", "#pragma pack(push, 1)\n" + g + "#pragma pack(pop)\n"}})));
}

TEST(an_undef_in_front_of_a_copied_define) {
    const std::string both = "#undef TEXT\n#define TEXT(x) #x\n", f = "const char* f() { return TEXT(a); }\n", g = "const char* g() { return TEXT(b); }\n";
    EXPECT(yes(check({{"a.c", both + f + g}}, {{"a.c", both + f}, {"b.c", both + g}})));
    EXPECT(no(check({{"a.c", both + f + g}}, {{"a.c", both + f}, {"b.c", "#undef TEXT\n" + g}})));
}

TEST(headers_that_qt_writes) {
    const std::string f = "int f() { return 1; }\n";
    EXPECT(yes(check({{"a.cpp", f + "int g();\n"}}, {{"a.cpp", "int g();\n"}, {"b.cpp", "#include \"ui_window.h\"\n" + f}})));  // forms/window.ui is there
    EXPECT(no(check({{"a.cpp", f + "int g();\n"}}, {{"a.cpp", "int g();\n"}, {"b.cpp", "#include \"ui_other.h\"\n" + f}})));
    EXPECT(yes(check({{"a.cpp", f + "int g();\n"}}, {{"a.cpp", "int g();\n"}, {"b.cpp", f + "#include \"b.moc\"\n"}})));
    const auto ispc = [&](const std::string& name) { return check({{"a.cpp", f + "int g();\n"}}, {{"a.cpp", "int g();\n"}, {"b.cpp", "#include \"" + name + "\"\n" + f}}, false, {{"n.ispc", "x\n"}}); };
    EXPECT(yes(ispc("n_ispc.h")));
    EXPECT(no(ispc("m_ispc.h")));
    EXPECT(no(check({{"a.cpp", f + "int g();\n"}}, {{"a.cpp", "int g();\n"}, {"b.cpp", f + "#include \"c.moc\"\n"}})));
    EXPECT(yes(check({{"a.h", "BEGIN_C_DECLS\ntypedef struct { int a; } s;\nEND_C_DECLS\n"}}, {{"b.h", "BEGIN_C_DECLS\nEND_C_DECLS\ntypedef struct { int a; } s;\n"}})));
}

TEST(a_header_that_only_includes_others_needs_no_guard) {
    const std::string f = "int f();\n", old = "#ifndef A_H\n#define A_H\n" + f + "#endif\n", b = "#ifndef B_H\n#define B_H\n" + f + "#endif\n";
    const Report r = check({{"a.h", old}}, {{"a.h", "#include \"b.h\"\n"}, {"b.h", b}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "a.h only includes other files now and has no include guard"));
    EXPECT(yes(check({{"a.h", old}}, {{"a.h", "#include \"b.h\"\n#warning \"use b.h\"\n"}, {"b.h", b}})));
    EXPECT(no(check({{"a.h", old}}, {{"a.h", "#include \"b.h\"\n"}, {"b.h", f}})));  // the other one has none either
    EXPECT(no(check({{"a.h", "#ifndef A_H\n#define A_H\n" + f + "int g();\n#endif\n"}}, {{"a.h", "#include \"b.h\"\nint g();\n"}, {"b.h", b}})));
}

TEST(an_include_that_a_change_brings_twice) {
    const std::string f = "int f();\n", g = "int g();\n", once = "#pragma once\n", two = "#include \"b.h\"\n#include \"b.h\"\n";
    const Report r = check({{"a.h", once + f + g}}, {{"a.h", once + two + f}, {"b.h", once + g}});
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "'#include \"b.h\"' stands there more than once"));
    EXPECT(no(check({{"a.h", once + f + g}}, {{"a.h", once + two + f}, {"b.h", g}})));  // without a guard the second one counts
    EXPECT(no(check({{"a.h", once + f + g}}, {{"a.h", once + "#include <outside/known.h>\n#include <outside/known.h>\n" + f}, {"b.h", once + g}})));
}

TEST(headers_that_a_build_step_copies_to_another_directory) {
    // <lib/x.h> is src/deep/x.h, and only the build knows it
    const std::string f = "int f();\n", g = "int g();\n", once = "#pragma once\n", use = "int u() { return 1; }\n";
    const auto uses = [&](const std::string& was, const std::string& now) {
        return check({{"src/deep/a.h", once + f + g}, {"src/u.cpp", was + use}}, {{"src/deep/a.h", once + f}, {"src/deep/b.h", once + g}, {"src/u.cpp", now + use}});
    };
    const Report r = uses("#include <lib/a.h>\n", "#include <lib/a.h>\n#include <lib/b.h>\n");
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "'#include <lib/b.h>' was in none of the old files"));
    EXPECT(yes(uses("#include <lib/a.h>\n", "#include <lib/b.h>\n")));
    EXPECT(yes(uses("#include <lib/other.h>\n", "#include <lib/other.h>\n#include <lib/b.h>\n")));
    EXPECT(no(uses("#include <lib/none.h>\n", "#include <lib/none.h>\n#include <lib/b.h>\n")));  // nothing says that lib/ is a copy
    EXPECT(no(uses("#include <lib/a.h>\n", "#include <lib/a.h>\n#include <lib/c.h>\n")));
}

TEST(a_class_line_in_another_namespace) {
    const std::string use = "void f(X* x) { x->go(); }\n";
    const auto with = [&](const std::string& was, const std::string& now) { return check({{"a.cpp", was}, {"b.cpp", "int b;\n"}}, {{"a.cpp", "int b;\n"}, {"b.cpp", now}}); };
    EXPECT(no(with("namespace m { class X; }\nnamespace n {\n" + use + "}\n", "namespace n { class X;\n" + use + "}\n")));
    EXPECT(no(with("namespace m { class X { int a; }; }\nnamespace n {\n" + use + "}\n", "namespace m { class X { int a; }; }\nnamespace n { class X;\n" + use + "}\n")));
    EXPECT(no(with("namespace n {\n" + use + "}\n", "namespace k { class X; }\nnamespace n {\n" + use + "}\n")));
    EXPECT(no(with("namespace m { class X { int a; }; }\nint c;\n", "class X;\nnamespace m { class X { int a; }; }\nint c;\n")));
    EXPECT(yes(with("namespace n {\n" + use + "}\n", "namespace n { class X;\n" + use + "}\n")));
    EXPECT(yes(with("namespace n {\n" + use + "}\n", "class X;\nnamespace n {\n" + use + "}\n")));
    EXPECT(yes(with("namespace n { namespace k {\n" + use + "} }\n", "namespace n { class X; namespace k {\n" + use + "} }\n")));
    EXPECT(yes(with("void f(k::X* x) { x->go(); }\n", "namespace k { class X; }\nvoid f(k::X* x) { x->go(); }\n")));
    EXPECT(yes(with("namespace m { class X { int a; }; }\nint c;\n", "namespace m { class X; }\nnamespace m { class X { int a; }; }\nint c;\n")));
}

TEST(a_static_variable_in_a_function_that_lost_its_inline) {
    const std::string body = "int next() { static int n; return ++n; }\n", plain = "int next() { return 1; }\n", h = "#pragma once\n";
    const auto went = [&](const std::string& from, const std::string& was, const std::string& to, const std::string& now) {
        return check({{from, (from.back() == 'h' ? h : "") + "int o;\n" + was}}, {{from, (from.back() == 'h' ? h : "") + "int o;\n"}, {to, (to.back() == 'h' ? h : "") + now}});
    };
    EXPECT(no(went("a.h", "inline " + body, "b.h", "static " + body)));
    EXPECT(mentions(went("a.h", "inline " + body, "b.h", "static " + body).differences, "static variable"));
    EXPECT(no(went("a.h", "static " + body, "b.h", "inline " + body)));
    EXPECT(no(went("a.h", "static inline " + body, "b.h", "inline " + body)));
    EXPECT(yes(went("a.h", "inline " + plain, "b.h", "static " + plain)));
    EXPECT(yes(went("a.h", "inline " + body, "b.h", "inline " + body)));
    EXPECT(yes(went("a.h", "inline " + body, "b.cpp", "static " + body)));   // one file has it, so there is one variable
    EXPECT(yes(went("a.cpp", "static " + body, "b.h", "inline " + body)));
    const Report r = went("a.cpp", "static " + body, "b.h", "static " + body);
    EXPECT(yes(r));
    EXPECT(mentions(r.notes, "static variable"));
}

TEST(other_pragmas_with_a_state) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", s = "struct S { int a; };\n";
    const auto under = [&](const std::string& on, const std::string& off, const std::string& code, bool kept) {
        return check({{"a.cpp", on + f + code + off}, {"b.cpp", "int b;\n"}}, {{"a.cpp", on + f + off}, {"b.cpp", "int b;\n" + (kept ? on + code + off : code)}});
    };
    const std::string cases[][2] = {{"#pragma GCC visibility push(hidden)\n", "#pragma GCC visibility pop\n"},
                                    {"#pragma GCC push_options\n#pragma GCC optimize(\"O0\")\n", "#pragma GCC pop_options\n"},
                                    {"#pragma GCC push_options\n#pragma GCC target (\"avx2\")\n", "#pragma GCC pop_options\n"},
                                    {"#pragma float_control(precise, on, push)\n", "#pragma float_control(pop)\n"},
                                    {"#pragma optimize(\"\", off)\n", "#pragma optimize(\"\", on)\n"},
                                    {"#pragma clang optimize off\n", "#pragma clang optimize on\n"},
                                    {"#pragma STDC FP_CONTRACT OFF\n", "#pragma STDC FP_CONTRACT DEFAULT\n"}};
    for (const auto& c : cases) {
        EXPECT(no(under(c[0], c[1], g, false)));
        EXPECT(mentions(under(c[0], c[1], g, false).differences, "function g stands under no #pragma"));
        EXPECT(yes(check({{"a.cpp", c[0] + f + g + c[1]}}, {{"a.cpp", c[0] + g + f + c[1]}})));
        EXPECT(yes(check({{"a.cpp", c[0] + f + c[1] + g}}, {{"a.cpp", c[0] + f + c[1]}, {"b.cpp", g}})));
        EXPECT(no(check({{"a.cpp", c[0] + f + c[1] + g}}, {{"a.cpp", c[0] + g + c[1] + f}})));
    }
    EXPECT(no(under(cases[0][0], cases[0][1], s, false)));
    EXPECT(yes(under(cases[1][0], cases[1][1], s, false)));  // a class has no code of its own
    // both branches have a line, and one line ends both
    const std::string both = "#ifdef A\n#pragma GCC visibility push(hidden)\n#else\n#pragma GCC visibility push(default)\n#endif\n";
    EXPECT(yes(check({{"a.cpp", both + f + "#pragma GCC visibility pop\n" + g}}, {{"a.cpp", both + f + "#pragma GCC visibility pop\n"}, {"b.cpp", g}})));
}

TEST(segments_of_visual_cpp) {
    const std::string f = "int f() { return 1; }\n", v = "int v = 1;\n", w = "int w;\n", c = "const int c = 2;\n", n = "int n() { static int i = 1; return ++i; }\n";
    const auto out = [&](const std::string& on, const std::string& off, const std::string& code) {
        return check({{"a.cpp", on + "int o = 3;\n" + code + off}, {"b.cpp", "int b;\n"}}, {{"a.cpp", on + "int o = 3;\n" + off}, {"b.cpp", "int b;\n" + code}});
    };
    const auto segment = [](const std::string& kind) { return "#pragma " + kind + "_seg"; };
    const auto leaves = [&](const std::string& kind, const std::string& code) { return out(segment(kind) + "(\".x\")\n", segment(kind) + "()\n", code); };
    EXPECT(no(leaves("data", v)));
    EXPECT(mentions(leaves("data", v).differences, "variable v stands under no #pragma data_seg, was under #pragma data_seg \".x\""));
    EXPECT(yes(leaves("data", w)));  // a variable without a value goes to another segment
    EXPECT(yes(leaves("data", f)));
    EXPECT(no(leaves("data", n)));  // the variable in the function
    EXPECT(no(leaves("bss", w)));
    EXPECT(no(leaves("const", c)));
    EXPECT(yes(leaves("const", v)));
    EXPECT(no(leaves("code", f)));
    EXPECT(yes(leaves("code", v)));
    EXPECT(yes(leaves("data", "extern int e;\n")));
    // the stack, with and without a name for it, and a class name behind the segment
    const std::string push = "#pragma data_seg(push, before, \".x\")\n", pop = "#pragma data_seg(pop, before)\n";
    EXPECT(no(out(push, pop, v)));
    EXPECT(yes(check({{"a.cpp", push + "int o = 3;\n" + pop + v}}, {{"a.cpp", push + "int o = 3;\n" + pop}, {"b.cpp", v}})));
    EXPECT(yes(check({{"a.cpp", push + "int o = 3;\n" + v + pop}, {"b.cpp", "#pragma data_seg(\".x\", \"DATA\")\nint b = 1;\n"}}, {{"a.cpp", push + "int o = 3;\n" + pop}, {"b.cpp", "#pragma data_seg(\".x\", \"DATA\")\nint b = 1;\n" + v}})));
    EXPECT(yes(out("#pragma data_seg(push, before)\n", pop, v)));
    EXPECT(no(check({{"a.cpp", push + "#pragma data_seg(\".y\")\n" + v + pop}, {"b.cpp", push + "int b = 1;\n" + pop}}, {{"a.cpp", push + "#pragma data_seg(\".y\")\n" + pop}, {"b.cpp", push + "int b = 1;\n" + v + pop}})));
    // the same of Clang, all in one line
    const std::string on = "#pragma clang section bss=\".b\" data = \".d\" text=\"\"\n", off = "#pragma clang section bss=\"\" data=\"\"\n";
    EXPECT(no(out(on, off, v)));
    EXPECT(no(out(on, off, w)));
    EXPECT(yes(out(on, off, f)));
    EXPECT(yes(check({{"a.cpp", on + "int o = 3;\n" + off + v}}, {{"a.cpp", on + "int o = 3;\n" + off}, {"b.cpp", v}})));
    const std::string two = "#pragma clang section rodata=\".r\" data=\".d\"\nint o = 3;\n#pragma clang section data=\"\"\n";
    EXPECT(yes(check({{"a.cpp", two + v}}, {{"a.cpp", two}, {"b.cpp", v}})));
    EXPECT(no(check({{"a.cpp", two + c}}, {{"a.cpp", two}, {"b.cpp", c}})));
}

TEST(checks_and_options_for_floats_after_a_line) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", s = "struct S { int a; };\n";
    const auto went = [&](const std::string& was, const std::string& now) { return check({{"a.cpp", was + f + "int a;\n"}, {"b.cpp", now + g}}, {{"a.cpp", was + "int a;\n"}, {"b.cpp", now + g + f}}); };
    const auto checks = [](const std::string& which, const std::string& what) { return "#pragma runtime_checks(\"" + which + "\", " + what + ")\n"; };
    EXPECT(no(went(checks("", "off"), "")));
    EXPECT(mentions(went(checks("", "off"), "").differences, "function f stands under no #pragma runtime_checks, was under #pragma runtime_checks csu off"));
    EXPECT(yes(went(checks("scu", "off"), checks("", "off"))));
    EXPECT(no(went(checks("s", "off"), checks("", "off"))));
    EXPECT(yes(went(checks("s", "off") + checks("", "restore"), "")));
    EXPECT(yes(went(checks("", "off") + checks("s", "restore"), checks("c", "off") + checks("u", "off"))));
    EXPECT(yes(check({{"a.cpp", checks("", "off") + f + s}}, {{"a.cpp", checks("", "off") + f}, {"b.cpp", s}})));  // a class has no code of its own
    const std::string fp = "#pragma clang fp ";
    EXPECT(no(went(fp + "contract(fast)\n", "")));
    EXPECT(mentions(went(fp + "contract(fast)\n", "").differences, "was under #pragma clang fp contract(fast)"));
    EXPECT(yes(went(fp + "contract(fast)\n" + fp + "reassociate(on)\n", fp + "reassociate(on) contract(fast)\n")));
    EXPECT(no(went(fp + "contract(fast)\n" + fp + "reassociate(on)\n", fp + "reassociate(on)\n")));
    EXPECT(yes(went(fp + "contract(fast)\n" + fp + "contract( off )\n", fp + "contract(off)\n")));
    EXPECT(yes(check({{"a.cpp", "int a;\n" + f + fp + "contract(fast)\n" + g}}, {{"a.cpp", "int a;\n" + fp + "contract(fast)\n" + g}, {"b.cpp", f}})));
}

TEST(options_that_add_up) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", s = "struct S { int a; };\n";
    const std::string push = "#pragma GCC push_options\n", pop = "#pragma GCC pop_options\n";
    const auto went = [&](const std::string& was, const std::string& now) { return check({{"a.cpp", was + f + pop + "int a;\n"}, {"b.cpp", now + g + pop}}, {{"a.cpp", was + pop + "int a;\n"}, {"b.cpp", now + g + f + pop}}); };
    for (const std::string& kind : {std::string("optimize"), std::string("target")}) {
        const std::string x = "#pragma GCC " + kind + "(\"x\")\n", y = "#pragma GCC " + kind + "(\"y\")\n";
        EXPECT(no(went(push + x + y, push + y)));
        EXPECT(mentions(went(push + x + y, push + y).differences, "was under #pragma GCC " + kind + " \"x\",\"y\""));
        EXPECT(yes(went(push + x + y, push + x + y)));
        EXPECT(yes(went(push + x + y, push + "#pragma GCC " + kind + " (\"x\", \"y\")\n")));  // one line may have both
        EXPECT(no(went(push + x + y, push + y + x)));  // the last one can take the first one back
        EXPECT(yes(went(push + x + "#pragma GCC reset_options\n" + y, push + y)));
        EXPECT(yes(went(push + x + push + y + pop, push + x)));
        EXPECT(no(went(push + x + "#ifdef A\n" + y + "#endif\n", push + x)));
        EXPECT(no(went(push + x + "#ifdef A\n#pragma GCC reset_options\n#endif\n", push + x)));
        EXPECT(no(went(push + x + "#ifdef A\n#pragma GCC reset_options\n#endif\n", push)));
    }
}

TEST(clang_attributes_for_all_code_after_them) {
    const std::string f = "int f() { return 1; }\n", g = "int g() { return 2; }\n", s = "struct S { int a; };\n", v = "int v = 1;\n";
    const auto a = [](const std::string& x, const std::string& space = "") { return "#pragma clang attribute " + space + "push(__attribute__((annotate(\"" + x + "\"))), apply_to = function)\n"; };
    const std::string pop = "#pragma clang attribute pop\n";
    const auto out = [&](const std::string& code) { return check({{"a.cpp", a("x") + g + code + pop}, {"b.cpp", "int b;\n"}}, {{"a.cpp", a("x") + g + pop}, {"b.cpp", "int b;\n" + code}}); };
    for (const std::string& code : {f, s, v}) EXPECT(no(out(code)));
    EXPECT(mentions(out(f).differences, "function f stands under no #pragma clang attribute, was under #pragma clang attribute "));
    EXPECT(yes(check({{"a.cpp", a("x") + f + pop + g}}, {{"a.cpp", a("x") + f + pop}, {"b.cpp", g}})));
    // two of them hold at once, and one pop ends the second
    const std::string both = a("x") + a("y") + f + pop + g + pop;
    EXPECT(yes(check({{"a.cpp", both + "int c;\n"}}, {{"a.cpp", "int c;\n" + both}})));
    EXPECT(no(check({{"a.cpp", both}}, {{"a.cpp", a("x") + a("y") + g + pop + f + pop}})));
    // a push without an attribute, and lines that add one
    const std::string bare = "#pragma clang attribute push\n#pragma clang attribute (__attribute__((annotate(\"x\"))), apply_to = function)\n";
    EXPECT(no(check({{"a.cpp", bare + f + pop + g}}, {{"a.cpp", bare + g + pop + f}})));
    // a name in front belongs to the pop with the same name
    const std::string named = a("x", "N.") + a("y") + f + pop + g + "#pragma clang attribute N.pop\n";
    EXPECT(no(check({{"a.cpp", named + "int h() { return 3; }\n"}}, {{"a.cpp", a("x", "N.") + a("y") + f + pop + "#pragma clang attribute N.pop\n" + g + "int h() { return 3; }\n"}})));
    EXPECT(yes(check({{"a.cpp", named + "int h() { return 3; }\n"}}, {{"a.cpp", named}, {"b.cpp", "int h() { return 3; }\n"}})));
}
