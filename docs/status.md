# Where the work stands

Last change to this page: 26 December 2026. The version in `CMakeLists.txt` is 0.8.0. 0.1.0 to 0.5.0 were released on 25 December, 0.6.0 to 0.8.0 on 26 December, all in this private repository.

## Done

- Reading C and C++ into pieces: `src/lexer.cpp`, `src/pieces.cpp`
- Matching the pieces of both sides: `src/compare.cpp`, rules in [decisions.md](decisions.md)
- Finding the old lines a new function was cut from: `src/align.cpp`, `splitFunctions` in `src/compare.cpp`
- Lines that follow moved code (includes, `#define` copies, `#undef`, `using namespace`): `softLeftovers` in `src/compare.cpp`
- Questions about unchanged files: `Repository` in `src/compare.h`, answered in `src/main.cpp` with `listFiles` and `Includes`, which fetches files in a partial clone
- Reports that save reading: `onlyPrefixes` for a namespace in front of names, `notLookedUp` for includes that a partial clone cannot look up, both in `src/compare.cpp`, printed by `explain` in `src/main.cpp`
- Code that left its `#if`: `leftBehind` and `findConditions` in `src/compare.cpp`, printed with lines of the build files and includes by `explainConditions` in `src/main.cpp`
- Generated headers with a source in the repository: `writtenFrom` in `src/compare.cpp`
- Objective-C: `objectiveC` in `src/pieces.cpp`, and `isObjectiveC` in `src/git.cpp` tells `.m` files of other languages apart
- Parameter names in declarations: `otherNames` and `otherwiseNamed` in `src/compare.cpp`, counted as `namesOnly`
- Classes that leave the class around them: `matchNestedClasses` in `src/compare.cpp`
- Methods that go to another category of their class: `matchCategories` in `src/compare.cpp`
- `extern "C"` where it means nothing: `matchLanguages` in `src/compare.cpp`, with `hasCpp` of `Repository`
- `#if` lines that say nothing about the code: `findChecks`, `findGuard` and `findInnerGuards` in `src/pieces.cpp`
- `#error` lines that name their header: `matchErrorLines` in `src/compare.cpp`
- Properties whose methods have bodies: `writtenOut` in `src/compare.cpp`
- Functions that lost a `static` and their `#if` at once: `matchOtherConditions` in `src/compare.cpp`
- Names in the report for pieces that end in both branches of an `#if`: `callName` and `tailOf_` in `src/pieces.cpp`
- `@import X;` like an include: `importsModule` in `src/pieces.cpp`, and `Includes::has` in `src/git.cpp`
- The `if` lines around a file in a build file: `BuildConditions` in `src/build.cpp`
- Unreadable files that change nothing, and a no in spite of them: `unreadable`, `findUnread` and `certain` in `src/compare.cpp`
- Lines that only look like a declaration: `unclear` and `callsMacro` in `src/compare.cpp`
- GitHub Action: `action.yml`. `test.yml` runs it on a small repository with one clean and one spoiled move
- Tests: `tests/cases.cpp` for rules, `tests/build.cpp` for build files, `tests/reading.cpp` for the parser, `tests/spoil.cpp` for spoiled moves, `tests/command_line.cmake` for the program itself

## Next, in this order

1. A changed `#define` is reported as gone and new. Its text is one token, so nothing shows which word is another one. A settings list of 400,000 characters makes that hard to read.
2. `DEFINE_TEST_MAIN(x);` at the end of a new test program is a no, while a copied `main` is a yes with a note. Two commits have it. The macro is not known to be a `main`, so look at how other projects write it first.
3. Look for more wrong yes answers. The eight of round 8 came from places that no spoiled test had touched. The spoiled tests could also add a second copy of a line, and change something behind a character that the reader does not know.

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
| 7 | 2,600 | any | 2,600 | 513, now 564 | 2,055, now 2,009 | 32, now 27 | 1 |

The later numbers are after the rules changed. Rounds 1 to 6 were not counted again with later rules. The 273, the 190, the 173, the 175, the 298 and the 564 were checked the second way, no wrong yes. Before 0.7.0 the partial clones could not answer the question about outside includes, so two more commits that needed it were no there. One of them was tried again in a full clone and is a yes.

Round 3 took at most 170 commits from one project, 250 from the biggest, so that one does not fill the sample. One commit with 609 files was still downloading when the 100 were drawn, so it was not in the draw. Two commits changed only makefiles named `Makefile.inc`. They count as C in the 784 and not in the numbers after "now".

