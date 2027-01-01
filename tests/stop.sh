#!/bin/sh
# rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
# Copyright (C) 2026 Revengesuzuki
# SPDX-License-Identifier: GPL-3.0-or-later
#
# rsmovedonly split is stopped at many moments, and runs out of space. Nothing may stay behind: no temporary folder, no process, and
# never one patch without the other. Arguments: the tool, and a folder for the work.
tool=$1 work=$2 problems=0
rm -rf "$work"
mkdir -p "$work/repo" "$work/temporary" "$work/home" "$work/out"
export TMPDIR="$work/temporary" HOME="$work/home" GIT_CONFIG_NOSYSTEM=1 GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.invalid \
  GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.invalid
unset GIT_CONFIG_GLOBAL XDG_CONFIG_HOME
problem() {
  echo "$1"
  problems=$((problems + 1))
}

cd "$work/repo" || exit 1
git init -q .
git config maintenance.auto false  # no git of this test works on in the background
awk 'BEGIN { for (i = 0; i < 6000; ++i) printf "int f%d(int a) {\n    return a + %d;\n}\n\n", i, i }' > a.cpp
git add . && git commit -q -m first
awk 'BEGIN { for (i = 0; i < 6000; i += 2) printf "int f%d(int a) {\n    return a + %d;\n}\n\n", i, i }' > a.cpp
awk 'BEGIN { for (i = 1; i < 6000; i += 2) printf "int f%d(int a) {\n    return a + %d;\n}\n\n", i, i % 7 ? i : i + 1 }' > b.cpp
git add . && git commit -q -m mixed

clean() {
  [ -z "$(ls -A "$work/temporary")" ] || problem "$1: $(ls "$work/temporary") stays behind"
  if [ -e "$work/out/1-move.patch" ] && [ ! -e "$work/out/2-rest.patch" ]; then problem "$1: only the first patch is there"; fi
  if [ ! -e "$work/out/1-move.patch" ] && [ -e "$work/out/2-rest.patch" ]; then problem "$1: only the second patch is there"; fi
  if ps -A -o args= 2>/dev/null | grep -F "$work/temporary" | grep -v grep > "$work/processes"; then problem "$1: still running: $(cat "$work/processes")"; fi
  rm -rf "$work/temporary" "$work/home" "$work/out"
  mkdir "$work/temporary" "$work/home" "$work/out"
}

# How long a whole run takes, in hundredths of a second
"$tool" split -o "$work/out" HEAD~1 > /dev/null || problem "a run that nobody stops fails"
[ -s "$work/out/2-rest.patch" ] || problem "a run that nobody stops writes no patches"
clean "a whole run"

stopped=0
for name in TERM INT HUP QUIT; do
  for wait in 0.01 0.03 0.05 0.08 0.12 0.17 0.23 0.3 0.4 0.5; do
    # A shell starts background programs with INT and QUIT ignored, so env gives them back where it can.
    if env --default-signal=INT,QUIT true 2>/dev/null; then
      env --default-signal=INT,QUIT "$tool" split -o "$work/out" HEAD~1 > /dev/null 2>&1 &
    else
      "$tool" split -o "$work/out" HEAD~1 > /dev/null 2>&1 &
    fi
    child=$!
    sleep "$wait"
    kill -s "$name" "$child" 2>/dev/null
    wait "$child" 2>/dev/null
    status=$?
    [ "$status" -gt 128 ] && stopped=$((stopped + 1))
    if [ "$status" -gt 128 ] && [ -e "$work/out/2-rest.patch" ]; then problem "$name after $wait: stopped, and there are patches"; fi
    clean "$name after $wait"
  done
done
[ "$stopped" -ge 8 ] || problem "only $stopped of the runs were stopped"

# No file may grow over this many blocks. That is how a full disk looks to the program.
# A block has 512 or 1024 bytes, that depends on the shell.
for blocks in 0 1 8 64 200 400 800 2000; do
  (
    ulimit -f "$blocks"
    "$tool" split -o "$work/out" HEAD~1 > /dev/null 2>&1
  )
  status=$?
  if [ "$status" -ne 0 ] && [ -e "$work/out/1-move.patch" ]; then problem "$blocks blocks: an error, and there are patches"; fi
  if [ "$status" -eq 0 ]; then
    # The first patch is for the commit before, and both together give HEAD.
    (
      export GIT_INDEX_FILE="$work/home/index"
      git read-tree HEAD~1 && git apply --cached "$work/out/1-move.patch" && git apply --cached "$work/out/2-rest.patch" && git diff --cached --quiet HEAD
    ) 2>/dev/null || problem "$blocks blocks: a broken patch"
  fi
  clean "$blocks blocks"
done

# The report has no place to go
if [ -e /dev/full ]; then
  "$tool" split -o "$work/out" HEAD~1 > /dev/full 2> /dev/null
  status=$?
  [ "$status" -eq 2 ] || problem "a report that cannot be written gives $status"
  [ ! -e "$work/out/1-move.patch" ] || problem "an error with a report that cannot be written, and there are patches"
  clean "no report"
fi

[ -z "$(git status --porcelain)" ] || problem "the repository is another one"
echo "$stopped runs stopped, $problems problems"
[ "$problems" -eq 0 ]
