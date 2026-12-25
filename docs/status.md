# Where the work stands

Last change to this page: 25 December 2026. The version in `CMakeLists.txt` is 0.5.0. 0.1.0 to 0.5.0 were all released on that day, in this private repository.

## Done

- Reading C and C++ into pieces: `src/lexer.cpp`, `src/pieces.cpp`
- Matching the pieces of both sides: `src/compare.cpp`, rules in [decisions.md](decisions.md)
- Finding the old lines a new function was cut from: `src/align.cpp`, `splitFunctions` in `src/compare.cpp`
- Lines that follow moved code (includes, `#define` copies, `#undef`, `using namespace`): `softLeftovers` in `src/compare.cpp`
- Questions about unchanged files: `Repository` in `src/compare.h`, answered in `src/main.cpp` with `listFiles` and `hasInclude`
- Reports that save reading: `onlyPrefixes` for a namespace in front of names, `notLookedUp` for includes that a partial clone cannot look up, both in `src/compare.cpp`, printed by `explain` in `src/main.cpp`
- Code that left its `#if`: `leftBehind` and `findConditions` in `src/compare.cpp`, printed with lines of the build files by `explainConditions` in `src/main.cpp`
- Generated headers with a source in the repository: `writtenFrom` in `src/compare.cpp`
- Objective-C: `objectiveC` in `src/pieces.cpp`, and `isObjectiveC` in `src/git.cpp` tells `.m` files of other languages apart
- Parameter names in declarations: `otherNames` and `otherwiseNamed` in `src/compare.cpp`, counted as `namesOnly`
- Classes that leave the class around them: `matchNestedClasses` in `src/compare.cpp`
- Methods that go to another category of their class: `matchCategories` in `src/compare.cpp`
- `extern "C"` where it means nothing: `matchLanguages` in `src/compare.cpp`, with `hasCpp` of `Repository`
- `#if` lines that say nothing about the code: `findChecks` and `findGuard` in `src/pieces.cpp`
- Names in the report for pieces that end in both branches of an `#if`: `callName` and `tailOf_` in `src/pieces.cpp`
- GitHub Action: `action.yml`. `test.yml` runs it on a small repository with one clean and one spoiled move
- Tests: `tests/cases.cpp` for rules, `tests/reading.cpp` for the parser, `tests/spoil.cpp` for spoiled moves, `tests/command_line.cmake` for the program itself

## Next, in this order

1. A seventh count, if there is time before 21 January. Round 6 took 476 clones to find 1,435 commits, so new projects are getting rare. Look for other kinds of commits first: a class or a file that was split, with a message that does not say "move only".
2. An `#error` whose text names the header, when that header gets another name. It was all the difference in one commit of round 6. The `#ifdef` around it has another name then too.
3. A property that goes to a named category, when both of its methods are written out in the change. It is a no today. Four of the 112 commits below move such a property.

## How to release

Run `systems` for the commit and wait until it is green. Build with `cmake -S . -B build -DBUILD_TESTING=OFF -DCMAKE_EXE_LINKER_FLAGS=-static`, strip the program, and pack it with `README.md`, `LICENSE` and `NOTICE` as `rsmovedonly-VERSION-linux-x86_64.tar.gz`. Make the tag `vVERSION` on the release page. The README names the tag in the example for the action, so change it there before the release.

## Dates

New features until 20 January 2027, only checks and fixes from 21 January, last version on 23 January, end on 25 January.

## How the field test works

Clone some big C++ projects with `git clone --bare --filter=blob:none --single-branch`, or `--filter=tree:0` for the biggest. Run `rsmovedonly -C repo --direct --all COMMIT^ COMMIT` on each picked commit.

- Yes answers: compare the changed files a second way, statement by statement with white space, comments and includes taken out, and read what is left over.
- No answers: draw 100 at random and read them. It is a false alarm when all code only changed its place. A namespace added in front of a name is a change.
- Count with the rules as they are, and change the rules only after the count.
- Write the numbers down here, and the sums in the README. Never write down which project or commit it was.

Which commits: the subject has "move only", "moveonly", "pure move" or "code motion", the body says "this commit only moves", or the subject starts with "Move" and has "NFC" in it. The second round also took subjects that start with "move" (after a prefix like `net:`) when the message says there is no functional change. Leave out the first group in projects where "move-only" is a kind of type or "code motion" an optimization.

