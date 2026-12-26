// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <map>
#include <string>

#include "compare.h"

using Files = std::map<std::string, std::string>;

// onlyC: the repository has no C++ file besides these.
rsmo::Report check(const Files& before, const Files& after, bool onlyC = false, const Files& unchanged = {});

void expect(bool ok, const char* what, const char* file, int line);
#define EXPECT(what) expect((what), #what, __FILE__, __LINE__)

bool mentions(const std::vector<rsmo::Finding>& list, const std::string& text);

struct Registered {
    Registered(const char* name, void (*run)());
};
#define TEST(name)                                 \
    static void name();                            \
    static const Registered name##_test(#name, name); \
    static void name()
