# What counts as a move

The answer is yes only when every piece of the old code is found in the new code and nothing is left over on either side.
A piece is a function, a class head, one class member, a variable, an enum, a macro, or one of the smaller lines in between.

These differences are accepted, and the answer lists each of them:

| Difference | Accepted when |
|---|---|
| `static`, `inline`, `extern` in front of a function or variable outside a class | everything else is equal |
| `Class::` in front of the name, or the same path spelled as a namespace block | the full path is equal |
| A declaration added or removed | the function is on both sides, with the same types, parameter names, defaults, `virtual`, `noexcept`, access label and macros |
| `f` in the global namespace becomes `N::f`, or the other way round | the file with the short name says `using namespace N;` |
| Leaving or entering an unnamed namespace | the namespaces around it are equal |
| An `#include` added | an old file had it, it is a standard header, or it names a file of this change. If it names another file of the repository, or an outside header that some unchanged file includes with the same line, the file has to be new, give or receive code, or have included a file that gave code away. The answer then asks you to look |
| An `#include` removed | code left that file, or the line is still used elsewhere in the change |
| `class X;` or `template <class T> class X;` added or removed | the old code already used the name, and the line has no default arguments |
| Another path in an `#include`, also inside a function or an enum | the last part is equal, the new path exists (for `x.pb.h` or `x.grpc.pb.h` it is enough that `x.proto` does, for `x_generated.h` `x.fbs`, for `x.capnp.h` `x.capnp`), and the old path is gone or means the same file. For a name that ends in `.inc` it is enough that the repository has neither path and the code went from one file to the other. A build step writes such files, and the answer asks you to look |
| `using` lines | they are copies of lines that were there, or a source file says `using namespace N;` for code that stood in `N` |
| A `#define` copied | the file received code, the line and its `#if` are equal, and nothing that was in that file uses the name |
| A macro line without a semicolon or a `#pragma` copied | it stands before all code of a new file that received code, and an old file had the same line. The answer asks you to look. `#pragma pack` is not accepted. Frames like `QT_BEGIN_NAMESPACE` may stand anywhere |
| An `extern` line for a variable | the variable is on the other side with the same type |
| A `#warning` or `#pragma message` in an old header | the header gave its code away and has only includes left. The answer asks you to look, because `-Werror` makes an error of it. `#error` is not accepted |
| Another version control id, `$Id: ...$` or the same with another word, in a string | everything else is equal. The text between the dollar signs has to look like one that CVS writes. A line with nothing but such an id may also come with a new file and go with an old one |
| A copy of `main` | it stands in a new source file that received code, and an old file had the same one. The answer asks you to look |
| Code under `#if 0` changed | always, it is never compiled and counts as a comment |
| An `#undef` removed | the `#define` went to another file and the old file no longer uses the name. The answer asks you to look |
| `#ifdef A ... #else` for `#ifndef A`, `#if defined(A)` for `#ifdef A` | always, they are the same condition |
| `friend` and `static_assert` under another access label | always, access means nothing for them |

These are always a no, even if the code inside is equal:

- another class, another access label, another namespace
- another `#if` around the piece
- a second copy, or one copy less, apart from the lines in the table
- a macro line without a semicolon that now stands before other code, because such a macro can belong to what follows. If the same macro also ends a scope or a source file somewhere in the change, it needs nothing after it, and the answer only asks you to look

Data members in another order are a yes with a note. The text only moved, but layout and initialization order follow it.

Code that left an `#if` behind when it went to another file stays a no. The report counts these pieces, names the condition, and shows two things that may stand for it now: an `#include` of the new file under the same `#if`, and lines of the changed build files that have a name from the condition. A line that also has the name of the new file is preferred. The tool does not read the build file as a build system does, so it does not say that the two are the same.

An `#include` may name a file with a longer path than the repository has, `big/tree/lib/a.h` for `lib/a.h`. Some repositories are one directory of a bigger one. The whole path in the repository has to be the end of the name, and it needs a directory in it.

From `@interface`, `@implementation` or `@protocol` to `@end` is one piece. The tool does not know the rules for the inside, so it compares all of it token by token, and one method that moves is a no.

A new function whose body was cut out of an old one, or a function that was put back into its caller, stays a no. Both functions did change. The report pairs them up, so there is only the difference left to read. The body counts as cut out when at least 60 % of its tokens come from one stretch of the other function and are gone there.

Code that moved to another place and got or lost a namespace in front of a name, `Twine` to `llvm::Twine`, stays a no. The two names are usually the same thing, but only a compiler can tell. The report says when that is all the difference. Another namespace in the place of the old one is not counted as such.

The question about unchanged files with the same `#include` line needs all files of the old commit. In a partial clone git would download them one by one, so there the tool does not ask, the answer stays a no, and the report names the reason.

When the brackets of a file do not add up, the tool reads it once more and lets every `#if` without `#else` leave the brackets as they were before it. That is accepted only when each condition closes what it opened. `extern "C" {` under `#ifdef __cplusplus` with an `#else` counts as open, like the same lines without the `#else`. A file that still does not add up is never guessed at. The answer is then "cannot tell".
