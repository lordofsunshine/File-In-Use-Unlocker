#pragma once

#include <windows.h>
#include <atomic>
#include <string>
#include <vector>

namespace fur {

struct Blocker {
    DWORD pid = 0;
    std::wstring name;
    std::wstring path;
    bool canTerminate = false;
    FILETIME creationTime = {};
};

std::wstring GetProcessImagePath(DWORD pid);
bool GetProcessCreationTime(DWORD pid, FILETIME& value);
bool IsProcessCritical(DWORD pid);
bool IsExplorerProcess(DWORD pid);
bool IsSameProcessInstance(HANDLE process, const FILETIME& expected);
bool IsPathUnlocked(const std::wstring& path);
bool WaitForUnlock(const std::vector<std::wstring>& paths, int timeoutMs, const std::atomic<bool>* running = nullptr);
std::vector<Blocker> FindBlockersWithRestartManager(const std::vector<std::wstring>& paths);
bool RequestGracefulClose(DWORD pid, const FILETIME& expected, int waitMs, bool& exited, const std::atomic<bool>* running = nullptr);
bool TerminateProcessById(DWORD pid, const FILETIME& expected, int waitMs);
std::wstring DescribeBlockers(const std::vector<Blocker>& blockers);

}
