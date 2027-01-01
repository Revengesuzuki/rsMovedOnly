// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace rsmo {

// rsmovedonly objects. Only reads the two folders, starts no program and writes nothing. Returns the exit code.
// plain: makes names from object files fit for a terminal.
int objectsCommand(const std::vector<std::string>& args, const std::function<std::string(const std::string& text)>& plain);

}  // namespace rsmo
