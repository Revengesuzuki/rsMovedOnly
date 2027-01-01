# What counts as a move

The answer is yes only when every piece of the old code is found in the new code and nothing is left over on either side.
A piece is a function, a class head, one class member, a variable, an enum, a macro, or one of the smaller lines in between.

These differences are accepted, and the answer lists each of them:

| Difference | Accepted when |
|---|---|
| `static`, `inline`, `extern` in front of a function or variable outside a class, `G_GNUC_INTERNAL`, `DECLSPEC_HIDDEN` or `Q_DECL_HIDDEN` at a function | everything else is equal |
| `LIB_INLINE void f()` for `void f()` or `inline void f()`, also at a method | the macro stands first, and wherever the repository defines it, its text is empty or has only the words `inline`, `static` and `extern`. One place has to say `inline` or `static`. A macro that is empty everywhere may be a mark for some other program. In a class `static` means something else, so there it is a no. Nobody looks in a partial clone |
| `Class::` in front of the name, or the same path spelled as a namespace block | the full path is equal |
| `typename List<T, N>::Row List<T, N>::row()` outside of the class for `Row row();` inside of it, `Base::State C::get()` for `State get();`, `void C::f()` for `Q_INVOKABLE void f();` | the class declares the method, see [below](#methods-outside-of-their-class) |
| A declaration added or removed | the function is on both sides, with the same types, defaults, `virtual`, `noexcept`, access label and macros. It stands under the same `#if`, or the function itself is defined under the same `#if` on both sides. A new declaration outside a class may leave parameter names out, and one that goes away may have had any names. `REGISTER(foo);` and `Registrar r(foo);` look like declarations too, but they may run code. Without the function itself on both sides, another copy of such a line, or one copy less, is a no. See [below](#objects-that-look-like-declarations) |
| A declaration removed from a `.c` file, however its types are written | the function is in the same file and is still there. In C one name is one function, so a compiler has compared the two |
| `class A::B { };` behind `A` for `class B { };` inside it, or the other way round | `class B;` stands in `A` under the same access label. A base class from inside `A` may get `A::` in front of it |
| `f` in the global namespace becomes `N::f`, or the other way round | the file with the short name says `using namespace N;` |
| Code of `namespace n` in a file without a namespace | each `#include` of that file stands in `n`, see [below](#files-that-are-included-inside-of-a-namespace) |
| Leaving or entering an unnamed namespace | the namespaces around it are equal |
| An `#include` or an `@import X;` added | an old file had it, it is a standard header, or it names a file of this change. `b.cpp` may always include a `b.h` of the repository, and `b.h` a `b.generated.h`. A header of the repository, also one that a build step writes from an `x.h.in` or `x.h.cmake`, is fine in every file when code went from one file to another. An outside header that some unchanged file includes with the same line is fine in a file that is new, gives or receives code, gets the declaration of a function that moved, or included a file that gave code away. For both the answer asks you to look. `<lib/x.h>` counts as `src/deep/x.h` when no file has the whole name and only one is called `x.h`, because some build steps copy the headers to another directory. When an old line shows that `lib/` is such a copy, this is so in every file |
| An `#include` of an outside header that no file of the repository had | the file is one of those that may get an outside header, and an old file already includes another header of the same library: `<boost/a.hpp>` when somebody has `<boost/b.hpp>`, `<QString>` when somebody has `<QList>`. The same for headers that every Unix has, like `<sys/stat.h>` or `<unistd.h>`. The answer asks you to look. The first header of a library that nobody used is a no. So is `lib/sub/upd.h` when old files include other headers of `lib/sub/` and the repository has all of those. It is no outside library then, and the header is missing or has another name |
| An `#include` removed | the file gave code away, the line is still used elsewhere in the change, or it names a file of the change or a standard header. Otherwise it is enough that code went from one file to another, and the answer asks you to look |
| A copied `#include` that had an `#if` around it in the old code and has another or none now | it is a header of the language, of this change or of the repository. The answer asks you to look. For an outside header like `<windows.h>` it is a no, because the `#if` may have asked whether the header is there. More `#if` lines around it than before are fine |
| `import x;` of C++20 added | an old file of this change had the same line |
| `"../../src/x.h"` for `"../src/x.h"` in a file one directory further down | both name the same path, seen from their file. It need not exist, because a build step may write it |
| `"x.h"` for `<x.h>`, or the other way round | the language has no header with that name, or the repository has no file that `"x.h"` could mean. `"string.h"` next to the file and `<string.h>` are two headers, so that is a no |
| `#include` for `#import`, or the other way round | the header is the same. The answer asks you to look, because `#import` reads a file once |
| One of two equal `#include` lines in a file removed | always, but the answer asks you to look, because a header without a guard is read once less. A second line that comes is a no. For `@import X;` there is nothing to look at |
| A second `#include` of the same header in a file added | each file of the repository that it can mean has an include guard, and the answer asks you to look, or it is a header of the language other than `<assert.h>` |
| `class X;` or `template <class T> class X;` added or removed | the old code already used the name, and the line has no default arguments. Inside a class `A` it names `A::X`, so there `A::X` itself has to be on both sides. In a namespace `N` it names `N::X`: a new line needs old code that uses the name inside `N` or as `N::X`, and an old `X` in another namespace is not enough |
| Another path in an `#include`, also inside a function or an enum | `a//b.h` is `a/b.h`, `./b.h` is `b.h`, and `a\b.h` is `a/b.h`. Otherwise the last part is equal, the new path exists (for `x.pb.h` or `x.grpc.pb.h` it is enough that `x.proto` does, for `x_generated.h` `x.fbs`, for `x_ispc.h` `x.ispc`, for `x.capnp.h` `x.capnp`, for `x.mojom.h` and its relatives `x.mojom`, for `qapi-types-x.h` and its relatives `x.json`, for `ui_x.h` `x.ui`, for `x.generated.h` `x.h`, for `moc_x.cpp` and `x_moc.cpp` `x.h`, for `x.moc` `x.cpp`), and the old path is gone or means the same file. For a name that ends in `.inc` it is enough that the repository has neither path and the code went from one file to the other. A build step writes such files, and the answer asks you to look |
| `<mach/x.h>` for `<asm/arch/x.h>`, when the repository had neither and has neither | the rest of the path and the `#if` around it are equal, and another `#include` of the change went from `asm/arch/` to `mach/` with a header that is there. Or two or more files of the change went from `src/` to `lib/` with their names, so `"../lib/conf.h"` is `"../src/conf.h"`. Or one path is the end of the other, like `"x-endian.h"` and `<x/x-endian.h>`, and it is no header of the language or of Unix. The answer asks you to look |
| Another name in an `#include`, also inside a function or an enum, `"piece.h"` for `"part.h"` | the `#if` around it is the same. `part.h` is gone and all of its code is in `piece.h`, which is new. The line may stand in the file more than once, as often as before. `<lib/piece.h>` for `<lib/part.h>` counts too, when a build step copies the headers to `lib/` |
| `<b/x.h>` for `<a/x.h>` when the repository has both | one of them has nothing but an `#include` of the other, and neither is in the change. The answer asks you to look |
| All `#include` lines of a header that goes away | the header had nothing else in it. A file that still includes it does not compile. The answer asks you to look |
| `using` and `typedef` lines outside of classes | the same line is in a file of the other side, under the same `#if` or with one more around it. When code that stayed in the file uses the name, `abs` for `using std::abs;`, it may mean something else now, and the answer asks you to look. For `using namespace N;` it always asks when code stayed. Or a source file says `using namespace N;` for code that stood in `N`. `using N::X;` may go from a source file that gave code away and no longer has the name `X` |
| A `#define` copied | the file received code, the line and its `#if` are equal, and nothing that was in that file uses the name. A name with one form for `#if` and one for `#else` may be copied with both. In a new file an `#undef` may follow |
| A macro line, `TRACE_MODULE(x)` or `CHANNEL(x);`, or a `#pragma` copied | it stands before all code of a new file that received code, and an old file had the same line. The answer asks you to look. `#pragma pack` is not accepted. Frames like `QT_BEGIN_NAMESPACE`, `NS_ASSUME_NONNULL_BEGIN` or `X_BEGIN_DECLARATIONS;` may stand anywhere |
| `X_DECLARE_Y(a)` added, or `DECLARE_y(a)` | `X_DEFINE_Y(a)` with the same first arguments is on both sides. It is the `extern` line of a macro. The answer asks you to look |
| `__BEGIN_DECLS` and `__END_DECLS`, or `G_BEGIN_DECLS` and `G_END_DECLS`, in a new header that got code or declarations | they are `extern "C"` for C++. Each function that the header declares is in a `.c` file of the change, it has no functions with a body and no variables, and each beginning has its end. Other macros with such a name can mean more |
| `extern "C"` added or removed around a function with a body or a variable | the repository has no C++ file, or a declaration of the same name stands between the brackets of an `extern "C" {` on both sides or in a file that did not change, or the name is `static`, a constant or a method |
| `extern "C"` added or removed around a declaration | the repository has no C++ file, or the function is in a `.c` file on both sides. When it is removed, the answer asks you to look, because a C++ file that uses the function would not link |
| An `extern` line for a variable | the variable is on the other side with the same type |
| A `#warning` or `#pragma message` in an old header, or a macro line like `LIB_DEPRECATED_HEADER("use b.h")` with `DEPRECAT` in its name and a string | the header gave its code away and has only includes left. The answer asks you to look, because `-Werror` makes an error of it. `#error` is not accepted |
| An `#error` line copied, or a `static_assert(false, "...")` | it stands in a new file that received code, under the same `#if`. The answer asks you to look, because that file stops the build too now |
| An `#error` line that names its header | the header has a new name, the text has the new name in its place, and everything else in the text is equal. The `#if` around it may ask for one other macro. The answer asks you to look |
| Another version control id, `$Id: ...$` or the same with another word, in a string | everything else is equal. The text between the dollar signs has to look like one that CVS writes. A line with nothing but such an id may also come with a new file and go with an old one |
| `DEFINE_TEST_MAIN(x);` or another macro with the word `MAIN` in its name copied | it is the last code of a new source file that received code and has no other `main`, and an old file had the same line. The answer asks you to look |
| A copy of `main` | it stands in a new source file that received code, and an old file had the same one. The answer asks you to look |
| Code under `#if 0` changed | always, it is never compiled and counts as a comment |
| An `#undef` removed | the `#define` went to another file and the old file no longer uses the name. The answer asks you to look |
| `#pragma mark`, `#pragma - Name`, `#pragma region` and `#pragma endregion` | always, they are for an editor and count as comments |
| `#ifdef A` inside of `#ifdef A`, without an `#else` | no line in between defines `A` or takes it back. The tool does not look into headers for that |
| `#if 1` around code, or `#ifdef A` when its `#else` has nothing but an `#error` | always. Without `A` nothing was built. The `#error` itself is a line like others and may not come or go |
| `A<B<int> >` for `A<B<int>>` | always, but not in a `#define`. `operator> >` stays as it is |
| Other spaces in a `#define`, `(1<<8)` for `(1 << 8)` | always. `F(x)` and `F (x)` stay different, and so do `+ +` and `++`, `L "x"` and `L"x"` and other pairs that a space keeps apart |
| `#ifdef A ... #else` for `#ifndef A`, `#if A ... #else` for `#if !A` with one word, `#if defined(A)` for `#ifdef A`, other spaces in the condition | always, they are the same condition. The code between `#if 0 ... #else` and `#endif` stands under no condition |
| The include guard of a header removed | nothing but includes and a `#warning` is left in the header, and each names a header of this change that has a guard. The answer asks you to look |
| An include guard, or `#pragma once`, that comes to a header | no file has two `#include` lines for it. The answer asks you to look. With two such lines it is a no, because a list that is read twice on purpose is read once then. The tool does not look for ways through other headers |
| `"a" "b"` for `"ab"` | always, a compiler puts them together. Not when the first one ends in something like `\x1`, which could go on |
| `#pragma warning`, `#pragma GCC diagnostic` or `#pragma clang diagnostic` copied or removed | the other side has the same line, and the file got code or gave code away. They only switch warnings |
| An `#undef X` in front of a copied `#define X` | both stand in a new source file that received code |
| `friend` and `static_assert` under another access label | always, access means nothing for them |

These are always a no, even if the code inside is equal:

- `extern "C" {` under `#ifdef _cplusplus` instead of `#ifdef __cplusplus`, when the repository has a C++ file. A condition around the bracket has to have the word `__cplusplus` in it, or be the same as before. `#ifndef __cplusplus` does not count
- `#ifdef A` around the bracket that ends a namespace or a class, when the bracket that opens it stands outside of the `#ifdef`
- another class, another access label, another namespace
- another `#if` around the piece, also around an `#include` that stays in its file
- a new `#include` of a `.c` or `.cpp` file that did not change, when no old file of the change had the line, because it brings the code of that file
- another `#pragma pack` around a class, also one that a header leaves open
- another state of the pragmas named [below](#other-pragmas-with-a-state) at a function
- a function with a `static` variable in it that was `inline` in one header and is `static` in another, or the other way round. The `inline` one has one variable in the program, the `static` one has a variable in each file
- a file that asks for the include guard of a header, like `#ifdef OLD_H`, when no header of the change has this guard any more, see [below](#old-include-guards)
- `#include "x.h"` that went with its file to another directory, when both directories have an `x.h`, see [below](#a-header-next-to-the-file)
- `inline` or an attribute that a namespace lost or got. When code goes to a new file, `inline namespace v1` may be `namespace v1` there, as long as one place on the new side still has the `inline`
- `Q_OBJECT`, `Q_GADGET` or `Q_NAMESPACE` that came or went, even when another class has one
- a second copy, or one copy less, apart from the lines in the table
- a macro line without a semicolon that now stands before other code, because such a macro can belong to what follows. If the same macro also ends a scope or a source file somewhere in the change, or stands before a `namespace` or a `BEGIN_TABLE(x)` line, it needs nothing after it, and the answer only asks you to look. The same goes for a macro whose text ends with `}` or `;` in each file of the repository that defines it, or with another macro of this kind, up to eight steps. In a partial clone nobody looks for that. A line like `END_TABLE()` belongs to the lines before it, so any code may follow

Data members in another order are a yes with a note. The text only moved, but layout and initialization order follow it. Virtual functions in another order get a note too, because code that was built before finds them by their number.

Code that stays in its file can change its meaning when lines around it change places. The answer is a yes, and it asks you to look, in three cases: the last `#define` or `#undef` of a name before the code is another one now, a `static` function or variable of the file was replaced by one with the same name from another file, or a `#define` went to the other side of an `#include`, like `#define NDEBUG` behind `<assert.h>`.

Code that left an `#if` behind when it went to another file stays a no. The report counts these pieces, names the condition, and shows what may stand for it now: each `#include` of the new file in the change, with the `#if` it stands under or without one, and lines of the changed build files. A line that has both a name from the condition and the name of the new file comes first. If there is none, the line with the file is shown, together with the `if` and `else` lines around it, whatever they ask, and with the last line above it that has the name from the condition. An `if` that ended before that line is not shown. If nothing in the change names the file, the report says so. The tool does not read the build file as a build system does, so it does not say that the two are the same. It knows the `if` lines of CMake, GNU make, BSD make, Automake and Meson. When they do not add up in a file, it shows none of them.

An `#include` may name a file with a longer path than the repository has, `big/tree/lib/a.h` for `lib/a.h`. Some repositories are one directory of a bigger one. The whole path in the repository has to be the end of the name, and it needs a directory in it. When no file has the name of an `#include`, one with other small and capital letters counts, `SubPic/x.h` for `subpic/x.h`, because Windows and macOS find it. Words behind the name, `#include "a.h" for X`, and a second quote mark mean nothing, because compilers skip them.

A name that a macro writes, `#include LIB_CONFIG_FILE` or `#include PLACE(x.h)`, counts as it stands. It is fine in another file when an old file of the change had the same line, and a no otherwise.

A declaration that moved and has another parameter name now, `f(int)` for `f(int size)`, stays a no when the function itself is not in the change. A new declaration with another name than the function has stays a no too, because the name may be a slip. A compiler reads none of these names, so the report counts such declarations. Names that changed places, `f(int h, int w)` for `f(int w, int h)`, are not counted as such.

An Arduino sketch, `.ino`, is read as a C++ source file. `.pde` is not, because Processing uses it for another language.

Assembler projects use `.inc` too. Such a file is listed and not read when it has a line like `.byte 1`, `Name::` or `%define X`, and no line that ends with a semicolon or a curly bracket.

A symbolic link and a submodule are listed and not read, whatever their names are. When a source file becomes one, its code is gone from there, and it has to be in another file of the change.

In Objective-C, `@interface`, `@implementation` and `@protocol` are scopes like a class. Methods and properties are pieces, and their order means nothing. The instance variables in braces are one piece. A method that goes to another class is a no. C code between two methods counts as outside, but a macro line stays with its class, because it may stand for a method. `extern "C"` around a type, a macro or a preprocessor line means nothing, but around a function type it does.

A method may go from the class to a category of it, back, or from one category to another, and a category may get another name. This is how a big Objective-C file is taken apart, and the runtime puts all of them into one class. The answer lists it under "look at these yourself". Two things are left to look at: a linker leaves a category in a static library out unless it is told `-ObjC`, and an unchanged file may have the same method in another category. When the change itself shows two methods with one name in one class, the answer is no, because the loading order decides which one runs. `+load` and `+initialize` stay a no for the same reason. A property may go between the class and its extension `A ()`. In a named category the compiler makes no variable and no methods for it, so there it may only go when its methods have bodies on both sides of the change, one for a `readonly` property and two for others. A category that names a protocol says more than its methods do, so it may not come or go.

An include guard may have includes in front of it and behind it in a header, and in front of it an `#if` with nothing but an `#error` in it, and it may stand inside an `#ifdef` whose `#else` has only an `#error`.

An include guard around a part of a header counts as one when its name ends like the name of the file: `DIR_NAME_H` or `NAME_H_INCLUDED` for `name.h`. `#ifndef HAVE_X` followed by `#define HAVE_X` looks the same, but it asks whether somebody else has the code, so it is a condition like others.

A macro alone on its line, without brackets, usually belongs to the code after it, like `MY_EXPORT`. When a namespace, an `#include` or the end of the file follows, it stands for itself. If it has `BEGIN`, `END`, `PUSH` or `POP` in its name, a file that received code may get a copy.

A macro line without a semicolon has to stay before the same code. An `#include` or `#define` that came or went in between does not count. `row(a, 1)` counts as such a line when the one before or after it starts with `row` too. Lists for a macro are written like that. A part of one may go to another file when the text of the macro ends with `}` or `;`, as in the list above. For `{#a, b},` it is a no, because the order can mean something.

A new function whose body was cut out of an old one, or a function that was put back into its caller, stays a no. Both functions did change. The report pairs them up, so there is only the difference left to read. The body counts as cut out when at least 60 % of its tokens come from one stretch of the other function and are gone there.

Code that moved to another place and got or lost a namespace in front of a name, `Twine` to `llvm::Twine`, stays a no. The two names are usually the same thing, but only a compiler can tell. The report says when that is all the difference. Another namespace in the place of the old one is not counted as such.

The question about unchanged files with the same `#include` line needs all files of the old commit. In a partial clone git would download them one by one. There the tool sorts them by their distance from the changed files, fetches the first 300 in one go, and 700 more when the line is in none of these. A line that is found counts like in a full clone. When all files of the repository have been read, the answer counts too. Otherwise the answer stays a no, and the report names the reason and how many files were read. The files stay in the clone, like all others that git fetches. This is the only thing that the tool changes in a repository. When the settings of the clone itself name a program that git would run for a fetch, like `core.sshCommand`, or a rule for `protocol.allow`, the tool stops with 2.

## Methods outside of their class

A method that leaves the body of its class has to spell more than inside. Its class may be a template, and names that the class knows need their full path. The class still declares the method, and a compiler stops when the two do not fit. So the definition counts like the declaration, and that one has to be the same as before, word for word. This is so when all of these hold:

- The class is in the change and declares a method with this name, these parameters and the same words behind them. When two declarations fit that differ in their type, the tool does not choose.
- `template <class T, int N>` in front is the line of the class without its defaults, and `List<T, N>` has the same names in the same order. Other names, or `List<int, 3>` for one case, are a no.
- The return type differs only in `typename`, in the class, the namespaces and classes around it, and in the bases that the class names. `Base::State` is fine when the class says `: public Base`, `Other::State` is not. `List<T, N>&` is `List&` inside.
- A macro in capitals that stands first in the declaration, like `Q_INVOKABLE`, may be missing. One that only the definition has, like `LIB_INLINE`, is a no, unless it only means `inline`, see the table.

## Files that are included inside of a namespace or a class

`namespace n {`, then `#include "list.ipp"`, then `}`. The code of `list.ipp` belongs to `n`, and nothing in the file says so. The same goes for `struct A {`, `#include "methods.inc"`, `};`.

- For a file of the change the tool looks at each `#include` line that can mean it, also in files that did not change. When all of them stand in the same namespaces and classes, these count for the code of the file, over any number of files of the change. So code may go from `n` to `list.ipp` when the line stands where the code was, and it is a no when the line stands behind the `}`.
- In a class the label in front of the `#include` line counts too. The file is read as a part of the class, so `public:` in it works. When it ends under another label than it started with, and that is new, the answer is a no, because the code after the `#include` line gets that label.
- When the lines do not agree, the code has a place of its own, "none or n". It may go to another file that is included in the same places, and nowhere else.
- When a line can mean two files, nobody knows. If the lines do not agree then, the file counts as it is written.
- Files that did not change are read only when a line of the change stands inside of something, or when a header without an include guard is in the change.
- A file that is included inside of a function, an `enum` or a list counts as it is written.
- `#include <x.h>` or a header that is not in the change may not go out of a namespace or into one. Its code would get other names. This is a no when no line of the change has it in the old namespace any more.
- In a partial clone the tool cannot see who else includes the file. When a line of the change stands inside of something, code may not leave the file or come into it. Otherwise the file counts as it is written.

## Objects that look like declarations

`T name(...);` declares a function when types stand between the brackets, and makes an object when values do. The tool looks at each parameter. A literal, `&x`, `a.b`, `a + b` or `nullptr` is a value. `const T&`, `T name`, `T*`, `int` or `...` is a type. `foo`, `a::b`, `make()`, `a[1]` and `a * b` can be both. The line is a declaration only when no parameter is a value and at least one is a type. A function that returns `void`, takes nothing, or has `const` or `noexcept` behind the brackets is always a declaration. For `a * b` the return type decides: nobody makes an `int` or a pointer that way, so `int f(T *p);` is a declaration.

`template int f<int>(int);` makes code, and so does a declaration with an `alias` attribute. A second copy of them is a no.

## `#pragma pack`

The layout of a class depends on the `#pragma pack` that holds where it ends. This is also so for a class inside a function. The tool follows `push`, `pop` and plain numbers through a file, and `pshpack1.h` and `poppack.h` too. A line under an `#if` counts with its condition. When both branches of an `#if` have such a line, they count as one step.

`#pragma pack(push, before)` gives a place a name, and the number stays as it was. A word in capitals may be a macro for a number, so it counts as one. `#pragma options align=packed` of Apple is followed in the same way, and each such line lasts until `align=reset`.

## Headers that leave a pragma open

Some projects have a `pack_on.h` with nothing but `#pragma pack(push, 1)`, and a `pack_off.h` with the `pop`. Others forget the `pop`, or say `#pragma GCC optimize` in a header for all code that comes after it. The state holds for the file that includes the header.

- For each `#include` line the tool reads the headers that it can mean, and keeps what is open at their end. It treats the `#include` like these lines. This is so for `#pragma pack` and for all pragmas in the next section.
- A file next to the one with the line wins. When the line can mean several files that do not leave the same, nothing is said.
- One header can do both, push when a macro is set and pop when it is not. Nothing is said about it either.
- A header can also get the state from one that it includes itself, over any number of steps. The report names both, `#pragma pack 1 from on.h through far.h`. When such a line stands under an `#if`, like `_MSC_VER`, there is a note and not a no, once for each such header, because half of the files may have it.
- When two headers of a file include the same third one, its options count once, because it has a guard.
- A state that comes with more than 4,000 characters of conditions is cut to its values, `"g",off under '#if'`.
- When more than 100 pushes and pops are left open at the end of a header, nothing is said about it. They come from one line that many headers hand on.
- When a name can mean two files, and one of them would give the other side the same state, there is a note and not a no.
- `pshpack1.h` and its relatives count by their name only when the repository has no such file.
- A file that received code may get one more `#include` of such a header, because the state of each class and function is compared.
- In a partial clone only the headers of the change count, because git would download the others.

## Headers between two such lines

It also goes the other way: a file says `#pragma pack(push, 1)`, then `#include "types.h"`, then `#pragma pack(pop)`. The classes in `types.h` are packed, and nothing in `types.h` says so.

- For a header that code went to or came from, the tool looks at each file that includes it and reads what holds at that `#include` line. When all of them have the same state there, it holds at the start of the header. This goes on over any number of headers, and it counts lines of the file itself and headers like `pack_on.h`.
- So a class may go from between two pragma lines to a new header that is included at the same place. When it goes to a header that others include without such lines, the answer is a no, and the report names the file: `#pragma pack 1 from a.c, which includes types.h`.
- When the files do not agree, there is a note if one of them gives the other side the same state, and nothing if both sides are like that.
- A state from a line under an `#if` is a note, once for each file with such a line.
- An `#include` that stays in its file and has another state around it now is a no, if the header has a class or a function that the pragma says something about, and if only one file has that name.
- A header that did not change can get another state too. `a.c` has `#include "types.h"` between two pragma lines, `types.h` includes `more.h`, and that line goes to `b.c`. The classes in `more.h` are not packed any more. This is a no, `more.h did not change, but it stands under no #pragma pack, was under #pragma pack 1 from a.c`. The tool looks at it when only changed files include `more.h`, or headers that only they include. When some other file does, both states were there before or are there now, and nothing is said.
- The files with these lines may use a macro, `PACK_BEGIN`, that no changed file has. The tool takes such macros from all files that have a followed pragma in them.
- Nothing is said when the header has such lines itself and its code gets the same state with them, or when both sides have the same state and only the `#if` lines around it differ.
- A compiler starts with a `.c` or `.cpp` file, so nothing holds at its start.
- Nobody knows which `#include` of a header with a guard comes first. The tool takes all of them as if each could be.
- One case has no rule. `a.c` and `b.c` both have `#include "types.h"`, only `a.c` has `#pragma pack(push, 1)` in front of it, and a function goes from `a.c` to `b.c`. It sees another layout of the classes in `types.h` then, and the answer is a yes without a word about it. A rule for it had nothing to say in 16,152 commits, so it was taken out again.
- In a partial clone nobody looks.

## Other pragmas with a state

The same is done for `GCC visibility`, `GCC optimize` and `GCC target` with `push_options`, `pop_options` and `reset_options`, `clang attribute`, `clang optimize`, `optimize` and `float_control` of Visual C++, `clang fp` and `runtime_checks`, `STDC FP_CONTRACT` and `STDC FENV_ACCESS`, and the segments [below](#segments). The state has to be the same at each function on both sides. `GCC visibility` also counts for variables, classes and declarations outside of classes, and `clang attribute` for all code, because its `apply_to` can name everything. The report names each way between two files once. Other pragmas are not followed.

`managed` and `unmanaged` of C++/CLI, `fenv_access` and `fp_contract` of Visual C++, and `omp declare target` up to `omp end declare target` are followed in the same way.

`init_seg` of Visual C++ says when the objects after it are made. It counts for variables outside of classes that run code at the start of the program, like `Log log;` or `Log log = make();`, and not for `int n = 1;`. The tool does not know the types, so a plain `struct` without a value counts as well. `execution_character_set` counts for code with a string or a character in it that is not ASCII, or that has a `\u`. `L"..."` and `u8"..."` do not depend on it.

`bitfield_order`, `ms_struct` and `vtordisp` are not followed, because hardly anybody uses them.

Some lines say something about one function:

- `omp declare simd`, `omp declare variant`, `acc routine`, `interrupt`, `always_inline`, `noprolog`, and lines with an equals sign like `optimize=low`, `inline=forced`, `location=` or `type_attribute=` belong to the function, declaration or variable after them.
- `weak f`, `alloc_text(PAGE, f)`, `init(f)`, `fini(f)`, `acc routine(f)`, `INTERRUPT(f, IRQ)`, `CODE_SECTION(f, ".x")` and their relatives name it, and the line can stand anywhere in the file.

When the function goes and the line stays, or the other way round, the answer is a no.

A macro that is written with `_Pragma` or `__pragma` and nothing else counts like the lines it stands for, `PACK_BEGIN` for `#pragma pack(push, 1)`. The tool looks for the `#define` in the changed files and in all headers of the new commit that have a `_Pragma` in them. In a partial clone only the changed files count. It tries names that say what they do, with `PACK`, `PUSH`, `BEGIN`, `END`, `PRAGMA`, `OPTIMIZE` or something like that in them. A macro with a pragma under one `#if` and something else under another counts as the pragma. A file that received code may get a copy of a pair like `X_PUSH` and `X_POP`, because the state of each function in it is compared.

`_Pragma("pack(1)")` and `__pragma(pack(1))` say the same as `#pragma pack(1)` for the code behind them. This is so for all pragmas that are followed, for `push_macro` and `pop_macro`, and for those that only switch warnings. A line that changes from one spelling to the other is still a no. Others, like `_Pragma("omp declare simd")`, belong to the code after them.

`GCC optimize`, `GCC target` and `clang attribute` add up. After `#pragma GCC optimize("O3")` and `#pragma GCC optimize("unroll-loops")` both hold, and the order counts, because the second line can take back what the first one says. `#pragma clang attribute NAME.push` ends only at the `pop` with the same name.

A new file that has a copy of `#pragma GCC visibility push(hidden)` and its `pop` around the code it got stays a no, because of the second `pop`. The tool could accept the pair, but in no commit that was looked at is this all the difference.

`#pragma clang fp contract(fast)` and `#pragma runtime_checks("s", off)` say something about one option each, and the others stay as they were. `runtime_checks` with an empty string means all three of its letters.

A function with a `static` variable that goes between a header and a source file, and is `static` in the header, gets a note: how many variables there are depends on how many files include the header.

## Segments

`#pragma data_seg(".shared")` of Visual C++ puts the variables after it into another segment, and programs share memory that way. `bss_seg`, `const_seg` and `code_seg` do the same for other things, and `#pragma clang section bss="" data="" rodata="" text=""` sets each of the four in one line. The tool follows them with `push` and `pop`. A name in `push` or `pop` is not looked at, and neither is the class of a segment.

- `data_seg` counts for variables with a value, `const_seg` for `const` and `constexpr` ones, and `bss_seg` for all variables, because a value of 0 may go there too.
- `code_seg` counts for functions, and the other three for functions with a `static` variable.
- An `extern` line without a value has no place in memory, so nothing counts for it.

## A macro in another header

When `#define X` goes from `a.h` to `b.h`, a file that includes only `a.h` and says `#ifdef X` takes the other branch from then on, and no compiler says a word. The tool looks for such files in the whole new commit. It is a note and not a no, because the tool does not know the include paths of the build and does not look at the `#if` around an `#include`.

- For each macro that has a `#define` in other files of the change than before, it collects the `#if`, `#ifdef`, `#ifndef` and `#elif` lines with that name. A line that came to its file with this change does not count.
- Then it follows all `#include` lines. The note comes when a source file reads the question, had the macro for sure and cannot have it now, or the other way round. A name in an `#include` that can mean two files is neither.
- `#ifndef X` in front of `#define X` asks whether somebody else has a value. When nobody else had one before or has one now, there is no note.
- A macro that also has an `#undef` in the change is a helper for a few lines, so it is left out.
- In a partial clone nobody looks, because git would download the whole repository.

## A question in another file

The macro can also stay where it is, and the code with `#ifdef X` goes to a file that does not get `X`. For each `#if`, `#ifdef`, `#ifndef` and `#elif` line around or inside a piece that went to another file, the tool looks where the names are defined, in the whole repository, and follows the `#include` lines as above. This is a note too.

- There is a note when the old file had the macro for sure and a source file that reads the new one cannot have it, or the other way round. When both have it, but from different files with different values, there is a note if the line asks for the value, like `#if X > 1`.
- `config.h.in`, `config.h.cmake` and their relatives stand for the `config.h` that a build step writes from them. `#undef X` and `#cmakedefine X` in them count as a definition.
- Without such a template nobody knows what `config.h` defines. For names that start with `HAVE_` or `SIZEOF_`, which configure scripts write, there is a note when the old file includes a `config.h` that is not in the repository and the new file does not.
- Other names that no file of the repository defines may come from the command line, so nothing is said about them.
- A macro with an `#undef` somewhere in a source file is left out, and so is `F(1)` in an `#if`, because a compiler stops when `F` is gone.
- In a partial clone nobody looks.

## A header next to the file

`#include "util.h"` means the file next to the one with the line, before any include path counts. After a move from `a/` to `b/` the same line can mean `b/util.h`. The tool looks whether the two directories have such a file.

- When both have one, the line names another file now. If the line went there with its file, the answer is no. If it is a copy in a file that received code, it is like a new include, and the answer asks you to look.
- When the header went the same way, or the old one has only includes left, nothing changed. When only a part of its code went, there is a note.
- When only the new directory has one, the old file found its header through an include path. If another file of the repository has that name, there is a note.
- Two files with the same text count as one, and a link counts as the file it may point to.

## `push_macro` and `pop_macro`

Between `#pragma push_macro("min")` with an `#undef min` and `#pragma pop_macro("min")` the word `min` is no macro. Code that leaves these lines, or comes between them, and has the word in it may mean something else then. The tool follows `#undef`, `#define` and these two pragmas through each file, and the answer asks you to look when another line holds for the word now. For code that goes to another file this counts for each `#undef` before it, also without `push_macro`. `assert` asks for `NDEBUG`.

A new file that got a copy of these lines around its code stays a no, because of the second `pop_macro`. In no commit that was looked at is this all the difference.

## Old include guards

When a header gets another guard or goes away, a line like `#ifdef OLD_H` in another file has another answer from then on. The tool looks for such a line in the changed files, and with `git grep` in all other files of the new commit. A file that did not change and asks is named in the report, and the answer is no.

- `#ifndef OLD_H` around the `#include` of a header that has a guard itself, or nothing but includes, is no such question. It saves the time to open the file.
- A file that has the same guard, `#ifndef OLD_H` with `#define OLD_H` behind it, does not ask. When there is such a file, a question in a third one gets only a note, because nobody knows which of the two headers it means. When the file is a header itself, there is a note about that as well. Until now a compiler skipped one of the two when a file included both.
- Files that are not C or C++, like assembler or a list of symbols for the linker, can ask too. They get a note.
- In a partial clone `git grep` would download the whole repository. The report has a note there that nobody looked.

## Preprocessor lines

A preprocessor line is one token for the comparison. When a `#define` with the same name is on both sides, the report takes both lines apart and shows only the words that differ. For a line of more than 160 characters it shows the words around the spot. Two macros with different names are never put together.

## Several common ancestors

Two commits can have more than one common ancestor, when two branches were merged into each other. The tool takes the first one, as `git diff A...B` does, and says that there are others.

## How git is started

The tool runs one other program, git, and no shell. It goes through `PATH` itself and skips everything that is not a full path: `.`, an empty entry, `bin`, and on Windows also `C:bin` and `\bin`. So a program in the current folder does not run, also when Windows would take it first. `tests/command_line.cmake` puts a false git into the current folder and looks whether it ran.

Settings of git can change what it prints. The tool switches colors and columns off for `git grep`, runs git in the C locale, and takes `GIT_LITERAL_PATHSPECS`, `GIT_GLOB_PATHSPECS`, `GIT_NOGLOB_PATHSPECS` and `GIT_ICASE_PATHSPECS` out of the environment. It also tells git to run no hooks of the repository, to ask no `core.fsmonitor`, and to start no cleanup. All tests in `tests/command_line.cmake` run a second time with settings that change what git prints. When git ends with an error, the answer is an error too, because a missing line can be the reason for a no.

A folder that `PATH` names in full counts, even when it is the current one. Somebody has put it there.

## Files that cannot be read

A carriage return in the middle of a `//` comment or of code under `#if 0` stops the reader. Some compilers start a new line there and see code, others do not.

When the brackets of a file do not add up, the tool reads it once more and lets every `#if` without `#else` leave the brackets as they were before it. That is accepted only when each condition closes what it opened. `extern "C" {` under `#ifdef __cplusplus` with an `#else` counts as open, like the same lines without the `#else`. A file that still does not add up is never guessed at.

Such a file does not always make the answer "cannot tell":

- The same file on both sides, also under another name, needs no reading when every token in it is equal. If the reader stopped at a character, the text has to be equal, because it does not know what comes after.
- A piece of the other files that is missing on one side is searched for in the unreadable files of that side. When it stands there token for token, the report only counts it.
- The answer is no when a function, an enum or a macro is certainly without a counterpart. For a function only the body counts, because the head may differ in ways that are accepted. The body must not stand in any unreadable file of the other side, and all of these files have to be split into tokens to their end. Bodies with an `#include` or a version control id do not count, because these may change on the way.

Everything else stays "cannot tell". A lost default argument, for example, can be in a declaration that nobody could read.

The functions in front of the broken one could be compared too, but the tool does not do that. The place where the brackets stop to match can be far behind the mistake, so the code in front of it may have been read in the wrong scope.

## Split

`rsmovedonly split` looks for a state between the two sides: the code is where the new side has it, and is written like on the old side. `src/split.cpp` proposes one, and the comparison that all of this page is about decides.

- Both sides are cut into the pieces that the comparison uses, each with the comment above it. Pieces that share a line stay together. An old piece belongs to a new one when the tokens are equal, then when the report of the whole change says so, then when kind and name are equal.
- A file that is on both sides starts from its old text. Pieces that left it are taken out, and pieces that came are put next to the neighbours that they have on the new side. A new file starts from the text of the old one that most of its code comes from, when that one is gone, and from its new text otherwise.
- A moved piece that was changed gets its old text, with the indentation of its new place. When the head had to change with the place, like `void A::f()` outside of its class, it is the new head with the old body.
- New code stays out. Code that is gone stays in, and a member that is gone goes with its class. What the report calls accepted, a declaration or an `#include` for the moved code, comes with the move.
- Files that no code leaves or reaches keep their old text, apart from such a declaration or `#include`.

The answer for this state names what does not fit. That piece is tried in another way, and after that its move is given up, so it stays at its old place in the first patch. With all moves given up the state is the old side, so this ends. There are at most 24 rounds. The tool may give up a move that somebody could have separated by hand, and it does not say which ones.

The answer is the one of `rsmovedonly --direct BASE MIDDLE` with a real commit. That commit is in a repository of its own in the folder for temporary files. It borrows the objects of yours through `objects/info/alternates`, and git writes only the new ones, as a pack. No command that writes single objects runs there: when git is about to write an object that the borrowed folder has, it leaves that one alone but gives it a new time. The first version of this command did that. The patches are tried in a second temporary repository that borrows nothing. Both are removed at the end.

Ctrl-C, `kill`, a closed terminal and an error like a full disk end the running git first, and then what `split` made is removed: the temporary repositories, a patch that is there without the other one, and the folder after `-o` if it is new. On Windows git runs in a job of its own, because the `git.exe` that people have in `PATH` starts another one, and both have to end. An error with the exit code 2 never leaves patches behind. Against `kill -9`, a crash of the program or a power cut nothing helps. Then a folder with a name that starts with `rsmovedonly-` can stay in the folder for temporary files, and it can be deleted.

A hook of git sets `GIT_DIR` and `GIT_INDEX_FILE`, and these would lead every git command back to your repository. `split` takes such variables out of its environment after it has read the change. It does not run when the folder for temporary files is inside of the repository. Whether one folder is inside of another one is a question for the file system, not for the letters of the names: `C:\Code` and `c:\code` are the same folder.

The temporary repositories are not bare, although no file is ever checked out in them. Some people set `safe.bareRepository=explicit`, and then git does not work in a bare one.

Files that are not C or C++ are in the second patch, because nobody can say whether they only follow the move.

## Before the commit

`--staged` and `--worktree` make a commit of the new side and compare it like any other. That commit is in a temporary repository, like the one of [split](#split), and the report says "what is staged" or "the files as they are" instead of its name. So all rules of this page count, and the answer is the one that the real commit would get.

- `--staged` reads the index. `git commit -a` and `git commit FILE` give a hook an index of their own in `GIT_INDEX_FILE`, and the tool reads that one then.
- `--worktree` reads the files. Changes in files that git knows count, whatever kind of file it is. Of the files that git does not know, only C and C++ files, build files and templates like `config.h.in` count. The others are most often notes and build output. Ignored files never count.
- git may turn the ends of lines around when it takes a file. `--worktree` does the same: it takes the carriage returns away where `git ls-files --eol` and the settings say that git would. Other filters are programs that the settings name, and the tool runs none of them. A C++ file that goes through such a filter counts as it is on the disk.
- A link counts as a link. The tool does not read what it points to. A folder that is a repository of its own is not looked into.
- With files that have conflicts there is no answer, because the index has no single version of them.
- Everything is compared with the point where `HEAD` left `BASE`, or with `BASE` itself after `--direct`. Without `BASE` it is `HEAD`. During a merge this is the branch that you are on, so all of the other branch counts as changed.
- In a partial clone git would have to fetch files, so the tool stops.

`git` can write to a repository when somebody only asks: it brings the times of files in the index up to date. The tool switches that off with `--no-optional-locks`.

## Two folders

`--folders OLD NEW` puts both folders into a temporary repository and compares the two commits.

- All files count, because a file that did not change can have the `#include` or the macro that a rule asks for. Files and folders with the name `.git` are left out, in any mix of capitals.
- `.gitignore` does not count here.
- Links are kept as links and not followed. OLD and NEW themselves may be links. Pipes, sockets and devices are left out, and nothing is said about them.
- The rights of files do not count, because archives often lose them.
- When a file or a folder cannot be read, there is no answer.
- One folder may not be inside of the other one, and the folder for temporary files not in one of them.
- `split` does not take folders.

## The machine code

`rsmovedonly objects OLD NEW` reads the object files of two builds. `src/object.cpp` reads the three file formats, `src/machine.cpp` finds where an instruction ends and where its numbers are, and `src/objects.cpp` compares.

Each function and variable that has a name becomes a form without addresses. Two are the same when their forms are.

- An address in the code is replaced by what it stands for: a name and the distance from it, or the content when the compiler made the name up. So `"a"` is `"a"`, whatever number it has in the file. This goes on inside of tables that have addresses themselves, like the one of a `switch`.
- A jump inside of a function becomes the number of the instruction that it goes to. Short and long jumps are the same, and instructions that only fill space do not count. The assembler often fills in a call to a function of the same section itself. This is the same as one that is left to the linker. So is the address of a function that comes out of the table of the linker, or out of a `.refptr.` constant of GCC for Windows, because the function is in another file now.
- Which exceptions a function catches, and for which of its calls, counts too.
- A variable is its content, its size and whether it can be written. Object files for Windows and macOS do not have the size of a variable. There it goes up to the next one, and zeros at its end do not count.
- When a function or variable stands in a section whose name comes from the code, that name counts.

How the two sides get together:

- Names are compared without what a compiler adds: `count.1234` is `count`, `f.part.0` is `f.part`. A function or variable that was `static` and is not any more, or the other way round, keeps its name.
- When several object files have a function of the same name, each different version of the old side has to be there on the new side. How many copies there are does not count.
- A `static` function or a constant that somebody uses has to be the same one, not only one with the same name. When `f` goes to a file that has another `helper`, the report says so at `f`.
- A `static` variable that can be written is more than its content, because functions share it. When they did and now each file has its own, the report has the variable. The same goes for a variable that all files shared, and for the `static` variable of an inline function: the linker takes one of those for the whole program, and of a `static` function each file has its own.
- `thread_local` counts, also when nothing in the build uses the variable.
- When a function is the same but uses one that is not, only the second one is listed, and the first one is counted.
- Inline functions that only one side has are listed, but they do not change the answer. A compiler writes a copy of them only where it needs one.
- Functions that run before or after `main` have to be the same ones.

Three things are listed apart and do not make the answer `DIFFERENT`:

- A text that is the path of a source file, like `"src/a.c"`, and is another such path now.
- A number that goes into a register, when it is the line of the source. The tool believes this when the call behind it is the one of `assert`, when the same call gets the name of a source file, or when the debug information of both sides says that lines of the function before and after it went just as far. Other changed numbers are differences. A macro of your own that hands over `__LINE__` without `__FILE__` is one then, unless you build with `-g`.
- An address that can be the end of one variable or the start of the next one. A loop over an array uses its end, and the file does not say which of the two is meant. It is only accepted when the function uses the first variable too. A place up to 64 bytes in front of a variable is the same kind of question, a loop that counts from 1 uses it.

What it does not see:

- Code that is not in the build, because it stands under an `#if` for another system or because its file was not compiled.
- Data that nothing refers to and that has no name, for example entries that a macro puts into a section of its own. Code without any name, from `asm` outside of functions.
- The alignment of variables, and whether a name can be seen by other files.
- The order in which functions of one file run before `main`.
- Two programs in one build that both have a `main` are looked at together. When their code trades places, the answer is the same.
- What the linker does, like the order of initialization.
- A function on ARM that has a `switch` with a compressed table can differ when it stands at another place in its section, because loops get other space in front of them. GCC for ARM also puts variables of a file together and counts from the first one. `-fno-section-anchors` switches that off.
- GCC for Windows leaves out the names of `static` functions that start with a capital `L`. Their code counts as a part of the function before them.

What differs without a mistake, also with `-O0`:

- A compiler knows that a function throws nothing when it has seen its body before the call. When the body is in another file, or further down, the caller gets another table of exceptions or some instructions more.
- GCC for x86-64 can take some bytes more on the stack around a call of a function that is not in the same file or not `static`.
- On ARM the way to a variable or a table of virtual functions in another file has one instruction more.
- Functions with a number in their name, from `__COUNTER__` or from a script that writes code. When one comes or goes, the ones behind it have other numbers, and the tool compares the wrong ones.
- A build that puts the commit, the date or the folder of the source into a text. `--coverage` puts a new number into each object file.

A broken object file cannot be read, and then the answer is `CANNOT TELL`, unless a function that both sides have differs anyway. Every size and offset from a file is checked before it is used, and a file that would take too long is given up. The same goes for files from link time optimization, for libraries and programs, and for processors that the tool does not know.
