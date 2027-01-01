# Where the work stands

Last change to this page: 31 December 2026. The version in `CMakeLists.txt` is 3.0.0. 0.22.4, 1.0.0, 2.0.0 and 3.0.0 are not released yet, and they come out in this order. All versions but 0.20.0 were released, 0.1.0 on 25 December. What is new in 0.20.0 came out with 0.21.0. The README has pictures since 27 December, they are in `docs/images/art`.

## Where things are

What counts as a move is in [decisions.md](decisions.md). Each rule has a comment at its function and a test.

| File | What it does |
|---|---|
| `src/lexer.cpp` | Text into tokens and comments. A preprocessor line is one token, `lexDirective` takes it apart |
| `src/pieces.cpp` | Tokens into pieces: functions, classes, members, macros. Also conditions, include guards, Objective-C, and the state of pragmas (`findPacking`, `findSettings`, `followPragma`) |
| `src/align.cpp` | Two lists of tokens side by side, and the old lines that a new function was cut from |
| `src/compare.cpp` | The rules. `run` calls them in their order: first the ones that find a partner for a piece, then the ones that look at what is left, then the notes |
| `src/reach.cpp` | Who includes whom, and what that says about macros and open pragmas |
| `src/surroundings.cpp` | Reads files again with the pragmas that their headers leave open |
| `src/git.cpp`, `src/process.cpp` | All questions to git. `Repository` in `src/compare.h` lists what a rule may ask |
| `src/build.cpp` | The `if` lines around a file in CMake, make and Meson files |
| `src/main.cpp` | The command line and the report |
| `tests/cases.cpp` | One test for each rule, most with a yes and a no |
| `tests/reading.cpp`, `tests/build.cpp` | The parser and the build files |
| `tests/spoil.cpp` | Clean moves that are spoiled in one spot |
| `tests/command_line.cmake` | The program itself, on real repositories. `tests/fake_git.cpp` is a git that must not run |
| `src/split.cpp`, `src/split_command.cpp` | `rsmovedonly split`: the state between the two patches, and the command. `tests/split.cpp` and `tests/split.cmake` test it |
| `src/snapshot.cpp` | `--staged`, `--worktree` and `--folders`: makes commits of them in a temporary repository. `tests/now.sh` tests it |
| `src/workshop.h` | The temporary repository |
| `src/stop.cpp` | Ends git and removes what `split` made when somebody stops the program. `tests/stop.sh` stops it 40 times |
| `src/object.cpp` | Reads ELF, COFF and Mach-O object files, and the line numbers in DWARF |
| `src/machine.cpp` | Where an instruction of x86-64 or 64 bit ARM ends, where its numbers are and where it jumps to |
| `src/objects.cpp`, `src/objects_command.cpp` | `rsmovedonly objects`: the comparison, and the command. `tests/objects.cpp` writes small object files of all three formats itself, `tests/objects.cmake` asks the compiler of the build for real ones |
| `action.yml` | The GitHub Action. `test.yml` and `systems.yml` run it on a small repository with one clean and one spoiled move. `tests/action.sh` makes that repository, and puts programs next to it that must not run |

## Next, in this order

1. Release 0.22.4, 1.0.0, 2.0.0 and 3.0.0, see the list below. The part of their checks that needs no GitHub is done.
2. After 3.0.0, the list for 3.1 below, and the long checks that did not fit before.
3. A round of pull requests with small projects, when there is time. Most of them have fewer than 300 merges, so the limit has to go down.

## The four releases that wait

One after the other. Each one has its own set of changed files, and each set goes on top of the one before it. Nothing here has run on GitHub yet.

For each version:

