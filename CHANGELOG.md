# Changes

## 3.1.0

Repairs only, nothing new.

- Started without standard input, like some programs start others, the tool ended with 2 and "git cat-file stopped early", because git did not get its questions. On Linux and macOS.
- `objects` left out files with the name `.o` or `.obj` that are empty or broken from the first byte on, and could say `SAME` without a word about them. They are in the list of files that could not be read now, and the answer is `CANNOT TELL`. A text file with the name `.obj`, like a 3D model, still does not count.
- The README says when a partial clone is refused, and why `objects` can find a line number, a commit or a date.
- What `objects` cannot tell apart is in [docs/decisions.md](docs/decisions.md#the-machine-code), and stays that way.

## 3.0.1

A security fix for repositories that you did not clone yourself, like a folder with its `.git` that somebody sent you. Please update. A clone you made with `git clone` is not affected, and neither is a pull request.

## 3.0.0

New: `rsmovedonly objects OLD NEW` compares the machine code of two builds.

- It looks for every function and variable of the old object files in all of the new ones, also when it went to another file, and says what is not the same: a number, an offset, the function that is called, the text of a string, a table.
- It sees what the text of the code does not show, like a class that has another layout because a `#pragma pack` is missing in the new file, a name that means another `static` function there, a variable that functions of several files shared and that is one in each file now, and a lost `thread_local`.
- Line numbers of `assert` and names of source files are listed apart and do not change the answer.
- ELF and Mach-O for x86-64 and 64 bit ARM, COFF for x86-64. It needs no compiler and no git, and it starts nothing.

`objects` as the first word is a command now. To compare with a branch of that name, write `refs/heads/objects`.

## 2.0.0

New: an answer before there is a commit.

- `rsmovedonly --staged` compares `HEAD` with what the next commit would have. In a hook it reads the index that git gives to the hook.
- `rsmovedonly --worktree` compares `HEAD` with the files as they are. New C and C++ files, build files and templates like `config.h.in` count too when git does not know them yet, unless they are ignored.
- `rsmovedonly split --staged -o DIR` writes the next commit as two patches.
- `rsmovedonly --folders OLD NEW` compares two folders. They need no repository, so two archives of a release are enough. git still has to be installed.

The first three take another commit than `HEAD` as `BASE`. All four only read: the new side goes to a temporary repository, and that one is removed at the end. [docs/decisions.md](docs/decisions.md#before-the-commit) says what counts.

## 1.0.0

New: `rsmovedonly split -o DIR BASE [HEAD]` takes a mixed change apart. It writes `1-move.patch`, in which code only goes to another file, and `2-rest.patch` with everything else. The tool gives its usual answer for the state between the two, and when that is not a yes, no patch is written. The repository is only read. The README has an example, and [docs/decisions.md](docs/decisions.md#split) says how it works.

`split` as the first word is a command now. To compare with a branch of that name, write `refs/heads/split`.

Fixed, on Windows:

- Names of folders with letters that the code page of the system does not have, and most letters outside of ASCII after `-C`. The tool did not find such a folder.

Fixed, this could end the program:

- A declaration with an empty place between its commas, like `T f(int a, );`, that is on one side only. 0.22.3 ends there without an answer.

## 0.22.4

Security:

- The action built the tool from inside of the repository that it checks. A file in that repository could stop the build, and a pull request could get a program of its own to run in the job. Then the answer is worth nothing either. The action builds in the temporary folder of the runner now. All earlier versions of the action have this problem, so please update the version in your workflow. The program itself, without the action, does not have it.
- In a partial clone the tool lets git fetch missing files, and git ran the programs that the settings of that clone name, like `remote.origin.uploadpack` or `core.sshCommand`. The tool stops with 2 now when the clone itself has such a setting. The same setting for all your repositories is fine. A `git clone` does not bring such settings along, but a folder that somebody sends you can have them.
- git runs no hooks of the repository for the tool any more.

Fixed, this changed the repository:

- After it fetched files for a partial clone, git could start its cleanup, `git gc`, which packs the repository again. It does not do this for the tool any more.

Fixed, this was a yes:

- The inputs `base` and `head` of the action took options. With `--version` the program ends with 0, and the action said yes.
- A second copy of a variable, a macro line or another piece without a body, in a new file, when a string in it has a dollar sign, like `"$5"`. The same when a file with such a copy goes away. The tool took each such string for a version control id. All earlier versions that know these ids have this.
- A `#pragma once` or an include guard that came to a header which some file includes twice, like a list of `X(a)` lines. It said nothing about such a guard. For other headers it is still a yes, and the answer asks you to look.
- A header that lost its include guard, when an unchanged file asks for the old guard and `.gitattributes` calls that file `binary` or `-diff`, which people do to keep generated files out of diffs. `git grep` skipped such a file. The same goes for other questions about words in unchanged files, like whether one of them declares a function inside of `extern "C"`.

Fixed, this was very slow:

- `extern "C"` that came or went around many functions. The tool asked git about each of them, and 3,000 functions took more than two minutes in a small repository. It is one question now, and the same change takes less than a second.

Changed, this is still a yes:

- `using std::abs;`, a `typedef` or `using namespace N;` that comes or goes in one file, when another file of the change has the same line. Code that stayed in the file can call another function then. The line was only listed as accepted, and now the answer asks you to look when this code uses the name.

## 0.22.3

Fixed, this could end the program:

- A header that leaves a `#pragma pack(push, 8)` open, and other headers that include it on many ways. Each way counted as one more push, and with a big library in the repository the numbers grew until all memory was used. A change of 210 lines needed more than 6 GB. It takes 29 MB and a second now.

## 0.22.2

Fixed, the settings of git could change the answer. This is so in all earlier versions:

- With `grep.column` some of what git found in unchanged files was lost, without a word. A no could become a yes, for example when a class leaves its `#pragma pack` in a file that did not change. The same with `GIT_LITERAL_PATHSPECS` and its relatives in the environment, which a program can set for what it starts.
- With `color.ui=always` or `color.grep=always` the same happened, or the tool stopped with an error.

The tool switches these off for its own questions now. When git cannot answer a question about the unchanged files, the tool stops with 2. Before, it took this for "no file has it".

Fixed, these were a yes:

- A source file that became a symbolic link or a submodule, with code that is nowhere else now. The tool only listed the file. The same for code that takes the place of a link.
- `#include <zzz/b.h>` in a new `b.cpp`, when neither the repository nor any old file has such a header. The tool took every header with the name of its file for the file's own one.

## 0.22.1

Fixed, these were a yes:

- An `#if` that came around the closing bracket of a namespace, a class or an `extern "C"`: `#ifdef A`, `}`, `#endif`. Without `A` the code behind it belongs to the namespace. The report calls it "the end of n under #ifdef A".
- `extern "C" {` under `#ifndef __cplusplus` in place of `#ifdef __cplusplus`, in a repository with C++ files.
- An `#include` whose header has another name now, when the line stands under another `#if` too.

## 0.22.0

Fixed, these were a yes:

- A method with a body that was `private` and is `public` now, or the other way round. Declarations and data members were always a no, but a method with its body was taken for a definition outside of the class, which has no such label. All earlier versions have this.
- `extern "C"` that came or went around a function with a body or around a variable, in a repository with C++ files. It is still fine when a header declares the name inside of `extern "C"` on both sides, or when nobody outside of the file sees the name.
- Code that leaves a file which is included inside of a class: `struct A {`, then `#include "methods.inc"`, then `};`. All code of the file belongs to `A`, and it counted as code outside. It does not matter whether the file with the class changed.
- Code that leaves a file which several others include in different namespaces or classes.

Fixed, these were a no:

- Methods of a class that go to a file which the class includes in its body, and back.

Fixed, this could stop the program:

- `#define A R"(` without the end of the raw string never came to an end.
- Thousands of classes or `#if` lines inside of each other needed all memory or minutes. More than 1,000 levels are an unreadable file now.

Changed:

- Control characters and characters that turn the direction of text around are printed as `\x1b`. A file name or a string could move the cursor and paint over the answer.
- The action tells the runner to read no commands while it prints the report. A file could be named `::error::x`.

## 0.21.1

Security:

- On Windows, a `git.exe` in the current folder ran in place of your git. The tool started git by its name, and Windows looks in the current folder before it looks in `PATH`. Somebody could put such a file into a repository, and it ran with your rights when you checked that repository from its own folder. All earlier versions have this problem on Windows, so please update if you use it there.
- On Linux and macOS the same could happen only with a `PATH` that has `.`, an empty entry or another relative folder in front of the folder of git.

Now the tool looks for git only in folders that `PATH` names with their full path, and starts what it found there by its full path. When there is none, it says so and ends with 2.

## 0.21.0

New:

- `namespace n { #include "a.ipp" }` puts the code of `a.ipp` into `n`, and the tool knows that now. A file that says `namespace n` itself and is included inside of `n` was a yes, although all of its names are `n::n::x` then.
- An `#include` that leaves a namespace or goes into one is a no, when its header is not in the change. This was a yes.
- `#ifdef _cplusplus` around `extern "C" {` in a new header, with one underscore too few, is a no. No C++ compiler sees the `extern "C"` then. This was a yes.

Fixed, these were a no:

- Code of a namespace that goes to a new file without one, when each `#include` of the new file stands inside of the namespace.
- `LIB_INLINE void C::f()` for `void f()`, when each `#define LIB_INLINE` of the repository is empty or says `inline`. Libraries that can be used as headers alone are written like that.
- `A<B<int>>` for `A<B<int> >`, which formatters change.
- A method that leaves a class template with a default like `class U = A<T>>`. The two brackets at the end were read as one.

The report names the class of methods like `A<B<int>>::f` now. Before, it had only `f`.

Fixed, this could end the program:

- Headers that include each other in several ways, when one of them leaves a pragma open under an `#if`, for example for one old compiler. The text of that state doubled with every header. A change of 21 lines took more than 6 GB of memory. It takes 34 MB and a second now.

## 0.20.0

Fixed, these were a no:

- A method that leaves the body of a class template, or goes back into it: `template <class T, int N> typename List<T, N>::Row List<T, N>::row()` for `Row row()`.
- `Base::State C::get()` for `State get()`, when `C` gets `State` from its base.
- `void C::f()` for `Q_INVOKABLE void f()`, when the declaration keeps the macro.
- A part of a list like `row(a, 1)`, `row(b, 2)` that goes to another file, when the macro makes whole lines of code. Before, only macros in capitals were read line by line.

Faster:

- Files with many `//` comments. A change in a repository with a header of 7.6 MB took 26 seconds and takes 4 now.
- Changes with many long generated functions. The report pairs new functions with the old ones they were cut from, and that took more than five minutes for some. It stops earlier now and says so. The answer does not depend on it.

## 0.19.0

New:

- `#include "lib/sub/upd.h"` is a no when the repository has all other headers of `lib/sub/` that somebody includes, and not this one. Before, it could pass as a header of an outside library. The report says it.

Fixed, these were a no:

- `__BEGIN_DECLS` and `__END_DECLS`, or the two of GLib, in a new header that only declares functions of `.c` files.
- `#pragma - Name` in Objective-C, which is `#pragma mark - Name` without the word.
- `x_ispc.h` when the repository has `x.ispc`.
- An `#include` line with a second quote mark at its end.

## 0.18.0

New:

- A header that did not change, but stands between two pragma lines on one side only. `a.c` has `#include "types.h"` between `#pragma pack(push, 1)` and `#pragma pack(pop)`, `types.h` includes `more.h`, and that line goes to `b.c`. The classes in `more.h` are not packed any more. This was a yes.
- `PACK_BEGIN`, `#include "types.h"`, `PACK_END` in a file that did not change. Before, only macros in the changed files counted.
- A new `#include "x.c"` of a source file that did not change is a no, because it brings the code of that file. This was a yes with a note.
- `import x;` of C++20 counts like an `#include`.

Faster:

- The programs that the tool starts run without a UTF-8 locale. With one, `git grep` needed minutes for some repositories with a big PDF file in them.
- `git grep` reads only C, C++ and Objective-C files, and no question goes to git twice.
- Files with a list of thousands of `{1, "a"},` lines, and changes with thousands of new functions or declarations.

Fixed, these were a no:

- Two equal macro lines in two files that both have a new path, like `FORWARD(a, B)`. The tool could take one for the other.
- `"../lib/conf.h"` for `"../src/conf.h"`, when the change renames the directory and a build step writes the header.
- `"common\/x.h"`, with a backslash and a slash.
- An `#include` that stands under another pragma now, when the header has its own lines for the same state.

The report cuts a state of a pragma that comes with a long list of conditions, and shows the place where both sides part. Before, one line could have 39,000 characters.

## 0.17.0

New:

- Code that goes to or comes from a header that others include between two pragma lines, like `#pragma pack(push, 1)`, `#include "types.h"`, `#pragma pack(pop)`. The classes in it are packed, and the tool knows that now. This was a yes.
- An `#include` that leaves such a place, or goes to one, when the header has code that the pragma is about. This was a yes too.

Fixed, these were a no:

- A class that goes from between two pragma lines to a new header that is included there.
- A file with a new name whose `#include` stands several times in another file, or inside a function or an enum.
- `<b/x.h>` for `<a/x.h>` when one of them only includes the other.
- `<lib/new.h>` for `<lib/old.h>`, when the build copies the headers to `lib/`, and a new `#include` of such a header in a file without other changes.
- A new `#include` of a header that a build step writes, in a file without other changes.
- `"x_moc.cpp"`, which a makefile lets Qt write from `x.h`.
- An include guard behind an `#if ... #error ... #endif`, when the header gets another name.
- `#include "a.h" for X`. Compilers skip the words behind the name.

## 0.16.0

New:

- A `#pragma pack` or another open pragma also counts when a header gets it from one that it includes itself. Under an `#if` in such a far header it is a note.
- `.tcc` files are read.

Fixed, these were a no:

- An `#include` that came or went in a file without other changes, when code went from one file to another. For a new one the repository has to have the header.
- A new `#include` of `<sys/stat.h>` and other headers of Unix, or of another header of a library that is in use.
- `"x-endian.h"` for `<x/x-endian.h>` when the repository has neither.
- A new `#include` of a header that a build step writes from an `x.h.in` or `x.h.cmake`.
- A header with nothing but `#include` lines that goes away.
- A second `#include` of `<string>` or of an unchanged header with an include guard.
- `"./x.h"`, `"..\x.h"`, and `"SubPic/x.h"` for `subpic/x.h`.
- A macro line in front of other code, when its macro ends with another macro whose text ends with `}` or `;`.
- `#if A ... #else` for `#if !A`, and code behind the `#else` of `#if 0`.

Fixed, these were wrong states:

- `vstpshpack4.h` and other names with `pshpack` in them were taken for the `pshpack4.h` of Windows.
- `#ifdef _AIX`, `#pragma pack(pop)`, `#else`, `#pragma pack()`, `#endif` did not end a `#pragma pack(1)`.

## 0.15.0

New:

- A header that leaves a `#pragma` open, like a `pack_on.h` with `#pragma pack(push, 1)`, counts for the files that include it. A class or function that leaves such an `#include` behind is a no.
- `#pragma init_seg`, `#pragma execution_character_set` and `#pragma options align` are followed like the other pragmas with a state.
- `.inc` files with assembler in them are listed and not read.

Fixed, these were a no:

- `(1<<8)` for `(1 << 8)` in a `#define`.
- `LIB_DEPRECATED_HEADER("use b.h")` in an old header that only includes others now.
- A copy of `static_assert(false, "...")` in a new header, like the `#error` lines before.
- A macro line without a semicolon in front of other code, when the text of the macro ends with `}` or `;`.
- `<mach/x.h>` for `<asm/arch/x.h>` when neither is in the repository, and other `#include` lines show that the directory has a new name.
- `#ifdef A` inside of `#ifdef A`.
- `#ifdef A` with nothing but an `#error` in its `#else`, in files that have an `#include` before it.
- `#pragma pack(push, before)` was read as if `before` were the number.

The release page has the notes of the versions before.
