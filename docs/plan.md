# Plan

1.0.0, 2.0.0 and 3.0.0 come out one after the other, and each has one big new feature. Repairs, checks and pages like this one come out with small numbers. The target is 7 January 2027. A version waits until its tests, a full check without a find and the test that it leaves repositories alone have passed with the new code. If the time is too short, [status.md](status.md) says how far it is.

## 1.0.0: split

The most common answer of the tool is no, and until now a no ended there. The person who gets it has a move with a few edits in it and has to take them apart by hand. `rsmovedonly split` does that and writes two patches.

### Is there a tool that does this already?

Looked for on 31 December 2026, with a web search and no more than that. What came up:

- Tools that split a commit by hand, in a text interface or in an editor. The person decides for every hunk, and nothing says whether a part is a pure move.
- Tools that split a commit by file or by hunk on their own. A moved and edited function is a removed hunk and an added one, and such a tool can put them into two parts but cannot make the state between them, because that text is in neither side.
- Tools that sort the hunks of a big change into topics, some with a language model, which needs a service or a key. One of them promises that the parts give the same files at the end, which is worth having, and `split` checks that too. None says that one part has only moved code. The page of the closest one could not be read in full, only what the search showed of it.
- Tools that color or fold moved code in a diff. They show it and write no patches.
- Tools that move functions into new files and make a commit of that. They make the move, they do not find it in a change that is there.

None of them gives a first part that is proven to be a pure move of C or C++ code. That proof is what this tool has already.

### What is in new files

`src/split.*` finds the state between the patches, `src/split_command.*` is the command, `src/stop.*` removes what is there when somebody stops the program. `tests/split.cpp`, `tests/split.cmake` and `tests/stop.sh` test them. `src/main.cpp` only lends its answer.

### Left out

- Code that goes to another place in the same file. The comparison does not count it as moved.
- An `#if` that has to go along with the code. When the code stood under an `#if` and does not any more, its move is given up.
- Writing commits. `git apply` does that, and the tool stays one that only reads.

## 2.0.0: answers before the commit

The tool compares two commits. Somebody who is about to commit a move has to commit it first, ask, and then repair the commit. 2.0.0 answers for what is there now:

- `rsmovedonly --staged` for what the next commit would have, and `rsmovedonly --worktree` for the files as they are, with new C and C++ files that git does not know yet. `split --staged` takes the next commit apart before it exists.
- Two folders without git, for code that comes as an archive.

Both are done, see [decisions.md](decisions.md#before-the-commit). `split --worktree` is left out, because the patches would not have the new files that git does not know. `split` for two folders is left out too, nobody has asked for it.

Here the answer is cheapest to use, because nothing has been published yet, and a hook before the commit can ask for it.

### The other candidate: fixes that a merge loses

One branch moves a function to another file, the other one repairs it at its old place. Whoever merges the two solves the conflict by hand, and the repair can get lost without a word. A command that finds this was the other idea for 2.0.0. It needs that this happens often enough, so we counted first, on 31 December 2026:

| | |
|---|---|
| Merges with two parents, neither of them the common ancestor, drawn at random from 47 projects | 2,281 |
| C or C++ changed on both sides | 1,590 |
| A function moved to another file on one side and was changed on the other | 7 |
| The merge has the version without the change, for at least one function | 3 |
| Read by hand, a repair is really missing | 1 |

In one of the other two the branch with the move had the repair already, and in the last one the two branches had been written apart for a long time and the merge took one of them on purpose. The one that was real came back later in the same project.

The count sees functions with a body of more than 12 tokens whose name, class and number of parameters stay the same, and of which 70 % is still there after the move. Changes that were put on top of each other without a merge do not show up at all, so the true number is higher. Still, a command that says something in one of 2,000 merges is not a reason for a new first number. Before the commit, everybody who uses the tool can ask it every day.

Also put behind it: a page with the moved code folded away, which tells nothing that `2-rest.patch` does not, a whole branch commit by commit, which a loop in a shell can do, and other languages, which need a second reader and all the rounds of the field test again.

## 3.0.0: the machine code

A yes says that the code is the same, and the README has to add that it can still do something else in its new place. A class gets another layout when an `#include` stands outside of a `#pragma pack` now, a macro has another value, a name means another function. No compiler runs here, so the tool cannot know. But most people have a build of both sides anyway.

`rsmovedonly objects OLD NEW` takes two folders with finished object files. It looks for each function of the old ones in all of the new ones and says whether its machine code is the same, with the functions, variables and strings that it uses. It runs no compiler and none of the code.

### The try before any code

On 31 December 2026, with a script and GCC 13 on x86-64. Both sides of a commit were built with `-O0` and with `-O2`, each function in a section of its own, by CMake or file by file where that did not work. The addresses that the linker fills in were replaced by the names or strings that they stand for.

| | |
|---|---|
| Commits with a yes from the 518 in [status.md](status.md) that gave object files on both sides | 49 of 59 |
| Not one function differs, at `-O0` and at `-O2` | 41 |
| Something differs | 8 |

Three of the eight were looked at. They have `assert`, which puts the number of the line into the code, and with `-DNDEBUG` 132, 9 and 1 different functions became 0, 2 and 0. The two that stay are in a file that lost a part of its functions. We think that the compiler had put some of those into them before, and did not look further.

Seven commits with a no were built too. In six of them between 4 and 53 functions differ, out of 147 to 10,850, and the others are the same. In the seventh nothing differs, although 2.0.0 says no to it.

So it tells the two apart, and it knows things that the text does not:

- `types.h` has a class, `a.c` includes it between `#pragma pack(push, 1)` and `pop`, `b.c` includes it without them, and a function goes from `a.c` to `b.c`. The README names this as a case where the tool says yes without a word. In the machine code the member is at 1 before and at 4 after.
- A no whose machine code is the same can be read with less worry.

### Is there a tool that does this already?

A web search on 31 December 2026, and no more than that. The Linux kernel has a script that compares the disassembly of each object file with the one of the same name. Another tool takes one pair of object files and puts their functions side by side by name. A function that went from one file to another is gone in one pair and new in the other for both of them. We found none that looks through a whole build for it.

### What it had to solve

Done. [decisions.md](decisions.md#the-machine-code) has the rules, and [status.md](status.md#how-objects-was-tried) the numbers:

- A reader of its own for ELF, COFF and Mach-O, because object files can come from somebody else.
- Functions that are not in a section of their own. The assembler fills in calls between them, so the tool has to know where each instruction ends.
- Line numbers from `assert` and from other macros. They are listed apart, and debug information tells more of them.
- `static` functions with the same name in many files, and names with `.constprop.0` and the like.

Left out:

- Libraries (`.a`, `.lib`). The object files in them are most often in the build folder too.
- Readable names for C++. `c++filt` does that.
- 32 bit, other processors, and ARM for Windows.
- An answer in the GitHub Action. It would have to build the project twice.