Round 4 took at most 120 commits from one project, 170 from the biggest. All 16 false alarms are the same kind, from one series of commits in one project, and the other 84 have none. With them, 55 commits of the round have such a header. Seven commits changed only `.dsc.inc` or `.fdf.inc` files, which are rules of a firmware build. They count as C in the 763 and not in the numbers after "now". One commit with only `.mm` files is the other way round.

Round 5 took commits of 64 projects with the same limits. In one project that began as a copy of another one, only commits after the split counted. The two false alarms were a new declaration that leaves out parameter names, and a frame line of Objective-C that was read as part of the next declaration. One more of the 100 needed a full clone and is a yes there. Of the three commits in the round where such an include was the only difference, two were tried in a full clone, and both are a yes.

Round 6 took commits of 167 projects, at most 120 from one. The sources of the five unreadable commits are broken themselves or have a macro that hides a bracket. The four false alarms were an include guard inside an `#ifdef` with an `#error` (two commits), methods that went from a category to their class, and a declaration that left `extern "C"` while its function is in a `.c` file. Grouping all no answers found the other kinds of this round: a guard behind includes, `#if 1`, two slashes in an include, a macro in front of a namespace, `END_TEST`, a `DECLARE` line for a `DEFINE` line, `G_GNUC_INTERNAL`, a base class from inside the class around it, and a forward declaration in C that is written in another way. In seven commits an include that a partial clone cannot look up is all the difference. Two of them were tried in a full clone, and both are a yes.

Round 7 took another kind of commit, so projects of earlier rounds were allowed: 2,600 commits of 147 projects, at most 40 from one, each commit once even when a fork has it too. The subject speaks of a split, or of taking something out into another file, header or class. Commits whose message has one of the phrases above, or says that nothing changed, were left out. Of these, a commit counted when it adds a C or C++ file, changes another one, adds at least 20 lines, and removes between 70 % and 130 % as many as it adds. The one false alarm was a guard around a part of a header. Two more of the 100 needed a full clone and are a yes there. Most no answers are right: a class that was split has members in another class now, and a function that lost its `static` often got another name. Grouping all no answers found the other kinds of this round: an `END_X()` line before other code, a copied `#error`, `DECLSPEC_HIDDEN`, one of two equal includes, an include that went from a file which now includes the new header, an unused `using N::X;`, `#undef` inside `extern "C"`, a frame with a semicolon, a macro with two forms, and a space in `@ "text"`.

Spoiled commits: in commits with a yes, one word or number in the code of the new side got a letter or a digit more, 2,430 times, each time in a repository with only the changed files. Six got a yes again. All six are the name of a category in a line like `@interface A (B)`, which the rules accept. The same was done after round 7, 2,092 times in 419 commits. Five got a yes: four words stand under `#if 0`, and one is the parameter name in `template <long l> struct X;`.

Categories were tried apart from the rounds, on 112 commits of 15 Objective-C projects whose message speaks of a category or an extension. In 50 of them a method went to another category or class. Yes answers went from 4 to 13. In most of the others the methods changed as well.

Generated headers were tried apart from the rounds too, on 290 commits of 17 projects where a `.proto`, `.fbs` or `.capnp` file with the same name goes away in one directory and appears in another. `git log --no-renames --name-status --diff-filter=AD` finds them in a clone with `--filter=blob:none`. Before the rule for such headers, 10,101 differences in their reports were lines of such includes. After it there were 1,380, and 57 more commits got a yes. The 57 went through the second script too.

The Objective-C reader was tried on 1,708 `.m` and `.mm` files of five projects. It reads all but one, a test file that is broken on purpose.

Fetching is fast when the trees and the files of all picked commits are asked for at once: clone with `--filter=tree:0`, then `git fetch --filter=blob:none --stdin` with the tree ids of the commits and their parents, then the same with the file ids from `git diff-tree`. 872 commits took four minutes that way, and the count itself less than one. Add `-c fetch.negotiationAlgorithm=noop`, or some servers leave the trees out because they believe the clone has them. Some hosts also need `--filter=blob:limit=50m` in the last step.

`git diff-tree --numstat` in a bare partial clone reads the attributes of `HEAD` and fetches trees for that. `--attr-source=4b825dc642cb6eb9a060e54bf8d69288fbee4904`, the empty tree, stops it.

It helps to group all no answers by the kinds of their differences, not only the 100. A kind that is the only difference in many commits is a false alarm more often than not. Round 4 found the version ids, the include guard with a value and the longer include paths like that.

## Files that cannot be read

Round 8, on 26 December 2026. It was made for unreadable files and not to count false alarms, so no 100 answers were drawn. 7,830 commits of 49 projects, at most 160 from one, the newest ones whose subject has one of the words split, move, moved, moving, factor, extract, separate or relocate. 5,829 of them change C or C++ files.

