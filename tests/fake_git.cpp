// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A git that must never run. It only leaves an empty file, so that tests/command_line.cmake can tell.
#include <fstream>

int main() {
    std::ofstream("fake-git-ran.txt");
    return 0;
}
