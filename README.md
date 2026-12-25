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

It reads C and C++. Version 0.1 is an early version.

## Build it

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

It also ran on 1,097 commits from 12 public projects whose message says that code only moved, or that behavior did not change. 957 of them touch C or C++, and it could read all of those files. 259 got a yes. A second script that compares lines instead of pieces, and reading by hand where that script left something over, found no wrong yes among them.

A no can still be a false alarm: the code only changed its place and the tool did not accept something around it. We read 100 of the no answers, picked at random, and 9 were false alarms. Six of those get a yes since then. The other three were an include of an outside library, an `#undef` line, and an include path inside a function. The count has not been repeated on other commits after the fix.

## License

GPL-3.0-or-later. Copies and changed versions keep the [NOTICE](NOTICE) file with the author's name and the link to this project.
