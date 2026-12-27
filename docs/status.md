# Where the work stands

Last change to this page: 27 December 2026. The version in `CMakeLists.txt` is 0.19.0. 0.1.0 to 0.5.0 were released on 25 December, 0.6.0 to 0.16.0 on 26 December, 0.17.0 to 0.19.0 on 27 December, all in this private repository. The README has pictures since 27 December, they are in `docs/images/art`.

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
- Objects and declarations: `looksLike` in `src/compare.cpp`
- Members that only name something: `copyOf`, `namesOnlyAClass` and `framing` in `src/compare.cpp`
- `#pragma pack`: `findPacking` in `src/pieces.cpp`, `comparePacking` in `src/compare.cpp`
- `inline` and attributes of namespaces: `namespaceWords` in `src/compare.cpp`
- Other pragmas with a state: `findSettings` in `src/pieces.cpp`, `compareSettings` in `src/compare.cpp`. `followPragma` does the counting for them and for `#pragma pack`. With `addsUp` a line does not end the ones before it
- Includes that lost their `#if` in a copy: `onlyUnderIf`. `"string.h"` for `<string.h>`: `otherQuotes` and `otherHeaderBefore`. All in `src/compare.cpp`
- `class X;` in another namespace: `namesOneInItsSpace`. Static variables in functions: `staticVariables`. Questions about an old include guard: `oldGuards`, for unchanged files with `withWords` of `Repository` and `filesWithWords` in `src/git.cpp`. All in `src/compare.cpp`
- Lines that change places around code that stays: `meaningsInPlace` in `src/compare.cpp`
- All `#include` lines of a full clone in one go: `Includes::has` in `src/git.cpp`
- Macros that are a `main`: `endsProgram` in `src/compare.cpp`
- The words of a changed `#define`: `lexDirective` in `src/lexer.cpp`, `editsInside` in `src/compare.cpp`. Lists too long for the table of `differences` are cut at rows of tokens that stand once in each: `anchors` in `src/align.cpp`
- Macros that went to another header, and files that ask for them: `macrosOutOfReach` in `src/compare.cpp`, with `directives` of `Repository`, `directivesOf` in `src/git.cpp` and `IncludeGraph` in `src/reach.cpp`
- `data_seg` and its relatives, `clang section`, `clang fp` and `runtime_checks`: `stored` and the end of `findSettings` in `src/pieces.cpp`
- Headers that a build step copies to another directory: `copiedFrom`. Second includes and forwarding headers without a guard: `readOnce`. Both in `src/compare.cpp`
- Arduino sketches: `.ino` in `isSourcePath` of `src/git.cpp` and `isMainFile` of `src/pieces.cpp`
- Questions about macros that went to another file: `questionsOutOfReach` and `readWorld` in `src/compare.cpp`, with `definitions` and `templates` of `Repository`, `definitionsIn` in `src/git.cpp`, `definitionIn` and `templateOf` in `src/reach.cpp`
- `push_macro`, `pop_macro`, `#undef` and `NDEBUG` before code that moved: `macroStates` in `src/compare.cpp`
- `_Pragma` and `__pragma` outside of functions: `pragmaIn` and `statePragma` in `src/pieces.cpp`
- The same `#include "x.h"` in another directory: `includesElsewhere` in `src/compare.cpp`, with `maybeSame` of `Repository` and `textIds` in `src/git.cpp`
- `#pragma` lines about one function: `findNeighbours` in `src/pieces.cpp`
- Macros that stand for a `#pragma`: `maybePragmas` and `readPragmaMacros` in `src/pieces.cpp`, `pragmaMacros` in `src/main.cpp`, `headersWithPragmas` in `src/git.cpp`. The files are read a second time with the macros
- Strings in two parts: `joinStrings` in `src/pieces.cpp`. The same path from another directory: `samePlaceBefore`. Lines that only switch warnings: `switchesWarnings`. Both in `src/compare.cpp`
- Headers that leave a pragma open: `followPragma` in `src/pieces.cpp` writes down what is open at the end of a file, `OpenPragmas` in `src/reach.cpp` finds the headers of each `#include` and the ones that they include, and `HeaderPragmas` in `src/surroundings.cpp` reads the files again with them. It reads only headers on the way from a changed file to one that leaves something. The tests use the same class with files in memory. `otherState`, `maybeFarAway` and `throughOthers` in `src/compare.cpp` print it
- `init_seg`, `execution_character_set` and `options align`: the end of `findSettings`, with `madeAtStart`, `foreignText` and `hasLayout`, all in `src/pieces.cpp`
- Spaces in a `#define`: `separates` and `directive` in `src/lexer.cpp`
- Macro lines that are whole by their definition, also when it ends with another macro: `endOf` and `endWithCode` in `src/compare.cpp`, with `definitions` and `text` of `Repository`
- Includes that came or went in files without other changes, new headers of a library that is in use, `isPosixHeader`, headers that a build step writes, umbrella headers that go away, and paths that nobody can look up: `softLeftovers`, `libraryOf`, `writtenByBuild`, `onlyIncluded`, `otherDirectoryBefore` and `otherFileBefore` in `src/compare.cpp`, with `libraryBefore` of `Repository`
- `#if A ... #else` and `#if 0 ... #else`: `withElse` in `src/pieces.cpp`
- `X_DEPRECATED_HEADER("...")`: `onlyForwards`. `static_assert(false, ...)`: `stopsBuild`. A directory with a new name whose headers are not there: `otherDirectoryBefore`. All in `src/compare.cpp`
- `#ifdef A` inside of `#ifdef A`: `asksAgain` in `src/pieces.cpp`
- Assembler in `.inc` files: `isAssembler` in `src/git.cpp`
- Headers that are included between two pragma lines: `EnteredPragmas` in `src/reach.cpp` asks the files that include them, `HeaderPragmas` in `src/surroundings.cpp` reads the changed files again with that. `enteredFrom`, `sometimes` and `compareIncluded` in `src/compare.cpp` print it
- `#include` of a file with a new name, also several times: `findRenamed` and `renamedTo`. Two headers of which one only includes the other: `forwards`. Both in `src/compare.cpp`
- Headers that did not change and have another state now: `within` in `HeaderPragmas::apply` of `src/surroundings.cpp` finds the headers that only changed files include, `enteredBefore` and `enteredAfter` of `Repository` have what holds at their start, and `compareUnchanged` in `src/compare.cpp` prints it. Macros for pragmas in files that did not change: `learnMacros` in `src/surroundings.cpp`
- A new `#include` of a source file: `bringsCode`. Equal macro lines in files with new paths: the start of `macroNeighbours`. A header that a build step writes, in a directory with a new name: `directoryMoved`. All in `src/compare.cpp`. `import x;`: `importsModule` in `src/pieces.cpp`
- A missing header in a directory of the repository: `inOwnDirectory` in `src/compare.cpp`, with `ownDirectory` of `Repository`. `__BEGIN_DECLS` in a new header: `saysExternC` and `onlyDeclaresForC` in `src/compare.cpp`. `#pragma - Name`: `editorOnly` in `src/lexer.cpp`
- Speed: `plainLocale` in `src/process.cpp`, `onlySources` and `treeOf` in `src/git.cpp`, `PartIndex` in `src/align.cpp`
- GitHub Action: `action.yml`. `test.yml` runs it on a small repository with one clean and one spoiled move
- Tests: `tests/cases.cpp` for rules, `tests/build.cpp` for build files, `tests/reading.cpp` for the parser, `tests/spoil.cpp` for spoiled moves, `tests/command_line.cmake` for the program itself

