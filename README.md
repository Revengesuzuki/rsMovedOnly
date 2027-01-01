<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/banner-light.webp"><img width="100%" src="docs/images/art/banner-dark.webp" alt="rsMovedOnly. A moving box with a tentacle reaching out of it."></picture>

"No changes here, I only moved things around." The diff has 2,000 red lines and 2,000 green ones. Somewhere in there may be one line that is not the same, and nobody will find it by reading.

`rsmovedonly` takes both sides apart into functions, class members, variables and macros, looks for every piece of the old code in the new code, and prints what does not fit. The answer is one word, and the exit code follows it.

```console
$ rsmovedonly main
NO  1b44df604eb3 -> cf83a7754a84
This change does more than move code. 0 of 5 pieces went to another file unchanged.

Differences (1)
  function cleanup moved and changed
    a.cpp:3 -> b.cpp:5
      - 7: snprintf(cmd, sizeof cmd, "rm -rf %s/cache/tmp", root);
      + 9: snprintf(cmd, sizeof cmd, "rm -rf %s /cache/tmp", root);
        ["rm -rf %s/cache/tmp"] -> ["rm -rf %s /cache/tmp"]
```

One space went into a string, and the command now deletes something else. `git diff -w` skips a change like this. `git diff --color-moved` in its default mode does not paint that line as moved, so you can see it there if you look at every line.

It reads C, C++, Objective-C and Arduino sketches.

