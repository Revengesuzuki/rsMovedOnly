#!/usr/bin/env bash
# rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
# Copyright (C) 2026 Revengesuzuki
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Gets the current folder ready for a try of action.yml: action.sh FAKE_GIT [link]
# The folder has programs with the names of tools, and the action must not start them. With "link", cmake is a link to one.
set -eu
fake=$1
suffix=
case $fake in *.exe) suffix=.exe ;; esac

if [ "${2-}" = link ]; then
  rm "cmake$suffix"
  ln -s "$fake" "cmake$suffix"
  exit 0
fi

for name in cmake make git c++ cl; do cp "$fake" "$name$suffix"; done

git init -q small
cd small
git config user.name test
git config user.email test@example.invalid
printf 'int f() { return 1; }\nint g() { return 2; }\n' > a.cpp
git add . && git commit -q -m first && git tag first
printf 'int g() { return 2; }\n' > a.cpp
printf 'int f() { return 1; }\n' > b.cpp
git add . && git commit -q -m moved && git tag moved
printf 'int f() { return 3; }\n' > b.cpp
git add . && git commit -q -m changed && git tag changed
