// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "run_process.h"

#include <algorithm>
#include <mutex>
#include <thread>

#include "stop.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace rsmo {

namespace {

const char* const kPathSettings[] = {"GIT_LITERAL_PATHSPECS", "GIT_GLOB_PATHSPECS", "GIT_NOGLOB_PATHSPECS", "GIT_ICASE_PATHSPECS"};

}

#ifdef _WIN32

namespace {

std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

bool isSlash(wchar_t c) { return c == L'\\' || c == L'/'; }

// C:\bin or \\server\bin. Not  bin,  C:bin  or  \bin,  which depend on the current folder or drive.
bool isFullPath(const std::wstring& folder) {
    if (folder.size() >= 2 && isSlash(folder[0]) && isSlash(folder[1])) return true;
    const wchar_t drive = folder.empty() ? L' ' : folder[0];
    return folder.size() >= 3 && ((drive >= L'a' && drive <= L'z') || (drive >= L'A' && drive <= L'Z')) && folder[1] == L':' && isSlash(folder[2]);
}

std::wstring variable(const wchar_t* name) {
    std::wstring value;
    for (DWORD need = GetEnvironmentVariableW(name, nullptr, 0); need > value.size();) {
        value.resize(need);
        need = GetEnvironmentVariableW(name, value.data(), need);
        if (need < value.size()) {
            value.resize(need);
            break;
        }
    }
    return value;
}

std::wstring findWide(const std::string& name) {
    const std::wstring path = variable(L"PATH");
    std::wstring folder;
    bool quoted = false;  // "C:\a;b" is one folder
    for (size_t i = 0; i <= path.size(); ++i) {
        if (i < path.size() && path[i] == L'"') {
            quoted = !quoted;
            continue;
        }
        if (i < path.size() && (quoted || path[i] != L';')) {
            folder += path[i];
            continue;
        }
        if (isFullPath(folder)) {
            if (!isSlash(folder.back())) folder += L'\\';
            const std::wstring file = folder + wide(name) + L".exe";
            const DWORD attributes = GetFileAttributesW(file.c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) return file;
        }
        folder.clear();
    }
    return {};
}

// Quoting rules of CommandLineToArgvW.
std::wstring quote(const std::wstring& arg) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}

}  // namespace

std::string findProgram(const std::string& name) { return narrow(findWide(name)); }

ProcessResult runProcess(const std::vector<std::string>& args, const std::string& input, bool quiet) {
    ProcessResult result;
    const std::wstring program = findWide(args[0]);
    if (program.empty()) return result;
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE inRead, inWrite, outRead, outWrite;
    if (!CreatePipe(&inRead, &inWrite, &inherit, 0)) return result;
    if (!CreatePipe(&outRead, &outWrite, &inherit, 0)) {
        CloseHandle(inRead);
        CloseHandle(inWrite);
        return result;
    }
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);

    std::wstring line;
    for (const std::string& arg : args) line += (line.empty() ? L"" : L" ") + quote(wide(arg));
    STARTUPINFOW start{};
    start.cb = sizeof start;
    start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdInput = inRead;
    start.hStdOutput = outWrite;
    start.hStdError = quiet ? nul : GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION child{};
    BOOL ok = FALSE;
    {
        const std::lock_guard lock(running().gate);
        ok = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &start, &child);
        if (ok) {
            // The git.exe in PATH starts another git.exe. The job has both, so that both can be ended.
            running().child = child.hProcess;
            running().job = CreateJobObjectW(nullptr, nullptr);
            if (running().job && !AssignProcessToJobObject(running().job, child.hProcess)) {
                CloseHandle(running().job);
                running().job = nullptr;
            }
            ResumeThread(child.hThread);
        }
    }
    CloseHandle(inRead);
    CloseHandle(outWrite);
    CloseHandle(nul);
    if (!ok) {
        CloseHandle(inWrite);
        CloseHandle(outRead);
        return result;
    }
    std::thread writer([&] {
        size_t done = 0;
        DWORD n = 0;
        while (done < input.size() && WriteFile(inWrite, input.data() + done, static_cast<DWORD>(input.size() - done), &n, nullptr)) done += n;
        CloseHandle(inWrite);
    });
    char buffer[65536];
    DWORD n = 0;
    while (ReadFile(outRead, buffer, sizeof buffer, &n, nullptr) && n > 0) result.out.append(buffer, n);
    writer.join();
    CloseHandle(outRead);
    WaitForSingleObject(child.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(child.hProcess, &code);
    result.status = static_cast<int>(code);
    {
        const std::lock_guard lock(running().gate);
        running().child = nullptr;
        if (running().job) CloseHandle(running().job);
        running().job = nullptr;
    }
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return result;
}

