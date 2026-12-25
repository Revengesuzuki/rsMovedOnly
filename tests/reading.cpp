// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test.h"

using rsmo::Kind;

namespace {

std::vector<std::string> words(const std::string& code) {
    std::vector<std::string> out;
    for (const rsmo::Token& t : rsmo::lex(code).tokens) out.push_back(t.text());
    return out;
}

std::string outline(const std::string& code) {
    const rsmo::SourceFile f = rsmo::readSource("x.cpp", code);
    if (!f.error.empty()) return "error: " + f.error;
    std::string out;
    for (const rsmo::Piece& p : f.pieces) {
        if (!out.empty()) out += " | ";
        out += std::string(rsmo::kindName(p.kind)) + " ";
        if (!p.spaces().empty()) out += p.spaces() + "/";
        if (!p.classes().empty()) out += p.classes() + "/";
        out += p.name;
    }
    return out;
}

using List = std::vector<std::string>;

}  // namespace

TEST(tokens) {
    EXPECT((words("a+++b") == List{"a", "++", "+", "b"}));
    EXPECT((words("x<<=1'000'000ull;") == List{"x", "<<=", "1'000'000ull", ";"}));
    EXPECT((words("0x1p-3 1e+5 0xe+1") == List{"0x1p-3", "1e+5", "0xe", "+", "1"}));
    EXPECT((words("u8\"a \\\" b\" 'c' L'\\''") == List{"u8\"a \\\" b\"", "'c'", "L'\\''"}));
    EXPECT((words("ab\\\ncd") == List{"abcd"}));
    EXPECT((words("a /* b \n c */ d // e \\\n f\ng") == List{"a", "d", "g"}));
}

TEST(raw_strings_keep_their_text) {
    EXPECT((words("R\"x(a)\" // \\\n )x\" b") == List{"R\"x(a)\" // \\\n )x\"", "b"}));
    EXPECT(!rsmo::lex("R\"(never").error.empty());
}

TEST(directives) {
    EXPECT((words("  #  define   A  /* c */ 1\nint") == List{"#define A 1", "int"}));
    EXPECT(words("#define F(x) x") != words("#define F (x) x"));
    EXPECT((words("#define A \\\n  \"a  b\"\n") == List{"#define A \"a  b\""}));
    EXPECT((words("#error don't stop\nint a;") == List{"#error don't stop", "int", "a", ";"}));
}

TEST(lines_are_counted) {
    const rsmo::LexResult r = rsmo::lex("a\r\n/* x\n y */ b \\\n c\nd");
    EXPECT(r.tokens.size() == 4);
    EXPECT(r.tokens[1].line == 3);
    EXPECT(r.tokens[2].line == 4);
    EXPECT(r.tokens[3].line == 5);
}

TEST(functions) {
    EXPECT(outline("int f() { return 1; }; int g(int);") == "function f | declaration g");
    EXPECT(outline("A::A(int x) : a{x}, b(x) { go(); } int c;") == "function A::A | variable c");
    EXPECT(outline("std::ostream& operator<<(std::ostream& o, X x) { return o; }") == "function operator<<");
    EXPECT(outline("bool X::operator()(int a) const { return a; }") == "function X::operator()");
    EXPECT(outline("template <> int get<char*>() { return [](int a) { return a; }(1); } int b;") == "function get<char*> | variable b");
    EXPECT(outline("template <class T> requires requires(T t) { t.x; } void f(T) {} int a;") == "function f | variable a");
    EXPECT(outline("template <> inline A<B<1>> read<A<B<1>>>(P& p) { A<B<1>> x = p; return x; } int a;") == "function read<A<B<1>>> | variable a");
    EXPECT(outline("void f() try { } catch (...) { } int a;") == "function f | variable a");
    EXPECT(outline("X::~X() = default; int a = 1;") == "function X::~X | variable a");
    EXPECT(outline("struct point make(int x) { return {x}; } int a;") == "function make | variable a");
    EXPECT(outline("auto f = [](int a) { return a; }; int b;") == "variable f | variable b");
    EXPECT(outline("Limit lim{5}; int (*hook)(int) = nullptr;") == "variable lim | variable hook");
}

TEST(classes) {
    EXPECT(outline("class A : public B { int x; public: A(); void f() { x = 1; } struct C { int y; } c; };") ==
           "variable A/x | declaration A/A | function A/f | variable A::C/y | class A/C | class A");
    EXPECT(outline("struct EXPORT_API D final { };") == "class D");
    EXPECT(outline("struct alignas(8) E { int a; };") == "variable E/a | class E");
    EXPECT(outline("enum class F : int { a, b }; class G;") == "enum F | class declaration G");
    EXPECT(outline("template <class T> struct H<T*> { T* p; };") == "variable H<T*>/p | class H<T*>");
}

TEST(namespaces) {
    EXPECT(outline("namespace a::b { int x; namespace { int y; } } int z;") == "variable a::b/x | variable a::b/y | variable z");
    EXPECT(outline("extern \"C\" { int f(void); }") == "declaration f");
    EXPECT(outline("inline namespace v1 { int x; }") == "variable v1/x");
}