| Round | Commits | Date limit | C or C++ | Yes | No | Unreadable | False alarms in 100 |
|---|---|---|---|---|---|---|---|
| 1 | 1,097 | since 2019 | 957 | 259 | 698 | 0 | 9 |
| 2 | 1,200 | before 2019 for projects of round 1, any date for others | 1,041 | 259, then 271, now 273 | 782, then 770, now 768 | 0 | 2 |
| 3 | 842 | before 2019 for the one project of round 1, any date for others | 784 | 177, now 190 | 597, now 588 | 10, now 4 | 8 |
| 4 | 872 | any, only new projects | 763 | 99, now 173 | 641, now 569 | 23, now 15 | 16 |
| 5 | 804 | any, only new projects | 713 | 162, then 175 | 551, then 538 | 0 | 2 |
| 6 | 1,435 | any, only new projects | 1,044 | 275, now 298 | 764, now 741 | 5 | 4 |

The later numbers are after the rules changed. Rounds 1 to 5 were not counted again with the rules of 0.5.0. The 273, the 190, the 173, the 175 and the 298 were checked the second way, no wrong yes. The partial clones cannot answer the question about outside includes, so two more commits that needed it were no there. One of them was tried again in a full clone and is a yes.

Round 3 took at most 170 commits from one project, 250 from the biggest, so that one does not fill the sample. One commit with 609 files was still downloading when the 100 were drawn, so it was not in the draw. Two commits changed only makefiles named `Makefile.inc`. They count as C in the 784 and not in the numbers after "now".

Round 4 took at most 120 commits from one project, 170 from the biggest. All 16 false alarms are the same kind, from one series of commits in one project, and the other 84 have none. With them, 55 commits of the round have such a header. Seven commits changed only `.dsc.inc` or `.fdf.inc` files, which are rules of a firmware build. They count as C in the 763 and not in the numbers after "now". One commit with only `.mm` files is the other way round.

Round 5 took commits of 64 projects with the same limits. In one project that began as a copy of another one, only commits after the split counted. The two false alarms were a new declaration that leaves out parameter names, and a frame line of Objective-C that was read as part of the next declaration. One more of the 100 needed a full clone and is a yes there. Of the three commits in the round where such an include was the only difference, two were tried in a full clone, and both are a yes.

Round 6 took commits of 167 projects, at most 120 from one. The sources of the five unreadable commits are broken themselves or have a macro that hides a bracket. The four false alarms were an include guard inside an `#ifdef` with an `#error` (two commits), methods that went from a category to their class, and a declaration that left `extern "C"` while its function is in a `.c` file. Grouping all no answers found the other kinds of this round: a guard behind includes, `#if 1`, two slashes in an include, a macro in front of a namespace, `END_TEST`, a `DECLARE` line for a `DEFINE` line, `G_GNUC_INTERNAL`, a base class from inside the class around it, and a forward declaration in C that is written in another way. In seven commits an include that a partial clone cannot look up is all the difference. Two of them were tried in a full clone, and both are a yes.

Spoiled commits: in commits with a yes, one word or number in the code of the new side got a letter or a digit more, 2,430 times, each time in a repository with only the changed files. Six got a yes again. All six are the name of a category in a line like `@interface A (B)`, which the rules accept.

Categories were tried apart from the rounds, on 112 commits of 15 Objective-C projects whose message speaks of a category or an extension. In 50 of them a method went to another category or class. Yes answers went from 4 to 13. In most of the others the methods changed as well.

Generated headers were tried apart from the rounds too, on 290 commits of 17 projects where a `.proto`, `.fbs` or `.capnp` file with the same name goes away in one directory and appears in another. `git log --no-renames --name-status --diff-filter=AD` finds them in a clone with `--filter=blob:none`. Before the rule for such headers, 10,101 differences in their reports were lines of such includes. After it there were 1,380, and 57 more commits got a yes. The 57 went through the second script too.

The Objective-C reader was tried on 1,708 `.m` and `.mm` files of five projects. It reads all but one, a test file that is broken on purpose.

Fetching is fast when the trees and the files of all picked commits are asked for at once: clone with `--filter=tree:0`, then `git fetch --filter=blob:none --stdin` with the tree ids of the commits and their parents, then the same with the file ids from `git diff-tree`. 872 commits took four minutes that way, and the count itself less than one. Add `-c fetch.negotiationAlgorithm=noop`, or some servers leave the trees out because they believe the clone has them. Some hosts also need `--filter=blob:limit=50m` in the last step.

It helps to group all no answers by the kinds of their differences, not only the 100. A kind that is the only difference in many commits is a false alarm more often than not. Round 4 found the version ids, the include guard with a value and the longer include paths like that.

## Rules for this repository

Everything is in English. The README says only what was tried. Commits, tags and releases carry the name Revengesuzuki and nobody else's. No code under a license that does not fit GPL-3.0.
