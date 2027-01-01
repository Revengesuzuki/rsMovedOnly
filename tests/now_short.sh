#!/bin/sh
# rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
# Copyright (C) 2026 Revengesuzuki
# SPDX-License-Identifier: GPL-3.0-or-later
#
# --staged, --worktree, split --staged and --folders, each once. tests/now.sh asks much more, but it does not run on Windows. Arguments: the tool,
# and a new folder for the work.
tool=$1 work=$2 problems=0
mkdir -p "$work/a repo/sub" "$work/temporary" && work=$(cd "$work" && pwd) || exit 1
export TMPDIR="$work/temporary" TMP="$work/temporary" TEMP="$work/temporary"
cd "$work/a repo" || exit 1
git init -q . && git config user.name test && git config user.email test@example.invalid
git config maintenance.auto false && git config core.autocrlf false

state() { find . -type f -exec cksum {} + | sort; }
# ask CODE PATTERN ARGUMENTS: also looks whether everything is as it was
ask() {
  code=$1 pattern=$2
  shift 2
  state > "$work/before"
  "$tool" "$@" > "$work/said" 2>&1
  status=$?
  state > "$work/after"
  echo "$* -> $status, $(head -n 1 "$work/said")"
  if [ "$status" -ne "$code" ] || ! grep -q -e "$pattern" "$work/said"; then
    echo "  wanted $code and '$pattern'"
    cat "$work/said"
    problems=$((problems + 1))
  fi
  cmp -s "$work/before" "$work/after" || { echo "  changed the repository"; diff "$work/before" "$work/after" | head -n 4; problems=$((problems + 1)); }
  [ -z "$(ls -A "$work/temporary")" ] || { echo "  left $(ls -A "$work/temporary")"; problems=$((problems + 1)); }
}

printf 'int f() {\n    return 1;\n}\n\nint g() {\n    return 2;\n}\n' > a.cpp
git add . && git commit -q -m first
ask 2 'No C or C++ file changed' --staged
ask 2 'No C or C++ file changed' --worktree

# Moved, and git does not know the new file
printf 'int g() {\n    return 2;\n}\n' > a.cpp
printf 'int f() {\n    return 1;\n}\n' > 'sub/new file.cpp'
ask 0 '^YES ' --worktree
ask 2 'No C or C++ file changed' --staged

# Staged, and changed after that
git add .
printf 'int f() {\n    return 3;\n}\n' > 'sub/new file.cpp'
ask 0 '^YES ' --staged
ask 1 'function f moved and changed' --worktree

# The next commit in two patches
printf 'int g() {\n    return 5;\n}\n' > a.cpp && git add a.cpp
mkdir "$work/patches"
ask 0 '^SPLIT ' split --staged -o "$work/patches"
ask 2 'is already there' split --staged -o "$work/patches"
wanted=$(git write-tree)
git reset -q && git apply --cached "$work/patches/1-move.patch" && git apply --cached "$work/patches/2-rest.patch"
[ "$(git write-tree)" = "$wanted" ] || { echo "the patches do not give what was staged"; problems=$((problems + 1)); }

# Two folders
mkdir -p "$work/old" "$work/new/lib"
printf 'int f() {\n    return 1;\n}\nint g() {\n    return 2;\n}\n' > "$work/old/a.cpp"
printf 'int g() {\n    return 2;\n}\n' > "$work/new/a.cpp"
printf 'int f() {\n    return 1;\n}\n' > "$work/new/lib/b c.cpp"
ask 0 '^YES ' --folders "$work/old" "$work/new"
echo 'int h() { return 1; }' >> "$work/new/a.cpp"
ask 1 'function h is new' --folders ../old ../new

echo "$problems problems"
[ "$problems" -eq 0 ]
