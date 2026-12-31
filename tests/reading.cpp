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
    EXPECT(!rsmo::lex("#define A R\"(never\nint a;\n").error.empty());  // this went on for ever
}

TEST(directives) {
    EXPECT((words("  #  define   A  /* c */ 1\nint") == List{"#define A 1", "int"}));
    EXPECT(words("#define F(x) x") != words("#define F (x) x"));
    EXPECT((words("#define A \\\n  \"a  b\"\n") == List{"#define A \"a  b\""}));
    EXPECT((words("#define A F(1'000'000'000, R\"(\n ` \n)\") 0x1'0\nint a;") == List{"#define A F(1'000'000'000, R\"(\n ` \n)\")0x1'0", "int", "a", ";"}));
    EXPECT((words("#define A(x) x1'  '  2\n") == List{"#define A(x) x1'  '2"}));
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
    // each level costs memory in every piece inside of it
    std::string classes, ends, ifs;
    for (int i = 0; i < 100000; ++i) classes += "class A{", ends += "};", ifs += "#if A\n";
    EXPECT(outline(classes + ends) == "error: too many levels of brackets or #if");
    EXPECT(outline(ifs) == "error: too many levels of brackets or #if");
    EXPECT(outline("}") == "error: a closing bracket without its opening one");
    EXPECT(outline("#if A\nint a;") == "error: an #if without #endif");
    EXPECT(outline("#if A\nint a;\n#endif~") == "error: a preprocessor line that makes no sense");
    EXPECT(outline("#if A\nint a;\n#endif A\n") == "variable a");
    EXPECT(outline("int a = @ 1;") == "error: a character that C++ does not use here");
    EXPECT(outline("@interface X") == "error: an @end is missing");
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

TEST(a_carriage_return_inside_a_line) {
    // some compilers start a new line there
    EXPECT(!rsmo::readSource("a.c", "// x\r int q;\nint a;").error.empty());
    EXPECT(!rsmo::readSource("a.c", "#if 0\n x\r#endif\r int q;\n#endif\nint a;").error.empty());
    for (const char* fine : {"// x\r\nint a;", "// x\r\r\nint a;", "// x \r", "/* x\r y */ int a;", "#if 0\r\n x\r\n#endif\r\nint a;"}) EXPECT(rsmo::readSource("a.c", fine).error.empty());
}

TEST(two_slashes_between_angle_brackets) {
    EXPECT(outline("#include <a//b.h>") == outline("#include <a/b.h>"));
    EXPECT(outline("#include <a//b.h>") != outline("#include <a//c.h>"));
    EXPECT(outline("#include <a.h> // why\n") == outline("#include <a.h>"));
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

// ---- what the fourth count could not read

TEST(objective_c_in_a_header) {
    const std::string type = "@interface A : NSObject <B>\n{\n  int x;\n}\n#if NEW\n- (void)go:(int)a;\n#endif\n@end\n";
    EXPECT(outline("#import <F/F.h>\n@class C;\n@protocol B;\n" + type + "NSString *name() { return @\"x\"; }\nint b;") ==
           "include #import <F/F.h> | class declaration C | class declaration B | code @interface A/instance variables | declaration @interface A/-go: | class @interface A | function name | variable b");
    EXPECT(outline("@protocol B\n@property int a;\n@end\nid c = @[ @1, @(2) ];") == "code @protocol B/@property a | class @protocol B | variable c");
    EXPECT(outline("#if A\n@interface A : B\n#else\n@interface A : C\n#endif\n@end") == "class @interface A");
    const auto to = [&](const std::string& text) { return check({{"a.h", "#pragma once\nint f();\n" + type}}, {{"a.h", "#pragma once\nint f();"}, {"b.h", "#pragma once\n" + text}}).verdict; };
    EXPECT(to(type) == rsmo::Verdict::Yes);
    EXPECT(to("@interface A : NSObject <B>\n{\n  int x;\n}\n#if NEW\n- (void)go:(long)a;\n#endif\n@end\n") == rsmo::Verdict::No);
    EXPECT(to("@interface A : NSObject <B>\n{\n  int x;\n}\n- (void)go:(int)a;\n@end\n") == rsmo::Verdict::No);
}

TEST(a_function_with_brackets_around_its_name) {
    EXPECT(outline("T *(f)(int a)\n{\n  return g(a);\n}\nint (h)(int);\nint b;") == "function f | declaration h | variable b");
    EXPECT(outline("int (*p)(int);\nvoid (*const table[N])(int a) = { x, y };\nint c;") == "variable p | variable table | variable c");
    EXPECT(check({{"a.h", "#pragma once\nT* f(int a);"}, {"a.c", "T* (f)(int a) { return 0; }\nint b;"}}, {{"a.h", "#pragma once"}, {"a.c", "static T* (f)(int a) { return 0; }\nint b;"}}).verdict == rsmo::Verdict::Yes);
}

TEST(an_include_guard_with_a_value) {
    EXPECT(rsmo::readSource("a.h", "#ifndef A_H\n#define A_H 1\nint a;\n#endif").guarded);
    EXPECT(rsmo::readSource("a.h", "#ifndef A_H\n#define A_H 1\nint a;\n#endif").pieces.at(0).condition.empty());
    EXPECT(!rsmo::readSource("a.h", "#ifndef SIZE\n#define SIZE 16\nint a[SIZE];\n#endif").guarded);
}

TEST(extern_c_with_an_else) {
    const std::string top = "#ifdef __cplusplus\nextern \"C\" {\n", end = "#ifdef __cplusplus\n}\n#endif\n";
    const rsmo::SourceFile f = rsmo::readSource("a.h", top + "#else\n#define static_assert _Static_assert\n#endif\nint f(void);\n" + end);
    EXPECT(f.error.empty());
    EXPECT(f.pieces.size() == 2);
    EXPECT(f.pieces.at(1).scopes.size() == 1);
    EXPECT(f.pieces.at(1).condition.empty());
    // the way from there to a header without extern "C" is not free
    EXPECT(check({{"a.h", top + "#else\nint c;\n#endif\nint f(void);\nint g(void);\n" + end}, {"b.h", "int h(void);"}},
                 {{"a.h", top + "#else\nint c;\n#endif\nint f(void);\n" + end}, {"b.h", "int h(void);\nint g(void);"}}).verdict == rsmo::Verdict::No);
}

// ---- .m and .mm files

TEST(objective_c_methods) {
    EXPECT(outline("@implementation A (B)\n{\n  int x;\n}\n@synthesize y = _y;\n- (void)go:(int)a with:(id)b { [b go]; }\n+ (id)make\n{\n  return @{ @1 : @\"a\" };\n}\n"
                   "static int f(int a) { return a; }\nenum { K };\n@end\nint z;") ==
           "code @implementation A (B)/instance variables | code @implementation A (B)/@synthesize y | function @implementation A (B)/-go:with: | function @implementation A (B)/+make | "
           "function f | enum without a name | class @implementation A (B) | variable z");
    EXPECT(outline("@interface A<T : id> : C<T> <P, Q>\n@property (copy, nonatomic) NSString *name;\n- (T)first NS_X(1);\n@end") ==
           "code @interface A/@property name | declaration @interface A/-first | class @interface A");
    EXPECT(outline("WK_EXPORT\n@interface A : C\n- (void)a;\n@end\n@import F;") == "declaration @interface A/-a | class @interface A | include @import F;");
    EXPECT(outline("@import F.G;\n@import H\nint a;") == "include @import F.G; | code @import H");  // without its semicolon it is no whole line
    EXPECT(outline("@implementation A\nstruct S { int x; };\nEXPORT_METHOD(go:(int)a) { f(a); }\n@end") ==
           "variable S/x | class S | function @implementation A/EXPORT_METHOD | class @implementation A");
    EXPECT(outline("id a = @-1, b = @R\"(it's)\", c = @+2, d = @'x', e = @ (2);") == "variable a");
    EXPECT(outline("@implementation A\n- (void)a { }") == "error: an @end is missing");
    EXPECT(outline("- (void)a { }\n@end").rfind("error", 0) == 0);
}

TEST(objective_c_methods_that_move) {
    const auto yes = [](const Files& a, const Files& b) { return check(a, b).verdict == rsmo::Verdict::Yes; };
    const std::string f = "- (void)f { [self g]; }\n", g = "- (void)g { h(1); }\n", top = "#import \"A.h\"\n@implementation A\n", other = "#import \"A.h\"\n@implementation B\n", end = "@end\n";
    EXPECT(yes({{"a.mm", top + f + g + end}}, {{"a.mm", top + g + f + end}}));
    EXPECT(!yes({{"a.mm", top + f + g + end}}, {{"a.mm", top + g + "- (void)f { [self h]; }\n" + end}}));
    EXPECT(!yes({{"a.mm", top + f + g + end}, {"b.mm", other + end}}, {{"a.mm", top + g + end}, {"b.mm", other + f + end}}));  // another class
    // a C function means the same inside and outside
    const std::string c = "static void h(int a) { k(a); }\n";
    EXPECT(yes({{"a.mm", top + c + g + end}}, {{"a.mm", "#import \"A.h\"\n" + c + "@implementation A\n" + g + end}}));
    EXPECT(yes({{"a.mm", top + g + end + "int z() { return 1; }"}, {"c.cpp", "int y;"}}, {{"a.mm", top + g + end}, {"c.cpp", "int y;\nint z() { return 1; }"}}));
    // methods of a protocol under another label
    const std::string p = "#pragma once\n@protocol P\n";
    EXPECT(yes({{"p.h", p + "- (void)a;\n@optional\n- (void)b;\n@end"}}, {{"p.h", p + "@optional\n- (void)b;\n@required\n- (void)a;\n@end"}}));
    EXPECT(!yes({{"p.h", p + "- (void)a;\n@optional\n- (void)b;\n@end"}}, {{"p.h", p + "- (void)a;\n- (void)b;\n@end"}}));
}

// ---- names for the report

TEST(pieces_without_a_plain_name) {
    const std::string call = "FEATURE(a, \"b\",\n#if X\n 1)\n#else\n 2)\n#endif\n";
    const std::string both = "macro line FEATURE(a, \"b\", ...) | code end of FEATURE(a, \"b\", ...) after #else";
    EXPECT(outline(call + "FEATURE(c, 1)\nint d;") == both + " | macro line FEATURE(c, 1) | variable d");
    EXPECT(outline("int a[] = { 1,\n#if X\n 2 };\n#else\n 3 };\n#endif\nint d;") == "variable a | code end of a after #else | variable d");
    EXPECT(outline("void *out __attribute__((used));\nint a ALIGNED(8) = 3;\nstatic __attribute__((used)) int b;") == "variable out | variable a | variable b");
    EXPECT(outline("switch (op[0]) {\n  case 1: break;\n}\nint a;") == "code switch");
}

TEST(a_space_inside_an_objective_c_string) {
    EXPECT(outline("@implementation A\n- (void)a { [b c: @ \"x\"]; }\n@end") == outline("@implementation A\n- (void)a { [b c: @\"x\"]; }\n@end"));
    EXPECT(outline("id a = @ { @1 : @2 }, b = @ [ @1 ];") == "variable a");
    EXPECT(rsmo::readSource("a.mm", "id a = @ { };").allTokens == rsmo::readSource("a.mm", "id a = @{};").allTokens);
}
