# rsMovedOnly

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

## Get it

The release page has a build for Linux on x86-64. It is one static file and needs only git. On other systems, build it yourself with CMake 3.20, a C++20 compiler and git:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

The tests pass on Linux with GCC 13 and Clang 18, on Windows with Visual C++, and on macOS with the Xcode compiler.

## Use it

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

## Use it on GitHub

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
      - uses: Revengesuzuki/rsMovedOnly@v0.14.0
```

`fetch-depth: 0` is needed, because the comparison starts at the commit where the branch began. The log has the whole report, the summary of the run a short one. A step after it can read the output `answer`: `yes`, `no` or `cannot tell`. Outside a pull request, set the input `base`.

## What a yes does not say

Names can mean something else in another file, and global variables may be initialized in another order. The tool does not compile anything. It follows `#include` lines only to see which files get a macro.

Files in other languages are listed, not checked. A yes says nothing about your `CMakeLists.txt`. MATLAB and others use `.m` too, so such a file counts as Objective-C only when it has a line like `#import` or `@implementation`.

Some differences are ignored that can matter in rare code: spaces between tokens inside a macro that turns its argument into text, `"a" "b"` for `"ab"` there, and line numbers seen by `__LINE__`.

## How it was tried

The tests take a clean move and spoil it in one spot at a time: a letter, a digit, an operator, a space in a string, a line removed or added. None of the 1,193 spoiled versions gets a yes. The tests also put a second copy of a line in another place, 1,115 times, and change something behind a character that the reader may not know, 4,968 times. None of these gets a yes either.

The tool also ran on commits of public projects whose message says that code only moved, or that behavior did not change. There were nine rounds with different commits, 12,810 of them with C or C++ in them, and 3,604 got a yes. Most commits of the last three rounds split or move a file and do not claim that nothing else changed. 2,373 of these 7,508 got a yes.

It ran on 542 whole pull requests too, with 2 to 30 commits each, whose title or commits speak of a move or a split. 38 got a yes. In 33 of them, and in no other, each commit alone got a yes too. We read 99 of the no answers, drawn at random, and found no false alarm.

To look for a wrong yes, a second script compares statements instead of pieces, and we read what it leaves over. It found none. In two of the rounds we also changed one word at a time in commits that had a yes, 4,522 times. Eleven of these got a yes again: six were the name of an Objective-C category, where the tool accepts another name, four stood under `#if 0`, and one was the parameter name of a template that is only declared.

Then we ran it on 5,829 more commits to look at files that it cannot read, and found eight wrong yes answers of version 0.7.0. In five, a file had a character that C++ does not use, the tool stopped there, and the change came later in the file. In three, a line like `REGISTER(foo);` came a second time and was taken for a declaration. 0.8.0 says no to all eight.

For 0.9.0 we looked for such answers on purpose, with lines copied to other places. 0.8.0 took `static Registrar r(&foo);` for a declaration, so a second one got a yes. It did not see that a class lost its `Q_OBJECT` when another class of the change had one, that a `struct` left its `#pragma pack`, or that an `#include` went out of its `#ifdef`. On 4,269 commits from 34 projects 0.8.0 said yes 360 times, and eight of these are a no now. We read all eight, and each one changes more than places. In seven an `#include` stands under another `#if`, and in one a class got a `Q_OBJECT`.

0.10.0 closes more ways to a wrong yes. We wrote them down as small examples, and none came from a real commit: `<windows.h>` copied without its `#ifdef`, `<string.h>` for a `"string.h"` of your own, `class X;` in another namespace, an `inline` function with a `static` variable that became `static`, a question about an include guard that is gone, and code that left a `#pragma GCC visibility`, `GCC optimize` or `float_control`. On 3,142 commits from 20 projects 0.9.0 and 0.10.0 give the same answers, so none of these examples was in them.

0.11.0 looks into files that did not change. When a header gets another include guard, a line like `#ifdef OLD_H` in one of them has another answer from then on. On 9,419 commits from 71 projects, 0.10.0 and 0.11.0 differ in two: a yes became a no because of such a line, and a no about two headers with the same guard became a yes with a note. 0.10.0 also did not finish in a repository that has a file with many empty lines. That is fixed.

0.12.0 looks at macros that went to another header. A file that includes only the old header and has `#ifdef X` in it takes the other branch from then on, and no compiler says a word. The tool follows the `#include` lines of the whole repository and names such files under "Look at these yourself". This is not only an example: in one commit that 0.11.0 gave a yes, the code under an `#ifndef` in an unchanged file was no longer compiled. It also says no when a variable left a `#pragma data_seg`, or a function a `runtime_checks` or `clang fp`. On 12,479 commits from 331 projects 27 have such a note about a macro, 6 of them with a yes. Arduino sketches are read now, which changed 17 answers.

0.13.0 asks what the surroundings of moved code say. Code with `#ifdef X` in it can go to a file that does not include the header with `X`, and a compiler says nothing. `#include "util.h"` can mean another file in another directory, and 0.12.0 gave a yes for that. Code can leave a `#pragma push_macro`, or a `_Pragma("pack(1)")`. The last one makes the answer a no, the second one too when the line went with its file, and the others are listed under "Look at these yourself". On 10,627 commits from 302 projects these came up in 32, and no answer changed. A vague note about `#undef` lines, which came in 386 of them, is gone.

0.14.0 looks at `#pragma` lines that belong to one function. After `#pragma omp declare simd` or with `#pragma weak f`, a function could go to another file and leave its line behind, and 0.13.0 gave a yes. It also reads macros like `PACK_BEGIN` that stand for `#pragma pack(push, 1)`. Neither changed an answer on the same 13,807 commits. Eight of them got a yes that were a no before, because of things we found while reading: a long string cut into two, headers that Qt writes, `"../../x.h"` after a move one directory down, and copies of `#pragma` lines that only switch warnings.

Many no answers are right, because "no functional change" is often more than a move. To see how many are not, we read 100 random ones in each round. Between 1 and 16 were false alarms, 2 in the last round: the code had only changed its place, and the tool did not accept something around it. The rules changed after each round, and what was found is fixed. New projects brought new kinds each time, so expect some in yours. [docs/status.md](docs/status.md) has the numbers of each round.

## License

GPL-3.0-or-later. Copies and changed versions keep the [NOTICE](NOTICE) file with the author's name and the link to this project.
