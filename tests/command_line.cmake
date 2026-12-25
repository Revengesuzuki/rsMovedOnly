# rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
# Copyright (C) 2026 Revengesuzuki
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Runs the built tool on a small repository made here.
find_package(Git REQUIRED)
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/a dir")

function(git)
  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${WORK}" -c user.name=test -c user.email=test@example.invalid
    -c commit.gpgsign=false -c core.autocrlf=false ${ARGN}
    RESULT_VARIABLE status OUTPUT_QUIET ERROR_VARIABLE problem)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "git ${ARGN}: ${problem}")
  endif()
endfunction()

function(expect code pattern)
  execute_process(COMMAND "${TOOL}" -C "${WORK}" ${ARGN} RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT status EQUAL ${code} OR NOT "${out}${err}" MATCHES "${pattern}")
    message(FATAL_ERROR "${ARGN}: exit ${status}, wanted ${code} and '${pattern}'\n${out}${err}")
  endif()
endfunction()

git(init -q)
file(WRITE "${WORK}/a.cpp" "int f() { return 1; }\nint g() { return 2; }\n")
file(WRITE "${WORK}/notes.txt" "one\n")
git(add -A)
git(commit -q -m first)
git(tag first)

file(WRITE "${WORK}/a.cpp" "int g() { return 2; }\n")
file(WRITE "${WORK}/a dir/ü b.cpp" "int f() { return 1; }\n")
file(WRITE "${WORK}/notes.txt" "two\n")
git(add -A)
git(commit -q -m "only moved")
git(tag moved)

file(WRITE "${WORK}/a dir/ü b.cpp" "int f() { return 3; }\n")
git(add -A)
git(commit -q -m "one digit")
git(tag changed)

file(WRITE "${WORK}/notes.txt" "three\n")
git(add -A)
git(commit -q -m "no code")

expect(0 "^YES .*1 of 2 pieces.*notes.txt" first moved)
expect(1 "^NO .*function f moved and changed" first changed)
expect(1 "return 1.*return 3" moved changed)
expect(2 "^CANNOT TELL.*No C or C.. file changed" changed)
expect(2 "is not a commit" nothing)
expect(2 "unknown option" first "--output=x")
expect(2 "usage")
expect(2 "unknown option" --what first)
string(REPLACE "." "\\." version "${VERSION}")
expect(0 "rsMovedOnly ${version}" --version)

# HEAD is behind BASE: the common ancestor counts, unless --direct
expect(2 "CANNOT TELL" changed moved)
expect(1 "^NO" --direct changed moved)

# an include of an outside library counts as known when an unchanged file has the same line
file(WRITE "${WORK}/far.cpp" "#  include <outside/known.h>\nint far_away();\n")
file(WRITE "${WORK}/one.cpp" "int p() { return 1; }\nint q() { return 2; }\n")
git(add -A)
git(commit -q -m "before the include")
git(tag before)
file(WRITE "${WORK}/one.cpp" "int q() { return 2; }\n")
file(WRITE "${WORK}/two.cpp" "#include <outside/known.h>\nint p() { return 1; }\n")
git(add -A)
git(commit -q -m "known include")
git(tag known)
expect(0 "^YES .*Look at these yourself.*outside/known.h" before known)
file(WRITE "${WORK}/two.cpp" "#include <outside/known_h>\nint p() { return 1; }\n")
git(add -A)
git(commit -q -m "unknown include")
expect(1 "^NO .*outside/known_h" before)

# Code goes to its own file, and the #if around it goes to the build file. Rules of a firmware build are not C.
file(WRITE "${WORK}/kernel.c" "int k() { return 1; }\n#ifdef CONFIG_X\nint x() { return 2; }\n#endif\n")
file(WRITE "${WORK}/rules.dsc.inc" "!if x\n")
git(add -A)
git(commit -q -m "with a condition")
git(tag condition)
file(WRITE "${WORK}/kernel.c" "int k() { return 1; }\n")
file(WRITE "${WORK}/x.c" "int x() { return 2; }\n")
file(WRITE "${WORK}/Makefile" "obj-y += kernel.o\nobj-$(CONFIG_X) += x.o\nobj-$(CONFIG_XY) += x.o\n")
file(WRITE "${WORK}/rules.dsc.inc" "!if y\n")
git(add -A)
git(commit -q -m "without it")
expect(1 "The only difference is code that went to another file and left an #if behind.*x.c is without '#ifdef CONFIG_X'.*Makefile:2: obj-.\\(CONFIG_X\\) .= x.o\n[^ ].*rules.dsc.inc" condition)

# .mm and .m are Objective-C, but .m can also be another language
file(WRITE "${WORK}/view.mm" "#import \"v.h\"\nint v() { return 1; }\n@implementation V\n- (void)a { v(); }\n@end\n")
file(WRITE "${WORK}/view.m" "#import \"v.h\"\nint w() { return 1; }\nint x2() { return 1; }\n")
file(WRITE "${WORK}/solve.m" "function y = solve(x)\n% it's a matrix\ny = x';\n")
git(add -A)
git(commit -q -m "objective-c")
git(tag objc)
file(WRITE "${WORK}/view.mm" "#import \"v.h\"\n@implementation V\n- (void)a { v(); }\n@end\n")
file(WRITE "${WORK}/view.m" "#import \"v.h\"\nint w() { return 1; }\n")
file(WRITE "${WORK}/solve.m" "function y = solve(x)\ny = x' + 1;\n")
file(WRITE "${WORK}/v.cpp" "#include \"v.h\"\nint v() { return 1; }\nint x2() { return 1; }\n")
git(add -A)
git(commit -q -m "to C++")
expect(0 "^YES .*2 of 7 pieces.*not C or C.. files .1.\n  solve.m" objc)

# extern "C" means something as long as the repository has a C++ file
file(WRITE "${WORK}/one.h" "#pragma once\nextern \"C\" {\nint one(void);\n}\n")
file(WRITE "${WORK}/two.h" "#pragma once\nint two(void);\n")
git(add -A)
git(commit -q -m "two headers")
file(WRITE "${WORK}/one.h" "#pragma once\nextern \"C\" {\n}\n")
file(WRITE "${WORK}/two.h" "#pragma once\nint two(void);\nint one(void);\n")
git(add -A)
git(commit -q -m "out of the block")
git(tag cpp)
expect(1 "^NO .*declaration one is now inside no language block" cpp~1 cpp)
git(checkout -q cpp~1)
git(rm -q -r "*.cpp" "*.mm")
git(commit -q -m "only C")
git(checkout -q cpp -- one.h two.h)
git(commit -q -m "out of the block")
expect(0 "^YES .*declaration one left extern .C." HEAD~1)

# A partial clone gives no answer to that question, and the report says so. This setting is what makes git call it one.
git(config remote.origin.promisor true)
expect(1 "^NO .*The only difference is an include that a partial clone cannot look up.*cloned with --filter" before known)