## Next, in this order

1. `Base::State` for `State` when a method goes out of its class and the class has a base with that name. Count how many commits of older projects have it.
2. An `#include` that a macro writes, `#include PLACE(x.h)`. Three of 430 projects have commits with a new one. The tool does not look whether an unchanged file has the same line.
3. A round of pull requests with 0.19.0 in projects under 15 MB, as in round 18.
4. Read the README and the pages in `docs` once from start to end, and cut what no longer helps.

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
| 12 | 3,323 | any, only new projects | 3,310 | 1,225, now 1,236 | 2,066, now 2,062 | 32, now 25 | 1 |
| 14 | 1,627 | any, projects of round 13 | 1,598 | 566, now 573 | 1,019, now 1,012 | 13 | 2 |
| 16 | 5,934 | any, only new projects | 5,934 | 1,298, now 1,334 | 4,602, now 4,567 | 32 | 0 |
| 18 | 3,875 | any, projects drawn again | 3,875 | 933, now 935 | 2,920, now 2,918 | 22 | 0 |
| 19 | 2,168 | any, projects under 15 MB | 2,168 | 297, now 301 | 1,849, now 1,845 | 22 | 3 |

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

## Lines in other places

Round 9, on 26 December 2026, was made to find wrong yes answers. First the tests in `tests/spoil.cpp` got two new kinds. One puts a second copy of each line at the top and at the end of each file of a move. The other one changes a spot behind 23 odd characters or marks, each in eight places. A second move with registration objects, `Q_OBJECT`, `#pragma pack` and types under an `#if` was added to the old one. 112 tries got a yes with 0.8.0. Some were harmless, like a `typedef` written twice, and are skipped now. The others are fixed:

- `static Registrar r(&foo);`, also with `make()`, `a.b` and the like between the brackets, was taken for a declaration.
- A `using` or `typedef` line in a class counted as a line that only names something, and so did `class X;` in a class.
- `Q_OBJECT` counted as a frame like `QT_BEGIN_NAMESPACE`.
- A `typedef` under an `#if` could be copied without the `#if`.
- Behind a carriage return in a `//` comment some compilers see code. The tool saw a comment.

Then about 150 small changes were written by hand and tried. They showed `#pragma pack`, an `#include` that leaves its `#if` in the same file, `inline` in front of a namespace, `<a//b.h>`, which was cut at the slashes, and lines that change the meaning of code that stays. What is left of them stands under "Next".

5,276 commits of 34 projects, at most 160 from one, picked like in round 8. 4,269 of them change C or C++ files.