A yes means that the code is the same. It can still behave differently in its new place, see [below](#what-a-yes-does-not-say).

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/how-light.webp"><img width="100%" src="docs/images/art/how-dark.webp" alt="Three steps. Both sides are taken apart into pieces. Every old piece is looked for in the new code. What does not fit is printed."></picture>

## Get it

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/install-light.webp"><img align="right" width="110" src="docs/images/art/install-dark.webp" alt=""></picture>

The release page has a build for Linux on x86-64. It is one static file and needs only git (`objects` does not even need that), in a folder that `PATH` names with its full path. The oldest git that was tried is 2.17. A partial clone, made with `git clone --filter`, needs a newer one, and there 2.30 is the oldest. The tool only reads your repository. In a partial clone it also lets git fetch the files that are missing, and it stops with 2 when the settings of that clone name a program or a file for this. On other systems, build it yourself with CMake 3.20, a C++20 compiler and git:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

The tests pass on Linux with GCC 13 and Clang 18, on Windows with Visual C++, and on macOS with the Xcode compiler.

## Use it

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/use-light.webp"><img align="right" width="110" src="docs/images/art/use-dark.webp" alt=""></picture>

```sh
rsmovedonly BASE [HEAD]     # HEAD is compared with the point where it left BASE
rsmovedonly HEAD~1          # the last commit
rsmovedonly -C ../repo --all main feature

rsmovedonly --staged        # what the next commit would have
rsmovedonly --worktree      # the files as they are, also new ones
rsmovedonly --folders foo-1.0 foo-1.1

rsmovedonly objects build-old build-new   # the machine code of two builds
```

| Exit code | Answer |
|---|---|
| 0 | yes, the C and C++ code is the same |
| 1 | no, and the list says where |
| 2 | cannot tell: a file could not be read and the others do not decide it, no C or C++ file changed, or git failed |

Under a yes there can be two more lists. "Accepted as part of the move" shows what had to change with the place: a `static` that went away, a new declaration, an include. "Look at these yourself" shows equal code whose surroundings differ, for example a macro that the new file defines in its own way. [docs/decisions.md](docs/decisions.md) has the full rules.

## Ask before you commit

`--staged` and `--worktree` answer while the change is still on your disk, so you can repair it before anybody sees it. Both compare with `HEAD`, or with another commit when you name one. `--worktree` also looks at new C and C++ files that git does not know yet. It leaves ignored files out.

A hook can ask for you. This `.git/hooks/commit-msg` stops a commit when its message says "move only" and the code says something else:

```sh
#!/bin/sh
if grep -qi "move only" "$1"; then rsmovedonly --staged; fi
```

`--folders` needs no repository. Unpack two releases next to each other and compare them. Everything in the two folders counts, apart from `.git`, so take fresh ones without build output.

None of these changes your files, your index or your repository. The tool puts a copy of the new side into a temporary repository and removes it at the end. `--folders` copies both folders there, so it needs that much space for temporary files.

## Read a no

A no often has a small reason. The report says so when it knows one:

- A part of a long function became a function of its own. Both did change, so the answer is no, but only the difference is left to read:

  ```console
    function add_all is new, its body is lines 3-6 of function f, nothing changed
  ```

- Code went to a file of its own and left its `#ifdef` behind, because the build file has the condition now, or the line that includes the new header. The report shows these lines, and the `if` around them in the build file. Whether they do the same as the `#ifdef` is for you to read:

  ```console
  The only difference is code that went to another file and left an #if behind.
    x.c is without '#ifdef CONFIG_X'
      CMakeLists.txt:2: if(WITH_X)
      CMakeLists.txt:3: target_sources(k PRIVATE x.c)
  ```

- Only a namespace came in front of names, like `llvm::`, or only the name of a parameter in a declaration is another one.
- One word in a long `#define` is another one. The report shows the word and its line, also when the macro goes over thousands of lines.
- A file could not be read, but the change is in another one. The answer is no only if the unreadable files cannot have the missing code. The report lists them.
- The repository is a partial clone, made with `git clone --filter`. A new include is fine when unchanged files have the same line, but there the old files are missing. The tool fetches the 1,000 files next to the change and looks in them. If the line is in none of them, the report says that it cannot tell. Try it in a full clone then.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## Take a mixed change apart

```console
$ rsmovedonly split -o ../patches main
SPLIT  436358221f26 -> 29bef7f23ec1
1-move.patch  only moves code: 1 of 5 pieces went to another file. The answer for it is YES.
2-rest.patch  has the rest.
Applied one after the other they give the same files as 29bef7f23ec1. The state between them was not built.
```

Here `cleanup` from above went to a new `b.cpp`, and somebody also changed a limit. The two edits are all that is left in `2-rest.patch`:

```diff
-int limit() { return 10; }
+int limit() { return 20; }
...
-    snprintf(cmd, sizeof cmd, "rm -rf %s/cache/tmp", root);
+    snprintf(cmd, sizeof cmd, "rm -rf %s /cache/tmp", root);
```

When somebody moved code and changed it on the way, nobody can review the move alone. `split` writes the same change as two patches. In the first one the code goes to its new place and is still written like before. The second one has the edits, the new code and everything that is not C or C++. A reviewer can skip the first and read the second.

```sh
git switch -c apart $(git merge-base main HEAD)
git apply --index ../patches/1-move.patch && git commit -m "Move the code"
git apply --index ../patches/2-rest.patch && git commit -m "Change it"
```

Before it writes anything, the tool compares the state between the patches with the old side, by the same rules as always. If the answer is not yes, it gives up moves until it is, and when none is left it writes no patch and ends with 1. It also applies both patches in a temporary repository and looks whether every changed file comes out the same, byte for byte.

When the change is not committed yet, `split --staged` takes apart what is staged. This makes two commits of it and does not touch your files:

```sh
rsmovedonly split --staged -o ../patches
git reset
git apply --cached ../patches/1-move.patch && git commit -m "Move the code"
git apply --cached ../patches/2-rest.patch && git commit -m "Change it"
```

Your repository is only read. The folder after `-o` has to be outside of it, and files that are there are not overwritten.

The first patch may not build. A moved function can need a constant that only the second patch brings, and a new file is missing in your `CMakeLists.txt` until then. `--with-move CMakeLists.txt` puts that file into the first patch, but nobody checks what else changed in it. Code that only changed its place inside of one file stays in the second patch. Partial clones do not work here, and neither do they with `--staged` and `--worktree`.

## Compare the machine code

The text can be the same and the program still another one. Here `size_of` went from `a.c`, which includes `types.h` between two `#pragma pack` lines, to `b.c`, which does not:

```console
$ rsmovedonly objects build-old build-new
DIFFERENT  build-old -> build-new
OLD has 3 functions and 1 variable. 2 of them are the same in another object file.
This need not be a mistake. With optimization, a compiler can put a function into its
callers in one file and not in another. -O0 or /Od on both sides shows less of that.

Differences (1)
  function size_of
    a.o -> b.o
      instruction 2 has the offset 1, now 4

The same but for line numbers, names of source files or the end of a variable (1)
  function half
    a.o -> b.o
      names the file "a.c", now "b.c"
      line 6, now 4
```

Build both sides with the same compiler and the same options, into two empty folders, because an old object file that the build no longer needs would count too. Keep the source at the same place for both, and leave `--coverage` out. The tool looks in all object files of the new side for each function and variable of the old one. It compares the instructions, and what stands behind their addresses: the name of a function, the text of a string, the content of a table. `half` has an `assert`, which knows its line and its file, so that is listed apart and does not make the answer `DIFFERENT`. The exit code is 0 for `SAME`, 1 for `DIFFERENT` and 2 for `CANNOT TELL`.

`-O0` gives the clearest answer. With optimization, a function that leaves its file may no longer be put into its callers, and that is a real difference in the machine code but no mistake. A build with `-g` helps the tool to tell the number of a line from other numbers, and the report names the lines. Without it, a line number can show up as a difference. A build that puts its commit or its date into a text differs there every time.

It reads object files (`.o`, `.obj`) from Linux and macOS for x86-64 and 64 bit ARM, and from Windows for x86-64. It does not look into `.a` and `.lib` files. Object files made for link time optimization have no machine code yet, so leave `-flto` and `/GL` out. No compiler runs, nothing of the build is started, and this command does not need git. Names are printed as the compiler writes them, and `c++filt` makes them readable.

`SAME` is about this one build. Code under an `#if` for another system is in neither of the two sides, so use it next to the plain answer and not in its place. [docs/decisions.md](docs/decisions.md#the-machine-code) says what counts as the same.

## Use it on GitHub

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/action-light.webp"><img align="right" width="110" src="docs/images/art/action-dark.webp" alt=""></picture>

The action builds the tool on the runner, compares the pull request with the branch it goes to, and fails when the answer is not yes. A normal pull request is a no, so give it only the ones that claim to be a move, for example with a label:

```yaml
on:
  pull_request:
    types: [labeled, synchronize]

permissions:
  contents: read

jobs:
  moved-only:
    if: contains(github.event.pull_request.labels.*.name, 'move-only')
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v5
        with: { fetch-depth: 0 }
      - uses: Revengesuzuki/rsMovedOnly@v3.1.0
```

`fetch-depth: 0` is needed, because the comparison starts at the commit where the branch began. The log has the whole report, the summary of the run a short one. A step after it can read the output `answer`: `yes`, `no` or `cannot tell`. Outside a pull request, set the input `base`.

## What a yes does not say

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/limits-light.webp"><img align="right" width="110" src="docs/images/art/limits-dark.webp" alt=""></picture>

Names can mean something else in another file, and global variables may be initialized in another order. When a file has `#pragma pack` around an `#include` and code goes from there to a file that has the same `#include` without it, the tool says nothing. The tool does not compile anything, and a file that is included inside of a function or of an `enum` is read like any other. It follows `#include` lines only to see which files get a macro or a `#pragma` from others. When you have a build of both sides, [`rsmovedonly objects`](#compare-the-machine-code) sees most of this.

Files in other languages are listed, not checked. A yes says nothing about your `CMakeLists.txt`. MATLAB and others use `.m` too, so such a file counts as Objective-C only when it has a line like `#import` or `@implementation`. An `.inc` file that looks like assembler is listed too.

Some differences are ignored that can matter in rare code: spaces between tokens in a `#define`, or inside a macro that turns its argument into text, `"a" "b"` for `"ab"` there, and line numbers seen by `__LINE__`.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## How it was tried

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/measured-light.webp"><img align="right" width="110" src="docs/images/art/measured-dark.webp" alt=""></picture>

The tests take a clean move and spoil it in one spot at a time: a letter, a digit, an operator, a space in a string, a line removed or added. None of the 1,190 spoiled versions gets a yes. The tests also put a second copy of a line in another place, 1,115 times, and change something behind a character that the reader may not know, 4,968 times. None of these gets a yes either.

The tool also ran on commits of public projects whose message says that code only moved, or that behavior did not change. There were seventeen rounds with different commits, 40,324 of them with C or C++ in them, and 7,183 got a yes. Most commits of the last eleven rounds split or move a file and do not claim that nothing else changed. 5,815 of these 35,022 got a yes.

It ran on whole pull requests too, 1,941 in four rounds, with 2 to 30 commits each, whose title or commits speak of a move or a split. 222 got a yes.

`split` ran on 981 commits of 46 public projects that add a C or C++ file and take code from another one. 697 of them came out as two patches. A script applied each pair with git, got the files of the commit back every time, and asked the tool again about the state in the middle: 697 times yes. We also gave the changed files of 60 of these commits to a compiler, where they compile on their own before or after the commit. In 19 the state in the middle had a file that did not compile, although it did before and after.

`objects` ran on 85 commits with a yes whose changed files compile on their own. With GCC and `-O0` the machine code was the same in 81. One of the other four is a real mistake that the text of the function does not show: it went to a file without the `#include` for `strerror`, so C takes the result for an `int` and cuts the pointer in half. In the other three the code has no mistake. With `-O2` 65 were the same, and 69 with `-g`.

### Wrong yes answers

A second script compares statements instead of pieces, and we read what it leaves over from the yes answers. It found none. In eight of the rounds we also changed one word at a time in code that had a yes, 8,127 times. 72 of these got a yes again: 51 were in the name of a header in an `#include`, eight stood under `#if 0`, six were the name of an Objective-C category, where the tool accepts another name, two were in an `#if` without code of its own, one in the `#ifdef __cplusplus` around an `extern "C"`, three in a makefile named `Makefile.inc`, which is not checked, and one was the parameter name of a template that is only declared.

Version 0.7.0 still had eight wrong yes answers in 5,829 commits. In five, a file had a character that C++ does not use, and the reader stopped there. In three, a line like `REGISTER(foo);` came a second time and was taken for a declaration. Since then we look for more of them by thinking about the rules: a `struct` that leaves its `#pragma pack`, a macro that goes to another header, a header that somebody includes between two pragma lines, inside of a namespace or inside of a class, an `extern "C"` that goes away, a method with a body that was private and is public now. [CHANGELOG.md](CHANGELOG.md) and the release page name them. On the commits of the rounds these rules took eleven yes answers away. We read each of them, and each commit changes more than places.

### Wrong no answers

"No functional change" is often more than a move, so many no answers are right. To see how many are not, we read 100 random ones in most rounds. Up to 16 of them were false alarms: the code had only changed its place, and the tool did not accept something around it. In the last five rounds that we read it was none, none, three, one and none. For pull requests we read 399, and one was a false alarm. What we found is fixed, apart from an `#include` whose name comes from a macro. New projects brought new kinds each time, so expect some in yours.

[docs/status.md](docs/status.md) has the numbers of each round.

## License

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/license-light.webp"><img align="right" width="110" src="docs/images/art/license-dark.webp" alt=""></picture>

GPL-3.0-or-later. Copies and changed versions keep the [NOTICE](NOTICE) file with the author's name and the link to this project.
