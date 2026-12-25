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

It reads C, C++ and Objective-C. It is still an early version.

## Get it

The release page has a build for Linux on x86-64. It is one static file and needs only git. On other systems, build it yourself.

You need CMake 3.20, a C++20 compiler and git. There are no other dependencies.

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
| 2 | cannot tell: a file could not be read, no C or C++ file changed, or git failed |

A yes can come with two more lists. "Accepted as part of the move" shows what had to change with the place: a `static` that went away, a new declaration, an include. "Look at these yourself" shows equal code whose surroundings differ, for example a macro that the new file defines in its own way. [docs/decisions.md](docs/decisions.md) has the full rules.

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
      - uses: Revengesuzuki/rsMovedOnly@v0.4.0
```

`fetch-depth: 0` is needed, because the comparison starts at the commit where the branch began. The log has the whole report, the summary of the run a short one. A step after it can read the output `answer`: `yes`, `no` or `cannot tell`. Outside a pull request, set the input `base`.

## Partial clones

An include that none of the old files had is fine when unchanged files use the same line. To know that, the tool has to look into all files of the old commit. After `git clone --filter` they are not there, and git would download them one by one. The tool does not start that. The answer stays a no, and the report says that this is the reason.

## Code that left its #if

When a part of a big file goes to a file of its own, the `#ifdef CONFIG_X` around it often goes to the build file. For the C code this is a change, so the answer is no. The report says how much of the difference it is, and shows lines with the same name from the build files of the change:

```console
The only difference is code that went to another file and left an #if behind.
  x.c is without '#ifdef CONFIG_X'
    Makefile:2: obj-$(CONFIG_X) += x.o
```

It only finds lines with that name. Whether they do the same as the `#ifdef` is for you to read.

## What a yes does not say

The code is the same. Its behavior may still differ, because names can mean something else in another file and global variables may be initialized in another order. The tool does not compile anything and does not follow includes.

Files in other languages are listed, not checked. A yes says nothing about your `CMakeLists.txt`. MATLAB and others use `.m` too, so such a file counts as Objective-C only when it has a line like `#import` or `@implementation`.

Two kinds of spacing are ignored that can matter in rare code: spaces between tokens inside a macro that turns its argument into text, and line numbers seen by `__LINE__`.

If you cut a part out of a long function and make a new function from it, the answer is no, because the old function did change. The report then names the lines the new function came from and prints only what differs:

```console
  function add_all is new, its body is lines 3-6 of function f, nothing changed
```

It does the same for a function that went back into its caller.

## How it was tried

The tests take a clean move and spoil it in one spot at a time: a letter, a digit, an operator, a space in a string, a line removed or added. None of the 832 spoiled versions gets a yes.

It also ran on commits of public projects whose message says that code only moved, or that behavior did not change, in five rounds with different commits:

| | Round 1 | Round 2 | Round 3 | Round 4 | Round 5 |
|---|---|---|---|---|---|
| Commits that touch C or C++ | 957 | 1,041 | 784 | 763 | 713 |
| Yes | 259 | 259 | 177 | 99 | 162 |
| Commits with a file it could not read | 0 | 0 | 10 | 23 | 0 |
| False alarms in 100 random no answers | 9 | 2 | 8 | 16 | 2 |

Each round was counted with the rules from before it, and the rules changed after it. Rounds 4 and 5 used only projects that no earlier round had, and round 3 had one commit from an earlier project. New projects brought new kinds of false alarms each time. Expect some in your project too.

A no is a false alarm when the code only changed its place and the tool did not accept something around it. All that these rounds found are fixed. Examples are a setup line like `TRACE_MODULE(x)` that every file repeats, an old header that stays and prints a `#warning`, the version line that CVS writes into a file, and a frame like `NS_ASSUME_NONNULL_BEGIN`. The 16 of round 4 are one kind, from one series of commits in one project. With the rules of today round 4 has 173 yes answers and round 5 has 175.

15 commits of round 4 still have a file that the tool cannot read. In 14 of them the source itself has an unmatched bracket, most of them under an `#if` that is rarely on, and in one a macro hides the bracket.

To look for a wrong yes, a second script compares statements instead of pieces, and we read what it leaves over. It found none, in the 259 of round 1, 273 of round 2, 190 of round 3, 173 of round 4 and 175 of round 5.

An include of a generated header, like `x.pb.h`, may change its path when `x.proto` moved. We tried this on 290 commits of 17 projects that move `.proto`, `.fbs` or `.capnp` files. Before the rule, 10,101 differences in their reports were lines of such includes. Now it is 1,380, and 57 more commits get a yes. The 57 went through the second script too. In the rest that we read, the old file stayed, the file got another name, or it belongs to another repository.

The Objective-C reader was tried on 1,708 `.m` and `.mm` files of five projects. It reads all but one, a test file that is broken on purpose.

In some no answers the moved code differs only by a namespace in front of a name, like `llvm::`. The tool calls that a change, and says when it is the only one. It does the same for a parameter name that differs in a moved declaration.

```console
The only difference is a prefix like std:: in front of names. The names may still mean the same.

Differences (1)
  function parse moved, only 'text::' was added in front of names, and the code without it stands where that namespace is open
```

## License

GPL-3.0-or-later. Copies and changed versions keep the [NOTICE](NOTICE) file with the author's name and the link to this project.
