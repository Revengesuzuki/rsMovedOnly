// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "git.h"

namespace rsmo {

class CleanStop;
class Workshop;

enum class Now {
    Staged,   // what the next commit would have
    Worktree  // the files as they are
};

// What to do with the change. The commits are in shop, and shop is gone when this returns.
using UseChange = std::function<int(CleanStop& stop, const Workshop& shop, const Change& change)>;

// Compares a commit with something that is no commit yet. The repository is only read: the new side becomes a commit of a temporary
// repository.
int withSnapshot(const std::string& repo, const std::string& base, Now now, bool direct, const UseChange& use);

// Compares two folders. Both become commits of a temporary repository.
int withFolders(const std::string& before, const std::string& after, const UseChange& use);

}  // namespace rsmo
