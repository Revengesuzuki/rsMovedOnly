// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace rsmo {

bool isStandardHeader(std::string_view name);

// A header that every Unix has, like <sys/stat.h>.
bool isPosixHeader(std::string_view name);  // C++ and C standard library, up to C++26

}  // namespace rsmo
