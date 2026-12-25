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
expect(0 "0\\.1\\.0" --version)

# HEAD is behind BASE: the common ancestor counts, unless --direct
expect(2 "CANNOT TELL" changed moved)
expect(1 "^NO" --direct changed moved)
