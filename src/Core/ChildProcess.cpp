#include "ChildProcess.h"
#include "SafeProcess.h"

#ifdef _WIN32
#define NOGDI
#define NOUSER
#include <windows.h>
#else
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
extern char** environ;
#endif

ChildProcess::~ChildProcess() { Kill(); }

#ifdef _WIN32

bool ChildProcess::Start(const std::vector<std::string>& argv) {
    Kill();
    const std::string command = SafeProcess::BuildWindowsCommandLine(argv);
    const int length = MultiByteToWideChar(CP_UTF8, 0, command.c_str(), -1, nullptr, 0);
    if (length <= 0) return false;
    std::wstring wide((size_t)length, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, command.c_str(), -1, &wide[0], length);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, &wide[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return false;
    CloseHandle(process.hThread);
    handle = (long long)process.hProcess;
    return true;
}

bool ChildProcess::IsRunning() {
    if (handle == 0) return false;
    if (WaitForSingleObject((HANDLE)handle, 0) == WAIT_TIMEOUT) return true;
    CloseHandle((HANDLE)handle);
    handle = 0;
    return false;
}

void ChildProcess::Kill() {
    if (!IsRunning()) return;
    TerminateProcess((HANDLE)handle, 0);
    CloseHandle((HANDLE)handle);
    handle = 0;
}

#else

bool ChildProcess::Start(const std::vector<std::string>& argv) {
    Kill();
    if (argv.empty()) return false;
    std::vector<char*> arguments;
    for (const std::string& arg : argv) arguments.push_back(const_cast<char*>(arg.c_str()));
    arguments.push_back(nullptr);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv.front().c_str(), nullptr, nullptr, arguments.data(), environ) != 0) return false;
    handle = pid;
    return true;
}

bool ChildProcess::IsRunning() {
    if (handle == 0) return false;
    if (waitpid((pid_t)handle, nullptr, WNOHANG) == 0) return true;
    handle = 0;
    return false;
}

void ChildProcess::Kill() {
    if (!IsRunning()) return;
    kill((pid_t)handle, SIGKILL);
    waitpid((pid_t)handle, nullptr, 0);
    handle = 0;
}

#endif
