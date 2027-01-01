// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <functional>
#include <mutex>

namespace rsmo {

// The git that runs now, for somebody who has to end it. runProcess holds the gate while it starts one and while it says goodbye to
// one, so whoever holds it knows that no other git starts.
struct Running {
    std::mutex gate;
    bool ownGroup = false;  // start git in a process group of its own, so that its children end with it
#ifdef _WIN32
    void* child = nullptr;
    void* job = nullptr;  // git and what it started
#else
    int child = 0;
#endif
};
Running& running();

// While this exists, Ctrl-C and its relatives first end the running git and remove what the program has made so far. Then the program
// ends as it would have without this. Nothing helps against kill -9.
class CleanStop {
public:
    CleanStop();
    ~CleanStop();  // for the end of the program: a signal that comes after it does nothing
    CleanStop(const CleanStop&) = delete;
    CleanStop& operator=(const CleanStop&) = delete;

    // make creates something, and it counts as made before a signal can come. A folder that is not all ours is removed only when it is empty.
    void making(const std::filesystem::path& path, bool withAllInIt, const std::function<void()>& make);
    void keepAll();     // what was made stays
    void removeAll();
};

}  // namespace rsmo
