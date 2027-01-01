// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <vector>

namespace rsmo {

struct ProcessResult {
    int status = -1;  // exit code, -1 when the program could not run
    std::string out;
};

// The full path of a program, or nothing when it is not there. Looks only in folders that PATH names with their full path.
// Windows would look in the current folder first, and that may be a repository of somebody else with a git.exe in it.
std::string findProgram(const std::string& name);

// Runs the program that findProgram finds, no shell in between. Its stderr goes to ours.
ProcessResult runProcess(const std::vector<std::string>& args, const std::string& input = {}, bool quiet = false);

// For all programs that come after it. With UTF-8, git grep can need minutes for one long line of a file that is no text.
// GIT_LITERAL_PATHSPECS and its relatives give the names of files in a question to git another meaning.
void plainSettings();

// What the user wrote behind the name of the program, in UTF-8. Windows gives main the names of folders in an old code page.
std::vector<std::string> arguments(int argc, char** argv);

}  // namespace rsmo
