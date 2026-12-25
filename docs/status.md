# Where the work stands

Last change to this page: 25 December 2026. The version in `CMakeLists.txt` is 0.2.0. 0.1.0 and 0.2.0 were both released on that day, in this private repository.

## Done

- Reading C and C++ into pieces: `src/lexer.cpp`, `src/pieces.cpp`
- Matching the pieces of both sides: `src/compare.cpp`, rules in [decisions.md](decisions.md)
- Finding the old lines a new function was cut from: `src/align.cpp`, `splitFunctions` in `src/compare.cpp`
- Lines that follow moved code (includes, `#define` copies, `#undef`, `using namespace`): `softLeftovers` in `src/compare.cpp`
- Questions about unchanged files: `Repository` in `src/compare.h`, answered in `src/main.cpp` with `listFiles` and `hasInclude`
- Reports that save reading: `onlyPrefixes` for a namespace in front of names, `notLookedUp` for includes that a partial clone cannot look up, both in `src/compare.cpp`, printed by `explain` in `src/main.cpp`
- GitHub Action: `action.yml`. `test.yml` runs it on a small repository with one clean and one spoiled move
- Tests: `tests/cases.cpp` for rules, `tests/reading.cpp` for the parser, `tests/spoil.cpp` for spoiled moves, `tests/command_line.cmake` for the program itself

## Next, in this order

1. A fourth count, again on other projects than before. The third one showed that new projects bring new kinds.
2. Generated headers that do not end in `.inc`, such as `x.pb.h`: accept a new path when the repository has the `x.proto` for it.
3. `#ifdef CONFIG_X` around code that goes to a file of its own, where the build file has the condition now. It is a no by the rules and common in C kernels. Say so in the report, as with prefixes.

## How to release

Run `systems` for the commit and wait until it is green. Build with `cmake -S . -B build -DBUILD_TESTING=OFF -DCMAKE_EXE_LINKER_FLAGS=-static`, strip the program, and pack it with `README.md`, `LICENSE` and `NOTICE` as `rsmovedonly-VERSION-linux-x86_64.tar.gz`. Make the tag `vVERSION` on the release page. The README names the tag in the example for the action, so change it there before the release.

## Dates

New features until 20 January 2027, only checks and fixes from 21 January, last version on 23 January, end on 25 January.

## How the field test works

Clone some big C++ projects with `git clone --bare --filter=blob:none --single-branch`, or `--filter=tree:0` for the biggest. Run `rsmovedonly -C repo --direct --all COMMIT^ COMMIT` on each picked commit.

- Yes answers: compare the changed files a second way, statement by statement with white space, comments and includes taken out, and read what is left over.
- No answers: draw 100 at random and read them. It is a false alarm when all code only changed its place. A namespace added in front of a name is a change.
- Count with the rules as they are, and change the rules only after the count.
- Write the numbers down here and in the README. Never write down which project or commit it was.

Which commits: the subject has "move only", "moveonly", "pure move" or "code motion", the body says "this commit only moves", or the subject starts with "Move" and has "NFC" in it. The second round also took subjects that start with "move" (after a prefix like `net:`) when the message says there is no functional change. Leave out the first group in projects where "move-only" is a kind of type or "code motion" an optimization.

| Round | Commits | Date limit | C or C++ | Yes | No | Unreadable | False alarms in 100 |
|---|---|---|---|---|---|---|---|
| 1 | 1,097 | since 2019 | 957 | 259 | 698 | 0 | 9 |
| 2 | 1,200 | before 2019 for projects of round 1, any date for others | 1,041 | 259, then 271, now 273 | 782, then 770, now 768 | 0 | 2 |
| 3 | 842 | before 2019 for the one project of round 1, any date for others | 784 | 177, now 190 | 597, now 588 | 10, now 4 | 8 |

The later numbers are after the rules changed. The 273 and the 190 were checked the second way, no wrong yes. The partial clones cannot answer the question about outside includes, so two more commits that needed it were no there. One of them was tried again in a full clone and is a yes.

Round 3 took at most 170 commits from one project, 250 from the biggest, so that one does not fill the sample. One commit with 609 files was still downloading when the 100 were drawn, so it was not in the draw. Two commits changed only makefiles named `Makefile.inc`. They count as C in the 784 and not in the numbers after "now".

## Rules for this repository

Everything is in English. The README says only what was tried. Commits, tags and releases carry the name Revengesuzuki and nobody else's. No code under a license that does not fit GPL-3.0.