| | 0.8.0 | 0.9.0 |
|---|---|---|
| Yes | 360 | 354 |
| No | 3,908 | 3,914 |
| Cannot tell because of a file | 1 | 1 |

- Eight commits went from yes to no. All were read, and none is a false alarm. In seven an `#include` in the same file stands under another `#if`. In one a new class got a `Q_OBJECT`.
- Two went from no to yes. Both split a test program, and `DEFINE_TEST_MAIN` was the only difference.
- The second script left lines in 57 of the 354. All are of kinds that [decisions.md](decisions.md) names, most of them functions that lost a `static` or got `X::` in front.
- In 174 of the moves a random line was copied to a random place 6,332 times, and a random line was taken away 6,094 times. Tries that changed only comments do not count. 177 copies and 477 losses got a yes. They were includes, declarations, `class X;`, access labels without effect, `#pragma once` and copies of a `#define`, which the rules accept.

How other projects write a `main` in a macro: in 39 projects, 1,700 source files have a line with a name like `DEFINE_TEST_MAIN(x);`, `QTEST_MAIN(X)` or `TEST_HARNESS_MAIN` as their last code. The names have `MAIN` as a word of its own. Where the definition is in the same project, a script looked into it. All have a `main` in them, apart from one that writes the entry point of a firmware program. No line of another meaning stood in this place. About 60 more stand before other code, all but one of them from one test library. A new file with such a line further up stays a no, unless it is the first line.

## Examples written by hand, and the second main

Round 10, on 26 December 2026. Six kinds of wrong yes and the pragmas with a state were known from thinking about the rules, not from commits. Each got tests that failed with 0.9.0 before the rule changed: `a_copied_include_loses_its_if` to `other_pragmas_with_a_state` in `tests/cases.cpp`.

Then 0.9.0 and 0.10.0 ran on 3,142 commits of 20 projects, to see what the new rules cost. 2,396 of them were picked like in round 8, at most 160 from one project. 109 have a subject that speaks of putting tests together. 686 delete a test source file and add or change another one, at most 150 from one project. The clones could not reach their server during the count, so includes that need it are a no in both versions.

- Both versions say yes 404 times, no 2,717 times and cannot tell 21 times, each time about the same commits.
- The first form of the rule for copied includes took two yes answers away. In both, a header of the repository had stood under an `#if` in the old file, and the new file includes it without one or under another. A header of the repository that is new in a file only gets a note, so this gets one too now. Outside headers stay a no.
- No other new rule was all the difference in any of the commits.
- The second `main`: in 224 of the 2,717 no answers a `main` is among the differences. In 11 of them it is the only thing: nine have a `main` with other code in it, one has a new `main` in 11 files, and in one a `main` went away while the other one changed, because it calls the tests of both now. In none is a `main` that went away all the difference. No rule was added for it.

## Guards, options that add up, and copies of a pragma

Round 11, on 26 December 2026, in full clones. All rounds before it used partial clones, and there nobody can look for a question about an old include guard. The tests from `an_unchanged_file_asks_for_an_old_guard` to `clang_attributes_for_all_code_after_them` in `tests/cases.cpp` failed with 0.10.0.

The copied `#pragma GCC visibility push` and `pop` came first, because only a count could say whether a rule is worth it. In the history of 85 projects, 65 commits of 23 projects add or delete a file with such a line and change another C or C++ file. In none of them are the pragma lines all the difference, so there is no rule for it.

Then 0.10.0 and 0.11.0 ran on 9,423 commits of 71 projects with at most 300 changed files each: commits with such pragmas in a new or a deleted file, commits whose subject has the word guard, commits where a header got another path, and commits picked like in round 8. Three are the first commit of their repository, and one took more than 100 seconds in both versions.

| | 0.10.0 | 0.11.0 |
|---|---|---|
| Yes | 1,379 | 1,379 |
| No | 7,997 | 7,997 |
| Cannot tell because of a file | 43 | 43 |

- One commit went from yes to no. It gives a header another guard, and an unchanged header has an `#ifdef` with the old one and an `#error` in it. That check never fires again.
- One went from no to yes. A changed header has the same guard as the one that got a new name. That is no question, and there is a note now.
- In 12 commits a file that did not change, or that is not C, asks for a guard that is gone. In three of them it is a list of symbols for the linker with an `#ifdef` for each header. The other 11 were a no before.
- The first form of the rule took a file for a question that was put together from many headers and has all their guards. It made one wrong no.
- 0.10.0 did not end in one of the projects. For each new include it started `git grep` with `[[:space:]]*` at the start of the line, which also matches the ends of lines, so a file with many empty lines took minutes. The pattern has only spaces and tabs now, and `tests/command_line.cmake` has a file with 300,000 empty lines.
- All includes are read in one go now. One commit with many new includes took 16 seconds before and 0.4 now.

## Macros in other headers, segments, and 100 no answers

Round 12, on 26 December 2026, in full clones of 339 projects. GitHub search gave the list: C, C++ and Objective-C projects with 300 to 12,000 stars, 15 to 150 MB, older than 2022 and still active, drawn at random. The names of earlier rounds are not written down anywhere, so nobody can say that none of them was in one.