TEST(macros_on_their_own_line) {
    EXPECT(outline("BOOST_AUTO_TEST_SUITE(x)\nBOOST_AUTO_TEST_CASE(y)\n{ }\nBOOST_AUTO_TEST_SUITE_END()\n") ==
           "macro line BOOST_AUTO_TEST_SUITE(x) | function BOOST_AUTO_TEST_CASE(y) | macro line BOOST_AUTO_TEST_SUITE_END()");
    EXPECT(outline("class W { Q_OBJECT\npublic: int a; };") == "macro line W/Q_OBJECT | variable W/a | class W");
    EXPECT(outline("TEST(A, b) { } TEST(A, c) { }") == "function TEST(A, b) | function TEST(A, c)");
}

TEST(conditions) {
    EXPECT(outline("#ifdef A\nvoid f(int) {\n#else\nvoid f() {\n#endif\n  go();\n}\nint a;") == "function f | variable a");
    EXPECT(outline("#if A\nnamespace a {\n#else\nnamespace b {\n#endif\nint x;\n}\n") == "variable b/x");
    EXPECT(outline("void f() {\n#if A\n if (x) {\n#else\n if (y) {\n#endif\n }\n}\nint a;") == "function f | variable a");
}

TEST(what_cannot_be_read) {
    EXPECT(outline("void f() { ") == "error: a bracket is never closed");
    EXPECT(outline("void f() { ( }") == "error: brackets do not match");
    EXPECT(outline("}") == "error: a closing bracket without its opening one");
    EXPECT(outline("#if A\nint a;") == "error: an #if without #endif");
    EXPECT(outline("#if A\nint a;\n#endif~") == "error: a preprocessor line that makes no sense");
    EXPECT(outline("#if A\nint a;\n#endif A\n") == "variable a");
    EXPECT(outline("@interface X") == "error: a character that C++ does not use here");
    EXPECT(outline("/* x") == "error: a comment never ends");
}

// ---- what the third count could not read

TEST(disabled_code_is_a_comment) {
    const auto same = [](const std::string& a, const std::string& b) { return check({{"a.c", a}}, {{"a.c", b}}); };
    const std::string code = "int f(void)\n{\n#if 0 /* off */\n  x = (a && b);  }\n#endif\n  return 1;\n}\n";
    EXPECT(same(code, code + "\n").verdict == rsmo::Verdict::Yes);
    EXPECT(same(code, "int f(void)\n{\n#if 0\n  y = (a;\n#endif\n  return 1;\n}\n").comments > 0);
    EXPECT(same(code, "int f(void)\n{\n#if 1\n  x = 1;\n#endif\n  return 1;\n}\n").verdict == rsmo::Verdict::No);
    EXPECT(same("#if 0\nint a;\n#if A\n#else\n}\n#endif\n#else\nint b;\n#endif", "#if 0\n#else\nint c;\n#endif").verdict == rsmo::Verdict::No);
    EXPECT(same("int g;\n#if 0\nint a;\n#endif", "int g;\nint a;").verdict == rsmo::Verdict::No);
}

TEST(odd_characters) {
    const rsmo::SourceFile names = rsmo::readSource("a.cpp", "void f() { ALIAS(HH\\\\one, two); }\n#define M(x) \\  \n  x\nint a;");
    EXPECT(names.error.empty());
    EXPECT(names.pieces.size() == 3);
    const rsmo::SourceFile stuck = rsmo::readSource("a.c", "void f() { asm(\"push %%\"R\"dx; push %%\"R\"bp;\"); }\nint a;");
    EXPECT(stuck.error.empty());
    EXPECT(stuck.pieces.size() == 2);
}

TEST(a_function_with_its_name_in_a_macro) {
    const rsmo::SourceFile f = rsmo::readSource("a.c", "static int UNUSED(f)(int a, int b)\n{\n  return a;\n}\nint g(void) { return 2; }");
    EXPECT(f.pieces.size() == 2);
}

TEST(brackets_that_only_one_compiler_sees) {
    const std::string code = "void f() {\n#ifdef A\n  switch (x) {\n#else\n  go(x);\n#endif\n  g();\n#ifdef A\n  }\n#endif\n}\nint h() { return 1; }\n";
    const rsmo::SourceFile f = rsmo::readSource("a.c", code);
    EXPECT(f.error.empty());
    EXPECT(f.pieces.size() == 2);
    EXPECT(!rsmo::readSource("a.c", "namespace n {\nint f();\n#ifdef A\n}\n#endif\n#ifdef B\n{\n#endif\n").error.empty());
    const rsmo::SourceFile c = rsmo::readSource("a.h", "#ifdef __cplusplus\nextern \"C\" {\n#endif\nint f(void);\n#ifdef __cplusplus\n}\n#endif\n");
    EXPECT(c.pieces.size() == 1);
    EXPECT(c.pieces[0].scopes.size() == 1);
}

TEST(raw_string_in_a_macro) {
    const rsmo::SourceFile f = rsmo::readSource("a.cpp", "#define LIST(M) \\\n  M(one, R\"(It's\n`two`\n)\") \\\n  M(two, \"x\")\nint a;");
    EXPECT(f.error.empty());
    EXPECT(f.pieces.size() == 2);
}

TEST(raw_strings_with_quotes_in_the_mark) {
    const rsmo::SourceFile f = rsmo::readSource("a.cpp", "const char t[] = R\"\"\"(\nit's {\n)\"\"\";\nint a;");
    EXPECT(f.error.empty());
    EXPECT(f.pieces.size() == 2);
}
