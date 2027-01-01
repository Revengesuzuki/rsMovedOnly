// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "stop.h"

#include <chrono>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#include <pthread.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace rsmo {

namespace fs = std::filesystem;

Running& running() {
    static Running one;
    return one;
}

namespace {

std::vector<std::pair<fs::path, bool>> made;  // under running().gate
bool finished = false;                        // the same

// git makes its objects read-only, and Windows keeps such files.
void removeTree(const fs::path& path) {
    std::error_code ignored;
#ifdef _WIN32
    for (fs::recursive_directory_iterator it(path, ignored), end; !ignored && it != end; it.increment(ignored)) {
        std::error_code also;
        fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, also);
    }
#endif
    fs::remove_all(path, ignored);
}

void removeMade() {
    for (; !made.empty(); made.pop_back()) {
        const auto& [path, all] = made.back();
        std::error_code ignored;
        if (!all) {
            fs::remove(path, ignored);
            continue;
        }
        // Somebody may still write into it for a moment: a git that has just ended, or on Windows a program that looks at new files.
        for (int i = 0; i < 50; ++i) {
            removeTree(path);
            if (!fs::exists(fs::symlink_status(path, ignored))) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
}

#ifdef _WIN32

BOOL WINAPI stopped(DWORD) {
    running().gate.lock();  // and never unlock it, so that the other thread starts and makes nothing more
    if (finished) {
        running().gate.unlock();
        return TRUE;
    }
    if (running().child) {
        if (running().job) TerminateJobObject(running().job, 1);
        else TerminateProcess(running().child, 1);
        WaitForSingleObject(running().child, 5000);
    }
    removeMade();
    return FALSE;  // Windows ends the program now
}

#else

sigset_t signals;
std::thread waiting;

void waitForSignal() {
    int signal = 0;
    if (sigwait(&signals, &signal) != 0) return;
    running().gate.lock();  // and never unlock it, so that the other thread starts and makes nothing more
    if (finished) {
        running().gate.unlock();
        return;
    }
    if (running().child > 0) {
        kill(-running().child, SIGKILL);
        siginfo_t info;
        waitid(P_PID, static_cast<id_t>(running().child), &info, WEXITED | WNOWAIT);
    }
    removeMade();
    std::signal(signal, SIG_DFL);
    sigset_t one;
    sigemptyset(&one);
    sigaddset(&one, signal);
    pthread_sigmask(SIG_UNBLOCK, &one, nullptr);
    raise(signal);
    _exit(128 + signal);
}

#endif

}  // namespace

CleanStop::CleanStop() {
#ifdef _WIN32
    SetConsoleCtrlHandler(stopped, TRUE);
#else
    sigemptyset(&signals);
    sigaddset(&signals, SIGTERM);
    for (const int signal : {SIGINT, SIGHUP, SIGQUIT}) {  // nohup and background jobs ignore some, and that stays
        struct sigaction now {};
        if (sigaction(signal, nullptr, &now) == 0 && now.sa_handler != SIG_IGN) sigaddset(&signals, signal);
    }
    std::signal(SIGXFSZ, SIG_IGN);  // a file over the limit is an error like a full disk
    running().ownGroup = true;
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);
    waiting = std::thread(waitForSignal);
#endif
}

CleanStop::~CleanStop() {
    {
        const std::lock_guard lock(running().gate);
        removeMade();
        finished = true;
    }
#ifndef _WIN32
    pthread_kill(waiting.native_handle(), SIGTERM);  // wakes it up
    waiting.join();
#endif
}

void CleanStop::making(const fs::path& path, bool withAllInIt, const std::function<void()>& make) {
    const std::lock_guard lock(running().gate);
    make();
    made.emplace_back(path, withAllInIt);
}

void CleanStop::keepAll() {
    const std::lock_guard lock(running().gate);
    made.clear();
    finished = true;
}

void CleanStop::removeAll() {
    const std::lock_guard lock(running().gate);
    removeMade();
}

}  // namespace rsmo