| | 0.7.0 | 0.8.0 |
|---|---|---|
| Yes | 783 | 782 |
| Cannot tell because of a file | 42 | 5 |

- Of the 42, 30 are a no now, and 7 are a yes. In the seven the broken files only have another path.
- Most of the 42 files are broken themselves: a bracket is missing in code that is behind an `#if`, so no compiler saw it. One was a mistake of the reader. `1'000'000` in a macro was taken for the start of a character. Another one, `@ {` with a space in Objective-C, was hidden by the first wrong yes below.
- Eight yes answers of 0.7.0 were wrong. In five the reader had stopped at a character it did not know, at the same place on both sides, and the change came after it. The file counted as unchanged. In three a macro line with a semicolon got a second copy, and counted as a declaration. All eight have a test now.
- To see whether the new no can be wrong, each changed file of the commits with a yes was broken by a function with a missing bracket: on the old side, the new side and both, at the top and at the end. That made 27,900 tries in 709 commits. None became a no. 6,426 stayed a yes, because the side had no such file or only comments differ in it.
- The second script went over the yes answers too. It left lines in 76 of them, and one was the first of the three macro lines. It does not look at lines that can be a declaration, so another pass looked only for `NAME(...);` without a type. That left four lines of 0.8.0: three constructors that are declared in their class, and a macro line at the top of a new file.
- The `if` lines of build files: 109 reports have code that left its `#if`, and 53 of them show a line of a build file. 12 of these show an `if` around it that 0.7.0 did not show, most of them in CMake. In one more, 0.7.0 had shown an `if` that ended long before the line.
- A partial clone without a way to its server asked for the old files again for each include. One report took 86 seconds, now 4.

## Whole pull requests

Written on 26 December 2026, before the first pull request was measured. The seven rounds took one commit at a time. A pull request is what the action sees, and it can have many.

Which ones: merges with two parents on the main line of the 113 projects of round 7 that have more than 300 such merges. The branch has 2 to 30 commits of its own and one common ancestor with the main line. Its title, or at least half of its commit subjects, speak of a move or of a split. For a merge without a title the name of the branch counts. From the common ancestor to the last commit of the branch, it adds a C or C++ file, changes another one, adds at least 20 lines and removes between 70 % and 130 % as many. At most 25 from one project.

What was measured, with the rules of 0.6.0 and before any of them changed:

- The answer for the branch, asked like the action asks: main line and last commit of the branch, without `--direct`.
- The answer for each commit of the branch alone. When every one is a yes and the branch is a no, one of the answers is wrong or the rules do not add up, so all of these are read.
- The answer for the merge itself, main line before and after it. It has to be the one of the branch, unless somebody changed code while merging.
- A wrong yes is one where the second script finds code that came, went or changed and that no rule in [decisions.md](decisions.md) names.
- A wrong no is one where all code of the branch only changed its place, as in the rounds. 100 no answers are drawn at random and read, and all of them are grouped by kind.

Each kind that is found gets a test that shows it before the rule changes.

What came out: 542 merges of 69 projects, with 2,837 commits. Forks have some of the same merges, each counts once.

| | Yes | No | Cannot tell |
|---|---|---|---|
| Branch, 0.6.0 | 38 | 495 | 9 |
| Branch, 0.7.0 | 38 | 501 | 3 |

- In 33 branches every commit alone is a yes, and all 33 are a yes. In the other five at least one commit alone is a no, and the branch as a whole only moves code.
- Two merges have another answer than their branch. Both are in one project that takes over the work of another one and rewrites it while merging.
- The second script found no wrong yes among the 38.
- None of the 100 no answers was a false alarm. One merge was drawn twice, from a project and its fork, so 99 are different ones. Grouping all of them found nothing either.
- Six of the nine that could not be read have a file with the name `Doxyfile.c++`. It has settings of Doxygen, and is no C++. The other three have brackets that do not match.
- Of 3,000 random merges in ten of the projects, six have more than one common ancestor.

The include question in partial clones was tried on the 29 commits of round 7 where it was all the difference. With the files next to the change, 25 are a yes, each in about a second. In three the whole repository was read and no file has the line, so the no is right. In one the line is in none of the 1,000 files.

Code that left its `#if` behind was all the difference in 18 different commits of round 7 and the pull requests. 0.6.0 showed a line that decides in ten of them, a line without the file in two and nothing in six. Now all 18 show the build line or the include of the new file.

## Rules for this repository

Everything is in English. The README says only what was tried. Commits, tags and releases carry the name Revengesuzuki and nobody else's. No code under a license that does not fit GPL-3.0.