std::vector<std::string> arguments(int, char**) {
    std::vector<std::string> all;
    int count = 0;
    wchar_t** const words = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; words && i < count; ++i) all.push_back(narrow(words[i]));
    LocalFree(words);
    return all;
}

void plainSettings() {
    _putenv_s("LC_ALL", "C");
    for (const char* name : kPathSettings) _putenv_s(name, "");
}

#else

std::string findProgram(const std::string& name) {
    const char* const set = std::getenv("PATH");
    const std::string path = set ? set : "/usr/bin:/bin";
    for (size_t at = 0; at <= path.size();) {
        const size_t end = std::min(path.find(':', at), path.size());
        const std::string file = path.substr(at, end - at) + "/" + name;
        struct stat about;
        if (path[at] == '/' && stat(file.c_str(), &about) == 0 && S_ISREG(about.st_mode) && access(file.c_str(), X_OK) == 0) return file;
        at = end + 1;
    }
    return {};
}

ProcessResult runProcess(const std::vector<std::string>& args, const std::string& input, bool quiet) {
    ProcessResult result;
    const std::string program = findProgram(args[0]);
    if (program.empty()) return result;
    int in[2], out[2];
    if (pipe(in) != 0) return result;
    if (pipe(out) != 0) {
        close(in[0]);
        close(in[1]);
        return result;
    }
    std::vector<char*> argv;
    for (const std::string& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);

    std::unique_lock lock(running().gate);
    const bool ownGroup = running().ownGroup;
    const pid_t child = fork();
    if (child == 0) {
        if (ownGroup) {
            setpgid(0, 0);
            sigset_t none;  // this program may wait for signals in a thread, and git should get its own
            sigemptyset(&none);
            sigprocmask(SIG_SETMASK, &none, nullptr);
            std::signal(SIGXFSZ, SIG_DFL);
        }
        dup2(in[0], 0);
        dup2(out[1], 1);
        if (quiet) {
            const int nul = open("/dev/null", O_WRONLY);
            if (nul >= 0) dup2(nul, 2);
        }
        for (int fd : {in[0], in[1], out[0], out[1]}) close(fd);
        execv(program.c_str(), argv.data());
        _exit(127);
    }
    if (child > 0 && ownGroup) setpgid(child, child);  // whoever is first
    running().child = child > 0 ? child : 0;
    lock.unlock();
    close(in[0]);
    close(out[1]);
    if (child < 0) {
        close(in[1]);
        close(out[0]);
        return result;
    }
    signal(SIGPIPE, SIG_IGN);  // git may stop reading early
    std::thread writer([&] {
        size_t done = 0;
        while (done < input.size()) {
            const ssize_t n = write(in[1], input.data() + done, input.size() - done);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            done += static_cast<size_t>(n);
        }
        close(in[1]);
    });
    char buffer[65536];
    for (;;) {
        const ssize_t n = read(out[0], buffer, sizeof buffer);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        result.out.append(buffer, static_cast<size_t>(n));
    }
    writer.join();
    close(out[0]);
    int status = 0;
    siginfo_t ended;
    while (waitid(P_PID, static_cast<id_t>(child), &ended, WEXITED | WNOWAIT) < 0 && errno == EINTR) {
    }
    lock.lock();
    running().child = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    result.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    if (result.status == 127) result.status = -1;
    return result;
}

std::vector<std::string> arguments(int argc, char** argv) { return {argv + std::min(argc, 1), argv + argc}; }

void plainSettings() {
    // Somebody can start this program without input or output. A pipe or a patch would get the free number then, and be taken for it.
    for (const int fd : {0, 1, 2})
        if (fcntl(fd, F_GETFD) < 0 && errno == EBADF) static_cast<void>(open("/dev/null", fd == 1 ? O_RDONLY : O_RDWR));  // an answer that nobody gets stays an error
    setenv("LC_ALL", "C", 1);
    for (const char* name : kPathSettings) unsetenv(name);
}

#endif

}  // namespace rsmo