1. A branch and a pull request with the files of that version. `test` has to be green on `main` after the merge.
2. Start `systems` by hand for that commit. This has Windows with Visual C++ and macOS, which nobody could try here.
3. Run the action of that commit in [rsMovedOnly-example](https://github.com/Revengesuzuki/rsMovedOnly-example), once on the clean move and once on the spoiled one. The answers have to be yes and no.
4. Build the package as in [How to release](#how-to-release), unpack it in an empty folder and ask it for its version.
5. The tag and the release. Then the next version.

What to look at in each one:

| Version | New files | On GitHub |
|---|---|---|
| 0.22.4 | None but `tests/action.sh` | It repairs the action, so step 3 counts most. A pull request with a `CMakeLists.txt` that stops the build must not stop the action any more. `base: --version` has to fail |
| 1.0.0 | `split` | `split` on Windows with Git for Windows, and Ctrl-C there. `split_stopped` on macOS |
| 2.0.0 | `--staged`, `--worktree`, `--folders` | `before_the_commit` on macOS. It does not run on Windows, so ask each question there once by hand |
| 3.0.0 | `objects` | The test `objects` is the only one that sees object files of Visual C++ and of the Xcode compiler. When it fails, the job shows what the tool said |

0.22.4 has a set of its own again. It is the set of 1.0.0 without `split`, and its tests passed on Linux with GCC 13. When a step fails, repair it in that version and put the later ones on top again.

## For 3.1

Known, and no reason to hold back a release. None of them harms a file, opens a hole or makes a wrong `SAME`:

- `objects` compares functions by name, so when a macro or a script numbers them and one goes, the ones behind it are compared with the wrong ones.
- On ARM, code that uses a variable or a table of virtual functions of another file has one instruction more and is a difference.
- A caller has another table of exceptions when the compiler has not seen the body of what it calls. The report could say that this is most often no mistake.
- Without `-g`, a line number is a difference when the name of the file is not next to it, most often with Clang.
- A text with the commit, the date or the folder of the source could be listed apart.
- Whole builds for Windows and macOS, and the reports of the whole builds that were read only in parts.

## How to release

Run `systems` for the commit and wait until it is green. Build with `cmake -S . -B build -DBUILD_TESTING=OFF -DCMAKE_EXE_LINKER_FLAGS=-static`, for x86-64 (`file` says for which machine it is), strip the program, and pack it with `README.md`, `LICENSE` and `NOTICE` as `rsmovedonly-VERSION-linux-x86_64.tar.gz`. Make the tag `vVERSION` on the release page. The README names the tag in the example for the action, so change it there before the release.

## Dates

The work ends on 7 January 2027. No version comes out early for it.

## How the field test works

Clone C, C++ and Objective-C projects in full with `git clone --bare --single-branch`. GitHub search gives the list, and a random number draws from it. Run `rsmovedonly -C repo --direct --all COMMIT^ COMMIT` on each picked commit, with the last version and the new one, one after the other.

- Yes answers: compare the changed files a second way, statement by statement with white space, comments and includes taken out, and read what is left over.
- No answers: draw 100 at random and read them. It is a false alarm when all code only changed its place. A namespace added in front of a name is a change.
- Group all no answers by the kinds of their differences, and look at those where the second script finds the same statements on both sides. A kind that is the only difference in many commits is a false alarm more often than not. This finds more than the 100 do.
- Change one word or number in the new code of each yes, a few times. A yes that stays has to have a reason.
- Read each commit whose answer is another one than before.
- Count first, then write a rule. A rule that says nothing in any commit is not worth its code.
- Write the numbers down here, and the sums in the README. Never write down which project or commit it was.

Which commits: rounds 1 to 6 took those that claim to be a move. The subject has "move only", "moveonly", "pure move" or "code motion", the body says "this commit only moves", or the subject starts with "Move" and has "NFC" in it. From round 7 on a commit counts when it adds a C or C++ file, changes another one, adds at least 20 lines, and removes between 70 % and 130 % as many as it adds. Rounds 7 to 14 also asked for a word like split, move, factor or extract in the subject, later ones did not. Rounds 12 and 14 also have commits that claim to be a move.

Which pull requests: merges with two parents on the main line of projects that have more than 300 of them. The branch has 2 to 30 commits of its own and one common ancestor with the main line. Its title, or at least half of its commit subjects, speak of a move or of a split. For a merge without a title the name of the branch counts. The whole branch has to fit the same rule for files and lines. At most 25 from one project. When every commit alone is a yes, the branch has to be one, and the merge has to have the answer of its branch, unless somebody changed code while merging.

Partial clones save time: `--filter=tree:0` gives the commits alone, which is enough to choose pull requests. They cannot answer questions about files that did not change, so the count itself needs full clones.

## How split was tried

On 31 December 2026, on Linux for ARM with git 2.43:

- 1,309 commits of 47 projects. 981 were picked like those of round 7, but with 50 % to 250 % as many added lines as removed ones, and at least 20 of each. 697 of these were split. In 137 no code goes to another file, 52 already were a move, in 91 every move was given up, and in 4 a file could not be read. The other 328 were drawn from all commits, and 5 of them were split.
- For all 702 pairs of patches a script outside of the tool applied them with an index of its own. The files were those of the commit, and the plain tool said yes to the middle.
- Together these commits have 843,255 changed lines. The first patches have 201,056, the second ones 669,746. The sum is higher, because a line that moves and changes is in both.
- 60 of the split commits, with files that a compiler takes on their own, went through `gcc -fsyntax-only` before, in the middle and after. In 19 a file failed only in the middle. We read some: an old body needs a constant or a class that the commit made or removed.
- 150 calls on the repositories of the projects left all names, sizes, times and rights as they were. `tests/split.cmake` looks at the contents too.
- 12,937 random changes of real files, spoiled with brackets, quotes and bytes, ran with the sanitizers on the last version, and 12,193 on earlier ones of the same day. Nothing crashed, and none needed more than 24 rounds.
- 18 small repositories with NUL bytes, UTF-16, 3,000 namespaces, a line of 6 MB, names like `:(top)x.cpp` and settings that name programs. No such program ran.
- 40,000 functions, half of them moved, took 3 seconds and 363 MB. The longest commit of a project took 37 seconds.

- The program was stopped 40 times at ten moments, with four signals, and by Ctrl-C in a terminal, and ran with too little space for its temporary files or for the patches, also on a small disk that was full. The first version left its temporary folder behind, and now and then one patch without the other. Now nothing stays, and no git goes on running.
- With a plain git: the repository, its `.git`, the home folder, the folder for temporary files and a folder outside have the same names, contents, rights and times before and after, also when the repository can only be read. The program started git 33 times and nothing else, and opened no connection. Links that lead out were not followed. Ten settings and five hooks that name programs, and programs called `git` and `sh` in the project, did not run.
- After `kill -9` no process stayed, and in one of four tries a temporary folder did.
- The code was read once from start to end. This found that a class with only a space changed inside of a string lost its whole move, and that a folder for temporary files inside of the repository was used.
- After the merge with 0.22.4, 260 of the commits above ran again. All answers and the size of all patches were the same.

That try had no Windows, no macOS, no x86-64 and no git before 2.43. The check below has some of them.

## How objects was tried

On 31 December 2026, on Linux on x86-64 with GCC 13 and Clang 18. The commits come from 31 public projects and were picked like those of round 7, but with 60 % to 150 % as many added lines as removed ones. We built the changed `.c` and `.cpp` files of both sides one by one, nothing else of the project, and skipped a commit when one of them did not compile. That happened to most of them, so this is a small count.

Of the commits with a yes, 85 compile with GCC and 81 with Clang:

| Compiler | Debug information | Same | Different | Nothing to compare |
|---|---|---|---|---|
| GCC `-O0` | with and without | 81 | 4 | 0 |
| GCC `-O2` | without | 65 | 19 | 1 |
| GCC `-O2` | with | 69 | 15 | 1 |
| Clang `-O0` | with and without | 78 | 2 | 1 |
| Clang `-O2` | without | 65 | 15 | 1 |
| Clang `-O2` | with | 68 | 12 | 1 |

- In 32 of the 81 with GCC `-O0` the list with line numbers and names of source files is not empty. Without it these would be false alarms.
- The four with GCC `-O0`: a function went to a file that does not include `string.h`, so C takes the result of `strerror` for an `int` and cuts the pointer in half. That is a real mistake, and the text of the function is the same. In another one our own build took a header of the system that has the name of the old one of the project. In the third a method is not inline any more, and the built files of the old side had no copy of it. In the last one GCC takes 8 bytes more on the stack around a call of a function that is not `static` any more.
- We looked at the reports of ten commits that differ with `-O2`. Most name a function that went to another file or one that calls it, and have another number of instructions. We did not follow each one up.
- 51 commits with a no compile too. With GCC `-O0` 43 differ and 8 do not. We looked at four of the 8: a declaration, or code under an `#if` for another system.

Two builds that have to be the same, from up to 70 files of public projects with up to 3,731 functions:

- Plain, with `-ffunction-sections -fdata-sections`, and with `-g`, from GCC and Clang at `-O0` and `-O2`, GCC for ARM and GCC for Windows. What is left: Clang `-O2 -g` has `add` for `or` in one function. GCC for ARM has one `switch` with a compressed table that depends on the space in front of a loop. GCC for Windows leaves out the names of `static` functions that start with a capital `L`, which gives four findings, and one table of exceptions differs.
- The same code with other functions, texts and data in front of it, as Mach-O for x86-64 and ARM, made by Clang on Linux: no difference but the new code, in 1,155 to 2,378 functions.
- 4,705 object files out of static libraries of Linux, 4,962 of MinGW, and the C++ library for ARM, each set against a copy of itself: all are the same, in about three seconds or less.

What must not be the same:

- 400 small changes, one at a time, in the source of these files: a digit, an operator, a letter in a text, a type. 224 of them gave another object file. 218 got `DIFFERENT`. The other six took a `static` away, which does not count on purpose.

What must not end the program:

- 277,000 object files, spoiled at random, with the address and undefined behavior sanitizers, 78,000 of them with the last version. No crash, and none took longer than 0.2 seconds. The unit tests have about 9,000 more. On the way to this version such files found an overflow and a read behind the end of a section, and a library of MinGW used up all memory. All three are repaired.
- The end of each instruction was compared with `llvm-objdump` in libraries with about 32 million instructions for x86-64 and 700,000 for ARM. What did not fit were prefixes that `llvm-objdump` puts on a line of their own, and data between the code of a library.
- Pipes, sockets, links that lead out and in circles, 120 folders in each other, an empty file, 300 MB of zeros, an object file with 400 MB behind it, a name with a line break and escapes, a folder and a file that may not be read. Each one ended with an answer or a message.
- With `strace`: the program started no other one, opened no connection, and opened nothing for writing. Names, sizes, rights and times of the files stayed the same.

Two full rounds ran one after the other on the last version, and neither found anything new: the unit tests with the sanitizers, all tests with GCC, the unit tests and `objects` with Clang, `tests/objects.cmake` with five compilers, the unit tests and `objects` of the program for Windows in Wine, the builds and libraries above, new spoiled files, new small changes, `strace`, and the example of the README.

### The second check, with whole builds

Later on the same day, on Linux for ARM. `src/objects.cpp` and `src/object.cpp` were read once from start to end, and whole projects were built with CMake. The numbers above are from before it. It found these, all are repaired, and each has a test that failed before:

- Four wrong `SAME`: a variable that two files share and that becomes `static` in each of them, the same the other way round, the `static` variable of an inline function that becomes a `static` one, and `thread_local` that goes away when nothing in the build uses the variable.
- In an object file with more than 65,520 sections, the function in one of them was left out.
- Wrong differences: a C++ variable outside of all namespaces that becomes `static`, the address of a function in another file on ARM and with GCC for Windows, functions that run before `main` when many files go to another folder, and on ARM the number of a line that is a `size_t`.

Whole builds with `-O0`, before and after a commit with a yes, all object files of the project and its tests:

| Compiler | Commits | Same | Different |
|---|---|---|---|
| GCC for ARM | 45 of 11 projects | 23 | 22 |
| GCC for x86-64 | 12 of 4 projects | 9 | 3 |
| Clang for ARM, without `-g` | 12 of 4 projects | 9 | 3 |

- In 10 of the 22, nothing differs but a text with the number of the commit, which the build puts into the program. The reports of the others name what [decisions.md](decisions.md#the-machine-code) lists as differences without a mistake, or a build in which some files did not compile. We read parts of them, not every line.
- In two of the three with Clang only line numbers differ, and with `-g` both are the same.
- In about a third of these builds some files did not compile, most often tests, because the compiler is newer than the commit.
- 12 projects, each one built twice in two folders with GCC and `-O0`: 10 the same. One has a text with the folder in it, and one uses `--coverage`. Four of them with `-O2`: the same.
- The biggest build had 40,493 functions in 53 files, and the answer took 2.5 seconds and 148 MB.
- 480 small changes in nine source files, for ARM and x86-64: 111 gave the same object file, the other 369 got `DIFFERENT`.
- 222,000 spoiled object files with the sanitizers, 136,000 of them after the last repair: no crash.
- All tests with GCC on ARM, the unit tests with the sanitizers and with Clang, and `tests/objects.cmake` with GCC and Clang for ARM, for x86-64, for Windows (GCC) and for macOS (Clang). With `strace` no other program, no connection, nothing opened for writing.

Not tried: object files of Visual C++ itself and of the Xcode compiler, Clang wrote the ones for both systems. The program on a real Windows and on macOS, and after this check also on x86-64 and in Wine. Whole builds for Windows and macOS. Compressed debug information, C++20 modules, and `-fnon-call-exceptions`.

## The check of 2.0.0, on 31 December 2026

On Linux on x86-64 with git 2.43, unless it says something else:

- 246 commits of 15 projects, each one also as staged files, as files in the folder and as two folders. All reports were the same as for the commit, and so were the patches of `split --staged`. In the first 59, files that git did not know yet gave two other reports, because a `config.h.in` and a `CMakeLists.txt` were missing. Such files count now, and the other 187 commits had one difference: a `.gen.h` file that the project ignores.
- `.git`, the files and the folder for temporary files were the same after each of these questions.
- 83 settings of git, one at a time, on one commit. No answer changed. One did before the repair of `safe.bareRepository`.
- Two mistakes came up in the first version and are repaired: a shallow clone got no answer, and with `core.autocrlf` a string over two lines counted as changed in `--worktree`.
- As an ordinary user, in a project that can be written and in one that can only be read, with 25 settings and six hooks that name programs, a filter in `.gitattributes`, links that lead out and links to themselves: only git ran, no connection was opened, nothing changed.
- 120 runs, 30 for each question, got one of four signals at a random moment. Nothing stayed, and nothing went on running.
- Strange files in folders, in a working tree and staged, also with the address and undefined behavior sanitizers: names with quotes, line breaks and bytes that are no UTF-8, `.git` in other capitals, pipes and sockets, 300 folders in each other, 20,000 files, 300 MB of random bytes, NUL and UTF-16, a limit for the size of files, no folder for temporary files, files that cannot be read. Each one ended with an answer or a message.
- 4,214 pairs of folders with real files, spoiled at random, with the sanitizers. No crash, and the slowest took 0.2 seconds.
- `tests/now.sh` with git 2.17, 2.25, 2.34, 2.43 and 2.51.
- The hook and the commands of the README, with the static program.
- The program for Windows in Wine: `tests/command_line.cmake` and `tests/split.cmake` as below, and by hand each new question once, names with Turkish letters, and Ctrl-C at 20 moments of `split --staged`.

A file of 300 MB needs about 600 MB of memory with `--folders`, and 11 seconds.

Not tried: a real Windows, Visual C++, Git for Windows, macOS, ARM, the action on GitHub, and folders bigger than the memory. `tests/now.sh` does not run on Windows.

## The check of 1.0.0, on 31 December 2026

It ran on Linux on x86-64, in a workspace without GitHub, and it found four things. All of them are repaired in 1.0.0:

- The code for Windows had never been compiled. GCC for Windows took it, and reading it showed two mistakes: Ctrl-C at the very end could leave the program hanging, and stopping it ended only the first of the two `git.exe` that run on most machines.
- Arguments came in the code page of Windows and were read as UTF-8, so a folder like `wşı` was not found.
- On Windows a folder of the repository in other capitals, `Z:\HOME` for `Z:\home`, was not seen as inside of the repository, and `split` would have written there.
- With `safe.bareRepository=explicit` git refused the temporary repositories, and `split` ended with 2.

After the repairs:

- 518 commits of 15 projects that add a C or C++ file and change another one. 59 are a yes, 449 a no and 10 cannot be told. The program before the repairs gave the same reports and the same patches. 206 of the commits were split. A script put both patches on the old side with an index of its own, got the files of the commit each time, and the state in the middle was a yes each time.
- One word or number in 580 places of the 59 yes answers got a letter or a digit more. Nine stayed a yes: the name of a header three times, an `#if` around nothing but an `#include` or a `#pragma once` five times, and the name of a namespace with nothing in it.
- The programs for Windows, made by GCC, ran in Wine. The unit tests passed, and so did `tests/command_line.cmake`, with and without the settings, and `tests/split.cmake`, apart from the parts about links, about another folder for temporary files and about a git in the current folder. The last two were tried by hand. git was the one of Linux behind a small program with its name. Ctrl-C at 20 moments left nothing behind.
- The tests with git 2.17, 2.25, 2.34, 2.43 and 2.51. Only partial clones fail with the first two, as before.
- `tests/stop.sh`, a repository that can only be read, 25 settings and six hooks that name programs, a trace of all programs that start and of all connections: only git ran, no connection was opened, and names, contents, rights and times stayed the same.
- The steps of the action, taken out of `action.yml` and run by hand, with `tests/action.sh` next to them.

Not tried: a real Windows, Visual C++, Git for Windows, macOS, ARM after the repairs, and the action on GitHub.

## What the rounds found

Commits:

| Round | Commits | Date limit | C or C++ | Yes | No | Unreadable | False alarms in 100 |
|---|---|---|---|---|---|---|---|
| 1 | 1,097 | since 2019 | 957 | 259 | 698 | 0 | 9 |
| 2 | 1,200 | before 2019 for projects of round 1, any date for others | 1,041 | 259, then 271, now 273 | 782, then 770, now 768 | 0 | 2 |
| 3 | 842 | before 2019 for the one project of round 1, any date for others | 784 | 177, now 190 | 597, now 588 | 10, now 4 | 8 |
| 4 | 872 | any, only new projects | 763 | 99, now 173 | 641, now 569 | 23, now 15 | 16 |
| 5 | 804 | any, only new projects | 713 | 162, then 175 | 551, then 538 | 0 | 2 |
| 6 | 1,435 | any, only new projects | 1,044 | 275, now 298 | 764, now 741 | 5 | 4 |
| 7 | 2,600 | any | 2,600 | 513, now 564 | 2,055, now 2,009 | 32, now 27 | 1 |
| 12 | 3,323 | any, only new projects | 3,310 | 1,225, now 1,236 | 2,066, now 2,062 | 32, now 25 | 1 |
| 14 | 1,627 | any, projects of round 13 | 1,598 | 566, now 573 | 1,019, now 1,012 | 13 | 2 |
| 16 | 5,934 | any, only new projects | 5,934 | 1,298, now 1,334 | 4,602, now 4,567 | 32 | 0 |
| 18 | 3,875 | any, projects drawn again | 3,875 | 933, now 935 | 2,920, now 2,918 | 22 | 0 |
| 19 | 2,168 | any, projects under 15 MB | 2,168 | 297, now 301 | 1,849, now 1,845 | 22 | 3 |
| 20 | 1,584 | any, projects from 15 MB | 1,584 | 190, now 191 | 1,388, now 1,387 | 6 | 1 |
| 21 | 1,953 | any, only new projects, under 1 MB or with 5 to 29 stars | 1,953 | 260, now 261 | 1,685, now 1,684 | 8 | 0 |
| 22 | 6,000 | any, projects from 0.3 to 12 MB | 6,000 | 225 | 5,741 | 34 | not read |
| 23 | 3,000 | any, projects from 0.3 to 12 MB that rest since 2022 or have 10 to 29 stars | 3,000 | 95 | 2,889 | 16 | not read |
| 24 | 3,000 | any, other projects of the same kind | 3,000 | 100 | 2,881 | 19 | not read |

The later numbers are after the rules changed. Rounds 1 to 6 were not counted again with later rules.

Pull requests:

| Round | Projects | Pull requests | Commits in them | Yes | No | Cannot tell | False alarms in the no answers |
|---|---|---|---|---|---|---|---|
| after 7 | 69 | 542 | 2,837 | 38 | 495, now 501 | 9, now 3 | 0 in 99 |
| 15 | 226 | 790 | 4,670 | 66, now 76 | 720, now 712 | 4, now 2 | 0 in 100, 10 more by grouping |
| 18 | 139 | 465 | 2,539 | 87, now 89 | 378, now 376 | 0 | 1 in 100, 2 more by grouping |
| 20 | 63 | 144 | 630 | 19 | 124 | 1 | 0 in 100 |

In every round, each branch whose commits are all a yes alone was a yes too.

The rounds that are missing in the table looked for one thing, with commits picked for it:

- Round 8, 5,829 commits, for files that cannot be read. It found eight wrong yes answers of 0.7.0. In five the reader had stopped at a character it did not know, and the change came after it. In three a macro line with a semicolon got a second copy, and counted as a declaration. 42 answers could not be told because of a file, now 5.
- Rounds 9 and 10, 4,269 and 3,142 commits, for wrong yes answers that were found by thinking about the rules and by random copies of lines. Eight yes answers became a no, seven of them because an `#include` in the same file stands under another `#if`.
- Round 11, 9,419 commits, for include guards that somebody still asks for. One yes became a no.
- Round 13, 10,627 commits, for macros and questions that go to another file. The note comes in 13 of them, and 11 are right.
- Round 17, 4,524 commits, for headers between two pragma lines. No yes became a no, seven no answers became a yes.
- Before 0.7.0 there were three small counts. 112 commits with Objective-C categories: 4 yes, 13 with the rule. 290 commits that move a `.proto`, `.fbs` or `.capnp` file: 57 more with a yes. 1,708 `.m` and `.mm` files of five projects: all but one can be read, and that one is broken on purpose.

How often the followed pragmas come up, in the newest commits of 426 to 607 projects:

- A header leaves a pragma open, and a class or function of another file gets it: 34 of 607. Through another header: 35 of 430 get it, and in 18 it changes the state of code.
- A header stands between two pragma lines and has code that needs them: 12 of 430. In 6 of 426 the header did not change, and only the `#include` that leads to it could go.
- A macro for a followed pragma: 35 of 330.
- `init_seg` 9, `options align` 7, `execution_character_set` 5, `ms_struct` 1, `vtordisp` 1, `bitfield_order` 0 of 607.
- `data_seg` 9, `const_seg` 6, `clang fp` 3, `runtime_checks` 3, `code_seg`, `bss_seg` and `clang section` 2 each of 339.

No commit of any round shows most of these. The rules have tests, and they cost no yes answer that was right.

## The check of 0.22.4, on 31 December 2026

It began four times, because it found something each time, and all of this is repaired in 0.22.4: git settings of a partial clone that name programs, the cleanup of git after a fetch, options as inputs of the action, strings with a dollar sign, and an include guard that comes to a list. After the last repair the part that needs no GitHub ran from the start and found nothing:

- 2,337 commits that this version had not seen. No answer changed from 0.22.3. Two reports have a line about a new include guard more. The second script left lines in some of the 64 yes answers, and nothing in them is a wrong yes.
- 1,000 random programs of three to four files were moved, 85 of 100 were spoiled on the way, and all were built and run before and after. 393 got a yes. 329 of these print the same, and 64 do not compile any more, most of them because a function became `static` or an `#include` went. None prints something else.
- 97 kinds of lines got one copy more or less in six places, 1,164 cases. A yes comes only for lines that [decisions.md](decisions.md) names.
- 644 spots of yes answers were spoiled, 24,138 changes ran with the sanitizers, 206 small repositories stand for the sentences of decisions.md, and the tables of small changes and the strange input ran again.
- 150 commits were asked in eight more ways: twice, from another folder, with other languages and variables, and from a clone. The reports were the same.

The test that the tool leaves a repository alone:

- All files of a repository, of its `.git`, of the home folder and of the folder for temporary files have the same names, contents, rights and times after each kind of call, also when the program is stopped in the middle. A repository that can only be read works. A partial clone gets the files that git fetches.
- The tool starts only git, and opens no connection in a full clone. Links that lead out of the repository are not followed.
- Hooks, filters, pagers, and other programs that the repository names did not run, and neither did programs in it with the names of tools. This ran with a git that also keeps such programs away by itself, so it says less than it seems for a full clone. `tests/command_line.cmake` asks the same, and on the runners of GitHub it will do so with a plain git. The partial clones do not have this doubt, because there the programs did run before the repair.
- Names of files and inputs of the action with quotes, `$(...)`, line breaks and `::error::` ran nothing and gave no command to the runner.

## The check of 0.22.3, on 31 December 2026

It was not finished, because it found something at the start. All of this is repaired in 0.22.4:

- The action built the tool from inside of the repository that it checks, see the [changes](../CHANGELOG.md). `tests/action.sh` puts programs into that place that must not run. On Linux the old action failed with them.
- A wrong yes with `.gitattributes`. It came up when small repositories got files that git calls binary. No field round could show it as a changed answer, and the commits below have none.
- A `using` line that came or went next to code that stayed in its file was listed as accepted. A spoiled commit led to it.

What else it had:

- 3,000 commits of 900 projects. 89 are a yes, 2,901 a no, and 10 cannot be told. Some of these commits may have been in an earlier round, so they are no round of their own. No answer changed. The second script left lines in 30 of the 89 yes answers. We looked at four of these again in the commit, and read the lines of the others. Nothing in them is a wrong yes.
- 748 spots of these yes answers were spoiled in 36 ways, and apart from the `using` line those that stayed a yes have the reasons of round 22.
- 39,311 changes with the sanitizers, from 774 files of 80 projects: no crash. The strange input by hand and the tables of small changes gave the same as before.

## The check of 0.22.2, on 31 December 2026

It found no wrong yes. One commit of 210 lines ended the program, because it needed more than 6 GB: a header with an open `#pragma pack(push, 8)` came in on very many ways. This is fixed in 0.22.3, and no other answer of round 24 changed.

- Round 24: 3,000 commits of 681 projects. The second script left lines in 25 of the 100 yes answers, and nothing in them is a wrong yes.
- 931 spots of these yes answers were spoiled, in 36 ways. 52 stayed a yes, for the same reasons as before.
- 206 small repositories for the sentences of [decisions.md](decisions.md), and 60 more for methods that leave their class or go back and lose a word like `explicit`, `virtual` or `const` on the way: no wrong yes.
- The tables of small changes gave the same as before. 63,776 changes with the sanitizers, from 800 files of 80 projects, ended in no crash. The strange input by hand and the four older versions of git gave the same as before.
- 260 commits had the same report from the x86-64 program, in an emulator, and from the one for ARM.
- The package, the commands of the README in a fresh folder, the action in [rsMovedOnly-example](https://github.com/Revengesuzuki/rsMovedOnly-example) and the tests on Linux, Windows and macOS were fine.

## The check of 0.22.1, on 31 December 2026

It found three kinds of wrong yes answers, and all are fixed in 0.22.2:

- Settings of git. The program ran with 24 settings that change what git prints, one at a time, and with the four variables for the names of files. `color.ui`, `color.grep`, `grep.column` and three of the variables changed answers. No round could find this, because all of them ran with the same settings.
- An `#include` with the name of its own file, when no such header is in the repository. It came up when each line of [decisions.md](decisions.md) got a small repository of its own, 206 of them. In round 23 one yes became a no with the first repair, and that was a false alarm: Unreal Engine writes `x.generated.h` from `x.h`. The tool knows this now.
- A source file that becomes a symbolic link. The list of strange input had one, but as the only change, and then the answer was "cannot tell".

The same check found four sentences in decisions.md that said more than the tool does, and a wrong sum in the README.

What else it had:

- Round 23: 3,000 commits of 691 projects. No answer changed from 0.22.1 to 0.22.2. The second script left lines in 31 of the 95 yes answers, and nothing in them is a wrong yes.
- The 53 no answers with only one difference were read. One is a false alarm, a `Q_PROPERTY` line that stands before other code now.
- 833 spots of these yes answers were spoiled, in 36 ways. 53 stayed a yes, for the reasons that round 22 has: `;;`, `static`, the order of members and declarations, the name of a header, a `private:` right behind `class A {`.
- The tables of small changes, with 492 and 2,562 cases and the 28 kinds of class members: nothing new.
- The program with the sanitizers, 793 files of 80 projects and a new random number: 72,748 changes, no crash, 0.6 seconds for the slowest.
- The strange input by hand, as in round 22: an answer or a message each time.
- The command line test with git 2.17.1, 2.25.1, 2.30.2, 2.34.1 and 2.43.0. Everything works but partial clones, which need 2.30. With 2.17 git cannot get the missing files and the tool stops with 2, or it answers as in a full clone. With 2.25 it says that it cannot look them up.
- All of this ran on Linux on ARM. The package for x86-64 ran the command line test there too, in an emulator.
- A repository with SHA-256 names works. One small move was tried in it.
- Not tried: git for Windows and git of macOS in old versions, and file systems other than those of the runners.

## Round 22, on 31 December 2026

No field round found what 0.22.0 fixes. A table did: 28 kinds of class members, each `private` and then `public`, 36 kinds of code, each in ten pairs of places like `namespace n` and `namespace m`, and 492 small changes of words like `virtual` or `const`, all in the same file and into another one. All have to be a no. What is left is a yes on purpose: two globals in another order, `static` against an unnamed namespace, `extern "C"` around types, and preprocessor lines in another namespace.

6,000 commits of 917 projects, each with the version before and the new one. They add or remove a C or C++ file and change another one.

- No answer changed, in three steps from 0.21.1 to 0.22.1. 225 are a yes.
- About 50 reports have other lines, most of them an access label. Two of these were looked up in the commit and are right. Two projects write `__Cplusplus`, and one has `#ifdef 0` around the end of an `extern "C"`.
- The no answers were not read again, because none is new.
- The second script left lines in about a quarter of the yes answers. Nothing in them is a wrong yes: declarations, `static`, copied `using` lines and namespaces that are written in another way.
- 3,733 spots of the yes answers were spoiled, in 36 ways. 204 stayed a yes. Two of them led to 0.22.1: an `#ifdef` around a closing bracket, and a renamed header under another `#if`. The others are a yes on purpose: the name of a header, `static`, a second declaration, the order of members, and `extern "C"` where nothing is C++.
- A class with its methods in another file, and each of its words dropped, doubled, swapped with the next one or changed: 2,562 cases. What is left mean the same or does not compile, like `static static`, `;;`, or a parameter without its name in a new declaration.

**Strange input.** A program with the address and undefined behavior sanitizers read 675 files of 60 projects, spoiled them at random and compared them. It found the raw string that never ends at once. After that 64,016 changes ended in no crash, and the slowest took three seconds with the sanitizers. By hand: empty files, NUL, random bytes, UTF-16, 100 MB in one line, 100 MB of numbers (29 seconds, 2.9 GB), 300,000 functions that move (17 seconds, 1.1 GB), 20,000 renamed files, links, folders, missing and broken git objects. All end with an answer or a message.

## Round 21, on 31 December 2026

Two sets of full clones, all found by GitHub search. 871 projects are called header-only or have that topic, because a library that is a header alone is often a normal library too. 7,100 others are smaller than 1 MB or have 5 to 29 stars, and 1,800 of them were drawn. No round had projects like these before.

**Counted first**, in 19,045 commits of the 871 that add a C or C++ file and change another one, at most 120 from one project:

- A macro that means `inline` or nothing comes in front of a method that went to another file: 32 commits of 10 projects. In front of a function: 14 of 9. It goes away from a method that moved in 13. On the 180 commits with such a macro 0.21.0 gives five new yes answers, in three projects, and 62 reports are shorter.
- A new file has the text that stood where it is included: 33 commits. No list like `row(a, 1)` is among them, so there is no rule for the order of such lists.
- An `#include` inside of a namespace or a class for a file of the change: 299 commits of 58 projects. In four, from four projects, a namespace that the file does not say itself was all the difference. They are a yes now.

**The round.** 1,953 commits of 695 projects, at most eight from one.

- None of 100 no answers was a false alarm. The second script found the same statements on both sides in 39 of the no answers, and none of these is a false alarm. Most of them change a macro, an `#if` or an include.
- No yes became a no, and one no became a yes.
- The second script left lines in 43 of the 261 yes answers. Nothing in them is a wrong yes: new declarations, default arguments, category names of Objective-C, and makefiles named `Makefile.inc`.
- One word or number got a letter or a digit more, 1,004 times. 16 got a yes again, 14 in the name of a header, one in such a makefile, and one in the `#ifdef __cplusplus` around an `extern "C"`. The last one was a wrong yes in a repository with C++ files, and it is a no now. None of the 5,161 commits here has another answer because of that rule.

**The header-only projects** ran too, 3,208 commits of 606 projects, at most 14 from one. This is no round, because some of them may have been in an earlier one. 536 got a yes with 0.20.0, and 543 with 0.21.0, among them the same 536.

- Three commits ended both versions, because they needed more memory than the 8 GB of the machine. All three are of one project, with a copy of a big library in it. See the slow spots.
- `A<B<int> >` became `A<B<int>>` in 35 commits of 32 projects of both sets, and in two of them that was all the difference.
- `@import X;` for `#import <X/x.h>` came up in six commits of three projects, and only once in a commit that moves code. There is no rule.
- `#ifndef DOXYGEN` around code came or went in more than 20 commits of ten projects, and in none of them was it all the difference.

## Round 20, on 27 December 2026

Two sets of full clones. GitHub search gave 3,410 projects with 15 to 90 MB and more than 30 stars, and 430 were drawn. It also gave 4,623 projects under 15 MB that changed in December. All of these were looked at, and 175 have more than 300 merges.

**Counted first**, in 24,753 commits of the 430 that add a C or C++ file and change another one, at most 140 from one project:

- A method leaves its class or goes back into it: more than 500 commits. In 34 of them the class is a template, which was always a no. In 17 the return type needs a name in front that is not the class itself, like `Base::State`. On these commits the new rule changes 23 reports, most of them to a shorter one, and makes one a yes. A macro that only the declaration has is all the difference in one more.
- An `#include` that a macro writes is new in 71 commits. In 8 of them an unchanged file has the same line, and each has a dozen other differences or more. So the tool does not look there.

**The rounds.** 1,584 commits of 329 projects, at most six from one, and the 144 pull requests in the table.

- One of the 100 no answers of the commits was a false alarm: a list of lines like `row(a, 1.e-3)` for a macro with a small name. It was read as one long declaration. It is a yes now.
- No yes became a no. One commit went from no to yes in the round, and two more in the commits that were counted first.
- 0.19.0 did not end within five minutes for two commits with very long generated functions. 0.20.0 takes less than one.
- The second script went over all 210 yes answers and left lines in 20. Nothing in them is a wrong yes: new declarations, `extern` lines, version ids, a default argument that went to the declaration, and two makefiles named `Makefile.inc`.
- One word or number of the new code got a letter or a digit more, 636 times. 17 got a yes again. 14 are in the name of a header in an `#include`, two in such a makefile, and one stands under `#if 0`.
- The 1,582 commits that both versions finish took 938 seconds with 0.19.0 and 741 with 0.20.0, two at a time.

## Counted, and no rule

- A copy of `#pragma GCC visibility push` and `pop`, or of `push_macro` and `pop_macro`, in a new file. 65 and 107 commits touch such lines, and in none of them are they all the difference.
- A `main` that went away because two test programs became one. In none of 224 commits with a `main` in the list is that all.
- A function that goes to a file which has the same `#include "types.h"` without the `#pragma pack(push, 1)` in front of it. 11 of 16,152 commits have such a pair of files, and the rule that was written had nothing to say in them. See [decisions.md](decisions.md#headers-between-two-such-lines).
- Files of C++20 modules, `.cppm` and `.ixx`. Two of 430 small projects have some, and nobody has `import <x>;`. A module that is split gets a no, because `export module` and `import :part;` are new code.
- An `#ifndef NAME_H` without its `#define`. The tool could take it for a guard, but then nobody would see a guard that lost its `#define`.
- An `#include` that a macro writes and that only an unchanged file has, see round 20.

## Slow spots

All of these came up in a commit or two that took far too long:

- `git grep` with UTF-8 needs very long for lines with many spaces, like in a PDF file. The tool starts git in the C locale and asks only about source files.
- `[[:space:]]*` at the start of a pattern also matches the ends of lines. The patterns have only spaces and tabs.
- A question for each new include is slow in a big repository. All `#include` lines are read in one go.
- A file with 18,853 lines like `{"a", "b"},`, and changes with thousands of new functions. Nothing may look at all tokens or all pairs again for each one.
- A partial clone without a way to its server asked for the old files again for each include.
- The state of a pragma that a header leaves open under an `#if` had one more condition for each way that leads to the header. With headers that include each other in many ways the text doubled again and again, up to 6 GB for a change of 21 lines. It is cut at 4,000 characters since 0.21.0.
- Two commits with 12 million lines of generated tables need more than 8 GB, because all text of a change is in memory. Of 5,161 other commits the biggest needs 1.1 GB, and all but 98 stay under 200 MB.
- A header with an open `#pragma pack(push, 8)` that many headers hand on, see the check of 0.22.2.
- For each function that got or lost an `extern "C"` the tool read all files of the repository, see 0.22.4 in the [changes](../CHANGELOG.md).
- Each `//` comment was searched for a carriage return up to the end of the file. A repository with a header of 7.6 MB took 26 seconds for one commit, 4 since 0.20.0.

## Rules for this repository

Everything is in English. The README says only what was tried. Commits, tags and releases carry the name Revengesuzuki and nobody else's. No code under a license that does not fit GPL-3.0.
