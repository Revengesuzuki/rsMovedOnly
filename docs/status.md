# Where the work stands

Last change to this page: 25 December 2026. The version in `CMakeLists.txt` is 0.1.0 and nothing is released yet.

## Done

- Reading C and C++ into pieces: `src/lexer.cpp`, `src/pieces.cpp`
- Matching the pieces of both sides: `src/compare.cpp`, rules in [decisions.md](decisions.md)
- Finding the old lines a new function was cut from: `src/align.cpp`, `splitFunctions` in `src/compare.cpp`
- Accepting `f` to `N::f` when the file opens `N`: `findHomes` in `src/compare.cpp`
- Tests: `tests/cases.cpp` for rules, `tests/reading.cpp` for the parser, `tests/spoil.cpp` for spoiled moves, `tests/command_line.cmake` for the program itself

## Next, in this order

1. Count false alarms again on 100 no answers that were not part of the first sample, then put the number in the README. The six fixes came from the first sample, so its number is too kind now.
2. Look at the three false alarms that are left: an include of an outside library (accept it when the same line already stands somewhere in BASE), an `#undef` that left with its `#define`, and an include path that changed inside a function body.
3. GitHub Action: `action.yml` that builds the tool on the runner and passes the exit code on. It needs `fetch-depth: 0`, or it cannot find the common ancestor. Try it once in this repository.
4. Release 0.1.0 with a Linux build, after `systems` was green for that commit.

## Dates

New features until 20 January 2027, only checks and fixes from 21 January, last version on 23 January, end on 25 January.

## How the field test works

Clone some big C++ projects with `git clone --bare --filter=blob:none --single-branch`. Take the commits since 2019 that say the code only moved: the subject has "move only", "moveonly", "pure move" or "code motion", the body says "this commit only moves", or the subject starts with "Move" and has "NFC" in it. Run `rsmovedonly -C repo --direct --all COMMIT^ COMMIT` on each one.

- Yes answers: compare the changed files a second way, line by line with white space, comments and includes taken out, and read what is left over.
- No answers: draw 100 at random and read them. It is a false alarm when all code only changed its place.
- Write the numbers down here and in the README. Never write down which project or commit it was.

First round, 1,097 commits, 957 with C or C++: 259 yes, 698 no, no unreadable file. 9 of 100 no answers were false alarms, 6 of them are fixed.

## Rules for this repository

Everything is in English. The README says only what was tried. Commits, tags and releases carry the name Revengesuzuki and nobody else's. No code under a license that does not fit GPL-3.0.