**A macro goes to another header.** 16,375 commits of these projects were picked like in round 8, at most 70 from one, together with all that claim to be a move. 12,479 of them change C or C++ files, at most 300 files each.

- The first form of the note came in 51 of these commits, and 8 of them had a yes. About half were a macro that moved together with its own `#ifndef X`, or a question that came to the file with the change. Both are left out now, and so are includes that can mean two files. What is left comes in 27 of the 12,479 commits, and in 6 of the 1,395 with a yes.
- Seven notes were looked up in the source. In six the file loses the macro or gets it, as the note says. In the seventh the only way to the macro is an `#include` of a path that is not in the repository, so nobody can tell. In some of the six the file does not compile any more, because its `#include` still has the old path. In one commit with a yes it does compile: a `#define` went from a source file to a header, another source file includes that header, and its code under `#ifndef` is gone. 0.11.0 had said yes without a word.
- It costs one `git grep` for all `#include` and `#if` lines, and only when a macro moved. All 12,479 commits took 2,118 seconds, and 2,612 with 0.11.0 while other work ran beside it. No commit took more than 8.

**Segments and the other two pragmas.** 9 of the 339 projects have a `data_seg` line in their newest commit, six a `const_seg`, two each a `code_seg`, a `bss_seg` and a `clang section`, three `clang fp`, and three `runtime_checks`. 827 commits of 12 of these projects that touch such lines or their files got the same answers from 0.11.0 and 0.12.0. The new rules have tests that failed with 0.11.0 and no commit that shows them.

**100 no answers.** The line of round 12 in the table: 81 commits that claim to be a move, and 3,242 picked like in round 7 from commits with one of the words of round 8, at most 40 from one project. The one false alarm was a header that a change includes twice in one file. Grouping all no answers found these other kinds, and all are fixed:

- A header with nothing left but an `#include` of the new one lost its guard. Five commits.
- `<lib/x.h>` for `src/deep/x.h`, when the build copies the headers.
- Arduino sketches were not read at all. One of the 100 had moved macros out of a sketch, and the report called all of them new. The no was right all the same, because two others were gone.

The second script was written again, because the first one was not kept. It went over all 1,233 yes answers that the round had before the last change and left lines in 82 of them. All are of kinds that [decisions.md](decisions.md) names. No wrong yes.

0.11.0 and 0.12.0 on the 12,479 commits:

| | 0.11.0 | 0.12.0 |
|---|---|---|
| Yes | 1,388 | 1,395 |
| No | 11,007 | 11,013 |
| Cannot tell because of a file, or nothing to read | 84 | 71 |

- Seven went from no to yes: five headers without a guard that only include others, and two with copied headers.
- Four went from yes to no, and 13 got an answer for the first time, four of them a yes. All 17 have changes in Arduino sketches.

## Questions, headers and macros around code that moves

Round 13, on 26 December 2026, in full clones of 311 projects, drawn like in round 12 with another random number. 13,807 commits, picked like in round 8, at most 70 from one project, together with all whose subject claims to be a move. 10,627 commits of 302 projects change C or C++ files, at most 300 files each. No 100 answers were drawn. The round was made to count the new notes. Each one about a question was looked up in the source.

**A question goes to another file.** The note comes in 13 of the 10,627 commits, one of them with a yes.

- In 11 the source says what the note says. In one of these, two files with `#if !defined(...)` around assembler code do not include the header any more that switches it off. In the one with a yes, headers went to another directory with an `#include "../../..."` that names nothing there.
- In one commit the name probably comes from a header of another project, and not from the `config.h` that the note names. In one the change adds a `config.h` that a build step had written before, and the build may write it over.
- The first form was wrong in five more. A `config.h.in` that went to another directory counted as gone on the old side. A name with `config` in it was taken for a header of a configure script. `git grep` left out two headers, because `.gitattributes` calls them binary. Now it reads them as text, also for the other questions that need all files.

**The header next to the file.** Not on the list before this round. It came up while looking at the notes above: `#include "util.h"` that goes from `a/` to `b/` got a yes without a word, although both directories have a `util.h`. The tests from `an_include_names_the_file_next_to_it` failed with 0.12.0. The note or the difference comes in 14 commits, all of them a no before. In most of them each directory has its own `include.h` or `StdAfx.h`. The first form did not know that a header can be a link.

**`push_macro` and `#undef`.** 39 of the projects have a `push_macro` in their newest commit. 107 commits touch such lines. In none of them are these lines all the difference, so a copy of them in a new file stays a no. The new note comes in 5 of the 10,627 commits. The old one, "`#pragma pack` or `#undef` lines differ", came in 386, 100 of them with a yes, and it named any piece that moved. It is gone. What it stood for is checked piece by piece now: `#pragma pack` for each class and each function with a class in it, and `#undef` for each word.

**`_Pragma` and `__pragma`.** 130 of the projects have one somewhere, most of them inside a macro or for warnings. Outside of functions and macros it is `pack`, `GCC push_options` and `clang attribute`. Three projects have `#pragma optimize=low`, which holds for one function.

