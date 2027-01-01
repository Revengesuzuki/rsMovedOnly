#!/bin/sh
# rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
# Copyright (C) 2026 Revengesuzuki
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The answer before the commit, and for two folders: --staged, --worktree, split --staged and --folders. Arguments: the tool, and a folder for the work.
tool=$1 work=$2 problems=0
rm -rf "$work"
mkdir -p "$work/a repo/sub" "$work/temporary" "$work/home" "$work/outside"
export TMPDIR="$work/temporary" HOME="$work/home" GIT_CONFIG_NOSYSTEM=1 GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.invalid \
  GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.invalid
unset GIT_CONFIG_GLOBAL XDG_CONFIG_HOME
export GIT_CEILING_DIRECTORIES="$work"  # the folder for the work can be inside of another repository
cd "$work/a repo" || exit 1

state() { find . "$work/outside" ! -name . -exec ls -ld --time-style=full-iso {} + 2>/dev/null || find . "$work/outside" -exec ls -ldT {} +; find . -type f -exec cksum {} +; }
# ask CODE PATTERN ARGUMENTS: also looks whether everything is as it was
ask() {
  code=$1 pattern=$2
  shift 2
  state > "$work/before"
  "$tool" "$@" > "$work/said" 2>&1
  status=$?
  state > "$work/after"
  if [ "$status" -ne "$code" ] || ! tr '\n' ' ' < "$work/said" | grep -q -e "$pattern"; then
    echo "$*: exit $status, wanted $code and '$pattern'"
    cat "$work/said"
    problems=$((problems + 1))
  fi
  cmp -s "$work/before" "$work/after" || { echo "$*: changed the repository"; diff "$work/before" "$work/after" | head -4; problems=$((problems + 1)); }
  [ -z "$(ls -A "$work/temporary")" ] || { echo "$*: left $(ls "$work/temporary")"; problems=$((problems + 1)); }
}

git init -q .
git config maintenance.auto false  # no git of this test works on in the background
printf 'int f() {\n    return 1;\n}\n\nint g() {\n    return 2;\n}\n' > a.cpp
ask 2 'no commit yet' --staged
git add . && git commit -q -m first && git tag first
ask 2 'No C or C++ file changed' --staged
ask 2 'No C or C++ file changed' --worktree

# Moved, and git does not know the new file
printf 'int g() {\n    return 2;\n}\n' > a.cpp
printf 'int f() {\n    return 1;\n}\n' > 'sub/new file.cpp'
ask 0 '^YES .* -> the files as they are.*1 of 2 pieces' --worktree
ask 2 'No C or C++ file changed' --staged
(cd sub && "$tool" --worktree) | grep -q '^YES ' || { echo "not from a folder inside"; problems=$((problems + 1)); }

# Staged, and changed after that
git add .
printf 'int f() {\n    return 3;\n}\n' > 'sub/new file.cpp'
ask 0 '^YES .* -> what is staged' --staged
ask 1 '^NO .*function f moved and changed' --worktree
ask 0 '^YES ' --staged first
ask 2 'two questions' --staged --worktree
ask 2 'usage' --staged first HEAD
ask 2 'is not a commit' --staged nothing

# A hook gets an index of its own from git commit -a
cp -p .git/index "$work/index"
GIT_INDEX_FILE="$work/index" git add -A
# In some shells a variable in front of a function stays
export GIT_INDEX_FILE="$work/index"
ask 1 '^NO ' --staged
unset GIT_INDEX_FILE
ask 0 '^YES ' --staged

# From the point where BASE was left
git commit -q -m moved
ask 1 '^NO .*return 1.*return 3' --worktree
ask 1 '^NO .*moved and changed' --worktree first

# Links are not followed, and ignored files do not count
git add -A && git commit -q -m changed
echo 'int secret() { return 1; }' > "$work/outside/s.cpp"
ln -s "$work/outside/s.cpp" link.cpp
echo ignored.cpp > .git/info/exclude
echo 'int ignored() { return 1; }' > ignored.cpp
ask 2 'No C or C++ file changed' --worktree
rm link.cpp

