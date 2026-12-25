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

It reads C and C++. It is still an early version.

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
      - uses: Revengesuzuki/rsMovedOnly@v0.2.0
```

`fetch-depth: 0` is needed, because the comparison starts at the commit where the branch began. The log has the whole report, the summary of the run a short one. A step after it can read the output `answer`: `yes`, `no` or `cannot tell`. Outside a pull request, set the input `base`.

## Partial clones

An include that none of the old files had is fine when unchanged files use the same line. To know that, the tool has to look into all files of the old commit. After `git clone --filter` they are not there, and git would download them one by one. The tool does not start that. The answer stays a no, and the report says that this is the reason.

## What a yes does not say

The code is the same. Its behavior may still differ, because names can mean something else in another file and global variables may be initialized in another order. The tool does not compile anything and does not follow includes.

Files in other languages are listed, not checked. A yes says nothing about your `CMakeLists.txt`.

Two kinds of spacing are ignored that can matter in rare code: spaces between tokens inside a macro that turns its argument into text, and line numbers seen by `__LINE__`.

If you cut a part out of a long function and make a new function from it, the answer is no, because the old function did change. The report then names the lines the new function came from and prints only what differs:

```console
  function add_all is new, its body is lines 3-6 of function f, nothing changed
```

It does the same for a function that went back into its caller.

## How it was tried

The tests take a clean move and spoil it in one spot at a time: a letter, a digit, an operator, a space in a string, a line removed or added. None of the 832 spoiled versions gets a yes.

It also ran on commits of public projects whose message says that code only moved, or that behavior did not change, in three rounds with different commits:

| | First round | Second round | Third round |
|---|---|---|---|
| Commits that touch C or C++ | 957 | 1,041 | 784 |
| Yes | 259 | 259 | 177 |
| Commits with a file it could not read | 0 | 0 | 10 |
| False alarms in 100 random no answers | 9 | 2 | 8 |

Each round was counted with the rules from before it, and the rules changed after it. Apart from one commit, the third round used other projects than the first two, among them C kernels and code with many generated files, and found kinds of false alarms that the second round did not have. Expect some in your project too.

A no is a false alarm when the code only changed its place and the tool did not accept something around it. The eight of the third round were a setup line like `TRACE_MODULE(x)` that every file repeats, an include written by a build step, an `extern` line for a variable with constructor arguments, a new header with the usual frame of its project, and a `Makefile.inc` that was read as C++. All of them are fixed. With the rules of today the third round has 190 yes answers and 4 commits with unreadable files. Three of those have an unmatched bracket in the source itself, the other is Objective-C.

To look for a wrong yes, a second script compares statements instead of pieces, and we read what it leaves over. It found none, in the 259 of the first round, the 273 that the second round has now, and the 190 of the third.

In some no answers the moved code differs only by a namespace in front of a name, like `llvm::`. The tool calls that a change, and says when it is the only one:

```console
The only difference is a prefix like std:: in front of names. The names may still mean the same.

Differences (1)
  function parse moved, only 'text::' was added in front of names, and the code without it stands where that namespace is open
```

## License

GPL-3.0-or-later. Copies and changed versions keep the [NOTICE](NOTICE) file with the author's name and the link to this project.