0.12.0 and 0.13.0 give the same answer for each of the 13,807 commits: 1,245 yes, 9,324 no, and 58 that cannot be told because of a file. 57 have more than 300 files, and the others change no C or C++. The notes under a yes went from 1,047 to 776. All commits took 2,278 seconds of computing instead of 1,642, because a question that moved needs two `git grep` over all files. The slowest took 14.

## Pragmas about one function, macros for pragmas, and 100 no answers

Round 14, on 26 December 2026, with the clones and the 13,807 commits of round 13.

**Lines about one function.** A program that uses the reader of the tool listed all `#pragma` lines outside of functions in the newest commits of 330 clones. 27 projects have one that says something about a single function or that switches managed code or `omp declare target`, like `weak`, `managed`, `alloc_text`, `acc routine`, `INTERRUPT` and `omp declare simd`. 200 commits of these projects touch such lines, and 20 of them have a function that left its line or got one. All 20 were a no before. In the 13,807 commits there is none.

**Macros for pragmas.** 35 projects have a macro with a followed pragma in it. In 10 of them it only wraps one class, like `PACK(struct ...)`, and stays with its code. Most others have pairs like `PACK_BEGIN` and `PACK_END`. 120 commits touch these names. 17 of them have a function or a class with another state now, and 0.13.0 saw that in 2. All were a no before. The first form took the yes away from seven commits, where a new file gets a copy of such a pair around its code. That is accepted now. One commit went from no to yes for the same reason.

**100 no answers.** Of the 13,807 commits, 1,627 of 254 projects claim to be a move or were picked like in round 7, at most 40 of these from one project. That is the line of round 14 in the table. Two of the 100 were a false alarm:

- A long string stands in two parts in its new place, `"application/" "x"`.
- `"../src/config.h"` became `"../../src/config.h"` in a file that went one directory down. A build step writes the header, so it is not in the repository.

Grouping all no answers found four more kinds, and they are fixed too: `ui_x.h` and `x.moc`, which Qt writes, `#pragma GCC diagnostic pop` at the end of a new file, `BEGIN_C_DECLS` in front of a class, and an `#undef X` in front of a copied `#define X`.

0.13.0 and 0.14.0 on the 13,807 commits: eight went from no to yes, and all eight were read. None went from yes to no. All commits took 2,432 seconds of computing instead of 2,278.

## Whole pull requests again, and what headers leave open