# Programs that the settings name
for setting in core.fsmonitor diff.external filter.x.clean filter.x.smudge diff.x.textconv; do git config "$setting" "touch '$work/outside/ran'"; done
echo '* filter=x diff=x' > .git/info/attributes
echo 'int more() { return 1; }' >> a.cpp
ask 1 '^NO .*function more is new' --worktree
[ ! -e "$work/outside/ran" ] || { echo "a program ran that the settings name"; problems=$((problems + 1)); }
rm .git/info/attributes
for setting in core.fsmonitor diff.external filter.x.clean filter.x.smudge diff.x.textconv; do git config --unset "$setting"; done
git checkout -q a.cpp

# Conflicts
git checkout -q -b other first && printf 'int f() {\n    return 7;\n}\n' > a.cpp && git commit -q -a -m other
git merge -q - > /dev/null 2>&1 || git merge -q "$(git rev-parse '@{-1}')" > /dev/null 2>&1
if [ -n "$(git ls-files -u)" ]; then ask 2 'files with conflicts' --staged; else echo "no conflict was made" && problems=$((problems + 1)); fi

git merge --abort

# The next commit in two patches
git checkout -q -B apart first && printf 'int g() {\n    return 5;\n}\n' > a.cpp && printf 'int f() {\n    return 1;\n}\n' > b.cpp && echo text > notes.txt && git add .
printf 'int g() {\n    return 9;\n}\n' > a.cpp
ask 1 '^NO ' --staged
ask 0 '^SPLIT .* -> what is staged .*they give what is staged' split --staged -o "$work/two patches"
ask 2 'is already there' split --staged -o "$work/two patches"
ask 2 'usage' split --staged -o "$work/other" first HEAD
ask 2 'inside of the repository' split --staged -o patches
wanted=$(git write-tree)
git reset -q && git apply --cached "$work/two patches/1-move.patch" && git commit -q -m move && ask 0 '^YES ' first
git apply --cached "$work/two patches/2-rest.patch" && git commit -q -m rest
[ "$(git rev-parse 'HEAD^{tree}')" = "$wanted" ] || { echo "the patches do not give what was staged"; problems=$((problems + 1)); }
grep -q 'return 9' a.cpp || { echo "the files are not as they were"; problems=$((problems + 1)); }

# git turns the ends of these lines around when it takes the files
git checkout -q . && git config core.autocrlf true
printf 'const char* s() {\r\n    return R"(a\r\nb)";\r\n}\r\n' > c.cpp && git add c.cpp 2> /dev/null && git commit -q -m ends
printf 'const char* s() {\r\n    return R"(a\r\nb)";\r\n}\r\n' > d.cpp && : > c.cpp
ask 0 '^YES ' --worktree
echo '*.cpp -text' > .git/info/attributes
ask 1 '^NO ' --worktree
rm .git/info/attributes && git config --unset core.autocrlf

# A clone that does not have the older commits
git clone -q --depth 1 "file://$work/a repo" "$work/shallow" && cd "$work/shallow" || exit 1
git mv b.cpp e.cpp
ask 0 '^YES ' --staged
ask 0 '^YES ' --worktree

# Two folders
mkdir -p "$work/empty" "$work/lines" "$work/old/lib" "$work/new/lib" "$work/new/.git" && cd "$work" || exit 1
printf '#include "h.h"\nint f() {\n    return 1;\n}\nint g() {\n    return 2;\n}\n' > old/a.cpp
printf '#include "h.h"\nint g() {\n    return 2;\n}\n' > new/a.cpp
printf '#include "h.h"\nint f() {\n    return 1;\n}\n' > 'new/lib/b c.cpp'
echo 'int f();' | tee old/h.h > new/h.h
echo 'int x() { return 1; }' > new/.git/x.cpp
echo one > old/README && echo two > new/README
cd old || exit 1
ask 0 '^YES  ../old -> ../new .*1 of 3 pieces.*not C or C++ files (1) *README' --folders ../old ../new
ln -s "$work/outside/s.cpp" ../new/link.cpp
ask 0 '^YES .*link.cpp' --folders ../old ../new
echo 'int h() { return 1; }' >> ../new/a.cpp
ask 1 '^NO .*function h is new' --folders . ../new
ask 2 'No C or C++ file changed' --folders ../empty ../lines
ask 2 'inside of it' --folders . ..
ask 2 'inside of it' --folders . .
ask 2 'not a folder' --folders . ../new/a.cpp
ask 2 'not a folder' --folders . nothing
ask 2 'usage' --folders .
ask 2 'usage' --folders --staged . ../new
ask 2 'not a git repository' --staged

echo "$problems problems"
[ "$problems" -eq 0 ]
