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

It reads C, C++, Objective-C and Arduino sketches. It is still an early version.

A yes means that the code is the same. It can still behave differently in its new place, see [below](#what-a-yes-does-not-say).

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/how-light.webp"><img width="100%" src="docs/images/art/how-dark.webp" alt="Three steps. Both sides are taken apart into pieces. Every old piece is looked for in the new code. What does not fit is printed."></picture>

## Get it

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/install-light.webp"><img align="right" width="110" src="docs/images/art/install-dark.webp" alt=""></picture>

The release page has a build for Linux on x86-64. It is one static file and needs only git. On other systems, build it yourself with CMake 3.20, a C++20 compiler and git:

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
```

| Exit code | Answer |
|---|---|
| 0 | yes, the C and C++ code is the same |
| 1 | no, and the list says where |
| 2 | cannot tell: a file could not be read and the others do not decide it, no C or C++ file changed, or git failed |

Under a yes there can be two more lists. "Accepted as part of the move" shows what had to change with the place: a `static` that went away, a new declaration, an include. "Look at these yourself" shows equal code whose surroundings differ, for example a macro that the new file defines in its own way. [docs/decisions.md](docs/decisions.md) has the full rules.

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
      - uses: Revengesuzuki/rsMovedOnly@v0.19.0
```

`fetch-depth: 0` is needed, because the comparison starts at the commit where the branch began. The log has the whole report, the summary of the run a short one. A step after it can read the output `answer`: `yes`, `no` or `cannot tell`. Outside a pull request, set the input `base`.

## What a yes does not say

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/limits-light.webp"><img align="right" width="110" src="docs/images/art/limits-dark.webp" alt=""></picture>

Names can mean something else in another file, and global variables may be initialized in another order. When a file has `#pragma pack` around an `#include` and code goes from there to a file that has the same `#include` without it, the tool says nothing. The tool does not compile anything. It follows `#include` lines only to see which files get a macro or a `#pragma` from others.

Files in other languages are listed, not checked. A yes says nothing about your `CMakeLists.txt`. MATLAB and others use `.m` too, so such a file counts as Objective-C only when it has a line like `#import` or `@implementation`. An `.inc` file that looks like assembler is listed too.

Some differences are ignored that can matter in rare code: spaces between tokens in a `#define`, or inside a macro that turns its argument into text, `"a" "b"` for `"ab"` there, and line numbers seen by `__LINE__`.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## How it was tried

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/measured-light.webp"><img align="right" width="110" src="docs/images/art/measured-dark.webp" alt=""></picture>

The tests take a clean move and spoil it in one spot at a time: a letter, a digit, an operator, a space in a string, a line removed or added. None of the 1,190 spoiled versions gets a yes. The tests also put a second copy of a line in another place, 1,115 times, and change something behind a character that the reader may not know, 4,968 times. None of these gets a yes either.

The tool also ran on commits of public projects whose message says that code only moved, or that behavior did not change. There were twelve rounds with different commits, 24,787 of them with C or C++ in them, and 6,174 got a yes. Most commits of the last six rounds split or move a file and do not claim that nothing else changed. 4,943 of these 19,485 got a yes.

It ran on whole pull requests too, 1,797 in three rounds, with 2 to 30 commits each, whose title or commits speak of a move or a split. 203 got a yes. We read 299 of the no answers, drawn at random, and one was a false alarm. Then we grouped all of them by kind, and that found twelve more that only moved code. The thirteen are among the 203 now. One of them moves 31,344 functions, macros and other pieces.

To look for a wrong yes, a second script compares statements instead of pieces, and we read what it leaves over. It found none. In six of the rounds we also changed one word at a time in code that had a yes, 6,487 times. 39 of these got a yes again: 23 were in the name of a header in an `#include`, seven stood under `#if 0`, six were the name of an Objective-C category, where the tool accepts another name, two were in an `#if` without code of its own, and one was the parameter name of a template that is only declared.

Then we ran it on 5,829 more commits to look at files that it cannot read, and found eight wrong yes answers of version 0.7.0. In five, a file had a character that C++ does not use, the tool stopped there, and the change came later in the file. In three, a line like `REGISTER(foo);` came a second time and was taken for a declaration. 0.8.0 says no to all eight.

Since then each version looks for more ways to a wrong yes. Most were found by thinking about the rules, and only some of them ever came up in a commit:

- 0.9.0 and 0.10.0: a second `static Registrar r(&foo);`, a class that lost its `Q_OBJECT`, a `struct` that left its `#pragma pack`, and an `#include` that went out of its `#ifdef`. On 4,269 commits from 34 projects eight yes answers became a no. We read all eight, and each one changes more than places.
- 0.11.0: a header gets another include guard, and an unchanged file still has `#ifdef OLD_H` in it. On 9,419 commits from 71 projects, one yes became a no because of such a line.
- 0.12.0 and 0.13.0: a macro goes to another header, or code with `#ifdef X` goes to a file that does not get `X`. No compiler says a word about it. The tool follows the `#include` lines of the whole repository and names such files under "Look at these yourself". In one commit that 0.11.0 gave a yes, the code under an `#ifndef` in an unchanged file was no longer compiled.
- 0.14.0 and 0.15.0: a function leaves a `#pragma` line about it behind, or a header with `#pragma pack(push, 1)` in it. We looked at the newest commit of 607 projects, and in 34 of them a class or a function depends on a header like that. On 743 commits that touch such files no answer changed.
- 0.16.0: the same when the header only includes another one that has the `#pragma`. In 430 projects, 35 have such headers. On 7,287 commits the report names one in 16, all with a no for other reasons.
- 0.17.0: a file has `#pragma pack(push, 1)`, then `#include "types.h"`, then `#pragma pack(pop)`, and a class leaves `types.h`. Of 430 projects, 12 have a header between such lines that needs them. On 4,524 commits no yes became a no, and seven no answers that were wrong became a yes.
- 0.18.0: the same when the header did not change, and only the `#include` that leads to it goes to another file. Of 426 projects, six have a header where that could happen. In 4,930 commits and pull requests it never did. A new `#include` of a source file that did not change is a no now. On 465 pull requests that took a yes away once.
- 0.19.0: `#include <lib/sub/upd.h>`, when the repository has `lib/sub/udp.h` and all other headers of `lib/sub/` that somebody includes. It passed as a header of an outside library. On 2,421 commits that took a yes away once. That commit had two letters of a name the wrong way round.

Many no answers are right, because "no functional change" is often more than a move. To see how many are not, we read 100 random ones in each round. Up to 16 of them were false alarms: the code had only changed its place, and the tool did not accept something around it. The rules changed after each round, and what was found is fixed. New projects brought new kinds each time, so expect some in yours. [docs/status.md](docs/status.md) has the numbers of each round.

## License

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/license-light.webp"><img align="right" width="110" src="docs/images/art/license-dark.webp" alt=""></picture>

GPL-3.0-or-later. Copies and changed versions keep the [NOTICE](NOTICE) file with the author's name and the link to this project.