Round 15, on 26 December 2026. The rules for the choice are those of the [first count](#whole-pull-requests), written down before it. The projects are new, because nobody kept the names of round 7: GitHub search gave 2,325 projects in C, C++ and Objective-C with 300 to 12,000 stars, 15 to 150 MB, older than 2022 and active in 2026. 479 of them have more than 300 merges with two parents on their main line, and 226 have a pull request that fits. At most 25 from one project, 790 in all, with 4,670 commits. Forks have some of the same merges, each counts once.

| | Yes | No | Cannot tell |
|---|---|---|---|
| Branch, 0.14.0 | 66 | 720 | 4 |
| Branch, 0.15.0 | 76 | 712 | 2 |

- With 0.14.0, in 29 branches every commit alone is a yes, and all 29 are a yes. With 0.15.0 it is 32 of 32. In the others with a yes at least one commit alone is a no, or has no C or C++ in it.
- Three merges have another answer than their branch with 0.14.0. Two of them change no C or C++ file, so the merge left the work of the branch out. In the third one somebody solved a conflict and changed code.
- None of the 100 no answers that were drawn is a false alarm.
- Grouping all no answers by kind found ten where the code only changed its place. In six, all in one project, an old header got a line `X_DEPRECATED_HEADER("use the new one")`. In one a new header has a copy of `static_assert(false, "do not include this")`. In one a macro line without a semicolon stands before another function, and its macro is a whole function. In two the headers have another directory now. One of them changes 364 files, and `<asm/arch/x.h>` is `<mach/x.h>` for ten headers that the repository does not have. In the other one a build step writes the header.
- The commits of these branches showed three more: other spaces in a `#define`, in 23 reports, `#ifdef A` inside of `#ifdef A`, and an old mistake. `#ifdef A` with only an `#error` in its `#else` was not seen in a file with an `#include` above it.
- Two of the four that nobody can tell have assembler in `.inc` files. Of the other two, one has a bracket missing, and one has code behind an `#if` that only a documentation tool reads.
- The second script went over the 76 yes answers and left lines in 38 of them. All are of kinds that [decisions.md](decisions.md) names.
- In 34 of the 76 one word or number of the new code got a letter or a digit more, 476 times. Four got a yes again. Two of the words stand under `#if 0`. The other two are the directory in `#include <dir/x.h>`, where the repository has one `x.h` only, so the tool takes it for a header that a build step copies.

**Open pragmas.** The newest commit of 607 of the projects, taken at random. 117 headers in 51 of them have a `#pragma` with a state at their end that was not there at the start, or the other way round. In 34 projects a class or a function in another file gets such a state. Most are pairs like `pack_begin.h` and `pack_end.h`. Some are not meant that way: in one project a header says `#pragma GCC optimize ("Ofast")`, and 150 functions of the file that includes it get it too.

743 commits of these 34 projects change one of those files and another C or C++ file, at most 80 from one project. 0.14.0 and 0.15.0 give the same answers. The report names such a header in 20 of them, all a no before. In two it says that the other file may get the header through another one, and that is why the note exists. The first form called these a difference. It also did not see an `#include` that stands between a class and its semicolon.

**The other three pragmas.** In the 607 projects, nine have an `init_seg`, seven an `options align`, and five an `execution_character_set`. None has a `bitfield_order` or a `scalar_storage_order`, one has a `ms_struct` and one a `vtordisp`, so these are not followed.

## Headers of headers, and includes that are all the difference

Round 16, on 26 December 2026, in full clones of 430 projects. GitHub search gave 2,137 projects as in round 15, 15 to 110 MB, and 430 of those up to 90 MB were drawn at random. The tests from `a_header_gets_an_open_pragma_from_another_header` to `includes_of_files_without_other_changes` in `tests/cases.cpp` failed with 0.15.0.

**Open pragmas through other headers.** The newest commit of each project. 216 headers in 63 projects leave a pragma open or end one that they did not begin. In 35 projects another file gets that through a header that it includes, and in 18 a class or a function there has another state then. Most of these lines stand under an `#if` for one compiler. One header of a widely used library says `#pragma runtime_checks("c", off)` for Visual C++, and in two projects more than 20,000 functions, classes and variables get it. That is why a line under an `#if` in a header that the file does not name itself is a note, once for each header. The first form printed it for each class.

- The survey found two old mistakes. `vstpshpack4.h` was taken for the `pshpack4.h` of Windows, so 44 classes and functions of a project with a file of this name had a wrong state. And a header that ends `pack(1)` with `pack(pop)` for AIX and `pack()` for others never ended it.
- The note comes in 12 of the 5,934 commits below and in 4 of 1,353 more, which were picked from the 35 projects because they add a file and change another one. All have a no for other reasons. One of the 1,353 went from no to yes, because of an `#include`.
- It costs one `git grep` for headers with such lines. The `#include` lines are read only when a header leaves something. 0.15.0 asked git for each side. All 5,934 commits took 5,208 seconds of computing with 0.15.0 and 4,178 with 0.16.0, with other work beside both.

**Macros that end with a macro.** In 18 of the commits a macro line that stands before other code now is a note and was a difference before.

**Includes.** Round 15 left 73 commits with nothing but a new `#include` in their list of differences, and 62 with one that is gone. Nobody kept their names, so this was read in the new projects. Two sets of commits: 5,934 that add a C or C++ file, change another one, add at least 20 lines and remove between 70 % and 130 % as many, at most 25 from one project, whatever their subject says. And 6,888 picked like in round 8, at most 30 from one project. With 0.15.0, 57 of the first set and 47 of the second have only includes among their differences. What they were:

- The new line stands in a file without other changes. It got the header through another one before. Most of them.
- The line is gone from a file without other changes, because somebody cleaned up on the way.
- An outside header that no file had, from a library that the project uses all the time.
- A name that the tool did not understand: `./x.h`, `..\x.h`, `SubPic/x.h` for `subpic/x.h`, `x.h` when the repository has `x.h.in`.
- Another path of a header that is not in the repository.
- A second `#include <utility>`.

These are accepted now, all but the last with a note. What stays a no: the first header of a library, a header that is another file of the repository with the same name, another `#if` around the line, and commits where no code goes to another file and only includes change.

- 36 of the 5,934 commits went from no to yes, none the other way. All were read with the second script. It left declarations, `using namespace` lines, a namespace around a new declaration, `extern "C"` around nothing and the end of a `#pragma region`. In the 36, one word or number of the new code got a letter or a digit more, 419 times. None got a yes.
- 100 no answers of 0.16.0 were drawn. None is a false alarm. One has nothing but the first `#include` of a test library that the project did not use before.
- A second script looked for no answers where the statements of both sides are the same, 249 of them. That found `.tcc` files, which nobody had read, and `#if A ... #else` for `#if !A`. One of the 100 had code behind `#if 0 ... #else`. Most others stand under another `#if` or have another order of statements in a function.

## Headers between two lines, and includes with a new name

Round 17, on 27 December 2026, in full clones of 430 projects. GitHub search gave 1,913 projects as in round 15, 15 to 90 MB, and 430 were drawn at random. The tests from `a_header_between_two_pragma_lines` to `words_behind_an_include` in `tests/cases.cpp` each have checks that failed with 0.16.0.

**Headers between two pragma lines.** The newest commit of each project. 182 projects have a followed pragma. In 38 a file has an `#include` of a header of the repository with such a line in force. In 12 of these all files that include some header do the same, and the header has a class or a function that the pragma is about. In the other 26 the files do not agree, or the header has nothing of that kind.

- Two of the 12 have the same library in them, whose headers all stand under a `#pragma optimize` for an old version of Visual C++ that nobody ends. One program turns its hidden symbols on around 19 headers. One packs two headers of another vendor.
- 584 commits of the 38 projects that touch these files got the same answers from 0.16.0 and 0.17.0. The reports of 23 of them say something else now. In one, four classes of a header went to a new one that it includes at the same place, and 0.16.0 had called them no longer packed.
- In the 4,524 commits below a function left such a header once. A source file had `#pragma GCC optimize ("O2")` in front of the `#include`, and the header went to a program without that line. The answer was a no for other reasons.
- The first form also looked at each `#include` that went to another file, and at headers of the language. That gave up to 19 notes for one commit, and nearly all of them said nothing. Now only an `#include` that stays in its file counts, and only when the header has code that the pragma is about.
- It costs one `git grep` for the `#include` lines when a header lost or got code and the repository has a followed pragma. The first form looked at who includes each changed header and took up to 11 seconds in a library with 1,500 headers, 0.16.0 took two. Now it asks only for headers that share a name of a piece with another file on the other side.

**All commits.** 4,524 commits of 407 projects, picked like the first set of round 16 but at most 14 from one project.

| | 0.16.0 | 0.17.0 |
|---|---|---|
| Yes | 1,211 | 1,218 |
| No | 3,283 | 3,276 |
| Cannot tell because of a file | 30 | 30 |

- Seven went from no to yes, none the other way. All were read with the second script. It left include guards, a `static` that went away, and a `class X;`.
- 263 reports say `'#include "a.h"' is now '#include "b.h"'` where 0.16.0 had an added and a removed line. In none of the commits was a second `#include` of the same renamed file all the difference.
- Both versions together took 10,347 seconds of computing, 4,814 and 5,533.
- No 100 answers were drawn this time. Two other lists were read. One has the 278 reports with nothing but includes or with at most two differences. The other has the 118 no answers where the second script finds the same statements on both sides. The seven false alarms in them are fixed: a header with a new name that the build copies to `lib/` (two), a new `#include` of such a header, a header that a build step writes, `"x_moc.cpp"`, words behind the name in an `#include`, and a check with an `#error` in front of an include guard. What is left stands under another `#if` or `extern "C"`, or has another number, string or macro.
- One header has `#ifndef NAME_H` without the `#define`. The tool could take it for a guard, but then nobody would see a guard that lost its `#define`, so it stays a condition.

## Pull requests of this month, headers that did not change, and time

Round 18, on 27 December 2026, in full clones. GitHub search gave 1,914 projects as in round 15, 15 to 90 MB, and 430 were drawn at random. The tests from `a_header_that_did_not_change_leaves_the_lines` to `macros_around_an_include_in_a_file_that_did_not_change` in `tests/cases.cpp` each have checks that failed with 0.17.0, apart from the one about long conditions.

**Headers that did not change.** The newest commit of 426 of them, the other four gave no result in five minutes. In 21 all files that include some header have the same state in front of the line, and in 10 the header has a class or a function that the pragma is about. In 8 another header hands the state on, in 6 of these to code that the pragma is about. So 6 of 426 projects have an `#include` like the one that this version looks at.

- With macros like `PACK_BEGIN` it is one more project. 20 of the 426 have such a macro for a followed pragma. That one has `float_control` around 54 headers by a macro.
- 590 commits of 20 of these projects touch such headers or files that include them. No answer changed, and no report names a header that did not change, not in the 3,875 commits and the 465 pull requests below either. So the rule has tests and no commit that shows it. The first forms said something twice, and both were wrong: about headers that have such lines themselves, or where only the `#if` lines around the state were others.
- The tests had passed with a form that never said anything in a real repository. The list of files with a pragma in the tests had headers with `#pragma once` in it, and `git grep` does not list them. The tests leave them out now, and `tests/command_line.cmake` has the case with real commits.

**Pull requests.** Chosen like in round 15, from 1,249 projects that changed in December. 296 of them have more than 300 merges with two parents, 283 have a branch whose words fit, and 139 have one whose files fit. 465 in all, with 2,539 commits. They may overlap with those of round 15, because nobody kept the names.

| | Yes | No | Cannot tell |
|---|---|---|---|
| Branch, 0.17.0 | 87 | 378 | 0 |
| Branch, 0.18.0 | 89 | 376 | 0 |

- In 24 branches every commit alone is a yes, and all 24 are a yes.
- Three merges have another answer than their branch. In two of them somebody changed code while merging. The third one left the work of the branch out.
- One of the 100 no answers that were drawn is a false alarm. Two files with the same macro line both had a new path, and the tool took one line for the other.
- The second script found 16 no answers with the same statements on both sides. Two more are false alarms: an `import x;` copied to ten new headers, and `"../src/x.h"` that became `"../lib/x.h"`, a header that configure writes. In another one the new `#include` lines name headers that nobody added. The others have another macro, `#if` or copy.
- One yes became a no. A test that included `x.h` includes `x.c` now.
- The second script left lines in 5 of the 87. All are of kinds that [decisions.md](decisions.md) names, and one is a `Makefile.inc`.
- In 85 of the 89 one word or number of the new code got a letter or a digit more, 510 times. 14 got a yes again. In 11 the word is in the name of a header that is not in the repository then, one stands under `#if 0`, one in an `#if` around nothing but an `#include`, and one in an `#ifndef` around nothing.

**100 no answers.** 3,875 commits of 402 of the 430 projects, picked like the first set of round 16 but at most 12 from one project. None of the 100 is a false alarm. In one, three `#include` lines of a header got an `#if` around them. In another one `#ifndef X` came around a `#define X`. Both are a no by the rules. The second script went over all of them, and that found an `#include` with a backslash and a slash in a row. 0.18.0 says yes to it, and to one more with two equal macro lines. No yes became a no.

**Time.** The 465 pull requests took 388 seconds of computing with 0.17.0 and 233 with 0.18.0, one after the other on the same machine. Half of them take less than 0.34 seconds, 0.57 before.

- One commit did not end within five minutes. The repository has a PDF file, and `git grep` with UTF-8 needs very long for lines with many spaces. In the C locale the same search takes 0.1 seconds, so the tool starts git with that one. It also asks only about source files now.
- 0.17.0 asked git up to three times for the same list of files or `#include` lines.
- One file with 18,853 lines like `{"a", "b"},` took 17 seconds to read, because each bracket looked at all tokens before it. A change with thousands of new functions looked at each pair of a new and a changed one. Now one table says which pairs can fit. The slowest commit took 33 seconds and takes 17 now, the one with the list 38 and 4.

## Small projects, missing headers and modules

Round 19, on 27 December 2026, in full clones. GitHub search gave 3,184 projects with 6 to 14.9 MB and more than 30 stars that changed since March, and 430 were drawn at random. Rounds 15 to 18 began at 15 MB, so none of these was in them. Some may have been in rounds 1 to 14, because nobody kept the names. The tests `a_missing_header_of_the_repository` and `a_new_header_with_a_macro_for_extern_c`, and new checks in `words_behind_an_include`, `headers_that_qt_writes` and the one with `#pragma mark`, failed with 0.18.0.

**Counted first.** 16,152 commits, at most 134 from one project, that add a C or C++ file and change another one, whatever their subject says.

- A file gets an `#include` that another file of the change has under another state of a pragma: 50 commits. In 11 of them the header has a class or a function that the pragma is about. A rule for code that goes from one of these files to the other was written, with tests and a real repository. It said nothing in the 50, not even when functions that changed on the way counted. It is not in 0.19.0, and [decisions.md](decisions.md) says what the answer is instead.
- A new `#include "lib/new.h"` that is not in the repository, although a directory `lib/` is: 1,455 different lines in 150 projects. 471 are in another old file of the change too, 242 in an unchanged one. Of the other 742, 134 are written by a build step (12 have an `x.h.in`, 20 a `.proto` or the like, 102 are named in a build file). 90 name a file of the repository that came later, was there before or went away in the same commit. The other 518 were not all read. In samples most name outside headers like `linux/if.h`, and some are mistakes.
- The directory alone says little, because `linux/` and `sys/` are directories of many projects. It says more when old files include other headers of the same directory and all of these are there. That is so for 83 lines in 35 projects. 29 of them came later or went away. The other 54 were read: 26 are copies for a framework in one project, about eight are written by a build step or belong to a library in the repository, and the rest are missing headers and names with other letters.
- 253 commits have a line of the 518 or the 90. The tool says yes to four of them now. One yes became a no, a header whose name has two letters the wrong way round. 34 more reports name the reason now.
- Two of the 430 projects have files of modules, `.cppm` or `.ixx`, and six commits in their history touch one. Nobody has `import <x>;`, and one line says `export import x;`. A module that is split gets a no, because `export module` and `import :part;` count as new code. That stays so.

**The round.** 2,168 of these commits, from 304 projects, picked like the first set of round 16 but at most 14 from one project.

- Four went from no to yes, none the other way. One has `__BEGIN_DECLS` in new headers, one `#pragma - Name`, one an `#include` with two quote marks at its end, and one an `x_ispc.h`.
- Three of the 100 no answers that were drawn are false alarms. The one with `__BEGIN_DECLS` is fixed. Two are not, because no other commit of the round is like them. In one a method went out of its class, and its return type `State` had to become `Base::State`, with the name of the base class. In the other `#include PLACE(x.h)` is `PLACE(y.h)` now, because all files `x.h` have a new name.
- The second script went over the 301 yes answers and left lines in 50. The first lines of each were read, and none is a wrong yes. They are new declarations, `static` that went away, members that are written outside of their class now, and two makefiles named `Makefile.inc` or the like.
- It also found the same statements on both sides of 59 no answers. The `#include` lines with two quote marks and with `_ispc.h` come from there. Most others stand under another `#if`.
- One word or number of the new code got a letter or a digit more, 560 times. Ten got a yes again, all in the name of a header in an `#include`, which is not in the repository then.
- The round takes 771 seconds of computing with 0.19.0 and 756 with 0.18.0, two commits at a time.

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
