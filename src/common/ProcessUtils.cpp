#include "ProcessUtils.h"

#include "Log.h"
#include "WinUtil.h"
#include "Strings.h"

#include <restartmanager.h>

#include <algorithm>
#include <cwchar>

namespace fur {

namespace {

bool IsForbiddenProcess(DWORD pid)
{
    if (pid <= 4) {
        return true;
    }
    const DWORD self = GetCurrentProcessId();
    if (pid == self) {
        return true;
    }
    return false;
}

struct WindowOwnerSearch {
    DWORD pid;
    std::vector<HWND> windows;
};

BOOL CALLBACK CollectWindowsProc(HWND window, LPARAM param)
{
    WindowOwnerSearch* search = reinterpret_cast<WindowOwnerSearch*>(param);
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != search->pid) {
        return TRUE;
    }
    if (GetWindow(window, GW_OWNER) != nullptr) {
        return TRUE;
    }
    if (!IsWindowVisible(window)) {
        return TRUE;
    }
    wchar_t cls[64] = {};
    GetClassNameW(window, cls, 64);
    if (_wcsicmp(cls, L"Shell_TrayWnd") == 0 || _wcsicmp(cls, L"Progman") == 0 ||
        _wcsicmp(cls, L"WorkerW") == 0 || _wcsicmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
        return TRUE;
    }
    wchar_t title[512] = {};
    if (GetWindowTextW(window, title, _countof(title)) == 0 || title[0] == L'\0') {
        return TRUE;
    }
    search->windows.push_back(window);
    return TRUE;
}

bool IsCurrentSessionProcess(DWORD pid)
{
    DWORD processSession = 0;
    DWORD currentSession = 0;
    if (!ProcessIdToSessionId(pid, &processSession) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &currentSession) || processSession != currentSession) {
        return false;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    HANDLE processToken = nullptr;
    HANDLE currentToken = nullptr;
    bool sameUser = false;
    if (OpenProcessToken(process, TOKEN_QUERY, &processToken) &&
        OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &currentToken)) {
        DWORD processSize = 0;
        DWORD currentSize = 0;
        GetTokenInformation(processToken, TokenUser, nullptr, 0, &processSize);
        GetTokenInformation(currentToken, TokenUser, nullptr, 0, &currentSize);
        std::vector<BYTE> processBuffer(processSize);
        std::vector<BYTE> currentBuffer(currentSize);
        if (processSize != 0 && currentSize != 0 &&
            GetTokenInformation(processToken, TokenUser, processBuffer.data(), processSize, &processSize) &&
            GetTokenInformation(currentToken, TokenUser, currentBuffer.data(), currentSize, &currentSize)) {
            const TOKEN_USER* processUser = reinterpret_cast<const TOKEN_USER*>(processBuffer.data());
            const TOKEN_USER* currentUser = reinterpret_cast<const TOKEN_USER*>(currentBuffer.data());
            sameUser = EqualSid(processUser->User.Sid, currentUser->User.Sid) != FALSE;
        }
    }
    if (processToken != nullptr) {
        CloseHandle(processToken);
    }
    if (currentToken != nullptr) {
        CloseHandle(currentToken);
    }
    CloseHandle(process);
    return sameUser;
}

bool IsZeroFileTime(const FILETIME& value)
{
    return value.dwLowDateTime == 0 && value.dwHighDateTime == 0;
}

enum class PathState {
    Unlocked,
    Locked,
    Unknown,
};

PathState CheckPathState(const std::wstring& path, DWORD* errorCode = nullptr)
{
    if (errorCode != nullptr) {
        *errorCode = ERROR_SUCCESS;
    }
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        if (errorCode != nullptr) {
            *errorCode = error;
        }
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? PathState::Unlocked :
                                                                               PathState::Unknown;
    }
    const DWORD flags = (attributes & FILE_ATTRIBUTE_DIRECTORY) ? FILE_FLAG_BACKUP_SEMANTICS : 0;
    HANDLE handle = CreateFileW(path.c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, flags, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
        return PathState::Unlocked;
    }
    const DWORD error = GetLastError();
    if (errorCode != nullptr) {
        *errorCode = error;
    }
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
        return PathState::Unlocked;
    }
    if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION) {
        return PathState::Locked;
    }
    return PathState::Unknown;
}

bool IsExplorerImagePath(const std::wstring& path)
{
    if (path.empty()) {
        return true;
    }
    wchar_t windowsDirectory[MAX_PATH] = {};
    if (GetWindowsDirectoryW(windowsDirectory, MAX_PATH) == 0) {
        return true;
    }
    const std::wstring explorerPath = JoinPath(windowsDirectory, L"explorer.exe");
    return EqualsNoCase(NormalizePath(path), NormalizePath(explorerPath));
}

}

std::wstring GetProcessImagePath(DWORD pid)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return std::wstring();
    }
    std::vector<wchar_t> buffer(MAX_PATH * 2);
    for (;;) {
        DWORD size = static_cast<DWORD>(buffer.size());
        if (QueryFullProcessImageNameW(process, 0, buffer.data(), &size)) {
            CloseHandle(process);
            return std::wstring(buffer.data(), size);
        }
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
            break;
        }
        buffer.resize(buffer.size() * 2);
        if (buffer.size() > 65536) {
            break;
        }
    }
    CloseHandle(process);
    return std::wstring();
}

bool GetProcessCreationTime(DWORD pid, FILETIME& value)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    FILETIME exit = {};
    FILETIME kernel = {};
    FILETIME user = {};
    const bool ok = GetProcessTimes(process, &value, &exit, &kernel, &user) != 0;
    CloseHandle(process);
    return ok;
}

bool IsProcessCritical(DWORD pid)
{
    if (pid <= 4) {
        return true;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return true;
    }
    typedef BOOL(WINAPI* IsProcessCriticalFn)(HANDLE, PBOOL);
    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    IsProcessCriticalFn isCritical = kernel == nullptr ? nullptr :
        reinterpret_cast<IsProcessCriticalFn>(GetProcAddress(kernel, "IsProcessCritical"));
    if (isCritical == nullptr) {
        CloseHandle(process);
        return true;
    }
    BOOL critical = TRUE;
    const BOOL queried = isCritical(process, &critical);
    CloseHandle(process);
    return queried == FALSE || critical != FALSE;
}

bool IsExplorerProcess(DWORD pid)
{
    return IsExplorerImagePath(GetProcessImagePath(pid));
}

bool IsSameProcessInstance(HANDLE process, const FILETIME& expected)
{
    FILETIME creation = {};
    FILETIME exit = {};
    FILETIME kernel = {};
    FILETIME user = {};
    if (!GetProcessTimes(process, &creation, &exit, &kernel, &user)) {
        return false;
    }
    return CompareFileTime(&creation, &expected) == 0;
}

bool IsPathUnlocked(const std::wstring& path)
{
    return CheckPathState(path) == PathState::Unlocked;
}

bool WaitForUnlock(const std::vector<std::wstring>& paths, int timeoutMs, const std::atomic<bool>* running)
{
    if (paths.empty()) {
        return false;
    }
    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(std::max(timeoutMs, 0));
    for (;;) {
        if (running != nullptr && !running->load()) {
            return false;
        }
        bool allFree = true;
        for (const std::wstring& path : paths) {
            if (running != nullptr && !running->load()) {
                return false;
            }
            DWORD error = ERROR_SUCCESS;
            const PathState state = CheckPathState(path, &error);
            if (state == PathState::Unknown) {
                LogWrite(LogLevel::Warn, L"file state could not be verified, error %lu: %s", error,
                         FormatWin32Error(error).c_str());
                return false;
            }
            if (state == PathState::Locked) {
                allFree = false;
                break;
            }
        }
        if (allFree) {
            return true;
        }
        if (GetTickCount64() >= deadline) {
            return false;
        }
        Sleep(100);
    }
}

std::vector<Blocker> FindBlockersWithRestartManager(const std::vector<std::wstring>& paths)
{
    std::vector<Blocker> result;
    if (paths.empty()) {
        return result;
    }
    DWORD session = 0;
    wchar_t key[CCH_RM_SESSION_KEY + 1] = {};
    if (RmStartSession(&session, 0, key) != ERROR_SUCCESS) {
        LogWrite(LogLevel::Warn, L"Restart Manager session was not started");
        return result;
    }
    std::vector<LPCWSTR> batch;
    for (size_t offset = 0; offset < paths.size(); offset += 500) {
        batch.clear();
        const size_t limit = std::min(paths.size(), offset + 500);
        for (size_t index = offset; index < limit; ++index) {
            batch.push_back(paths[index].c_str());
        }
        const DWORD registered = RmRegisterResources(session, static_cast<UINT>(batch.size()), batch.data(), 0,
                                                      nullptr, 0, nullptr);
        if (registered != ERROR_SUCCESS) {
            LogWrite(LogLevel::Warn, L"Restart Manager resource registration failed: %lu", registered);
            RmEndSession(session);
            return result;
        }
    }
    UINT needed = 0;
    UINT count = 0;
    DWORD reason = 0;
    DWORD status = RmGetList(session, &needed, &count, nullptr, &reason);
    if (status == ERROR_MORE_DATA && needed > 0 && needed < 4096) {
        std::vector<RM_PROCESS_INFO> info(needed);
        count = needed;
        if (RmGetList(session, &needed, &count, info.data(), &reason) == ERROR_SUCCESS) {
            for (UINT index = 0; index < count; ++index) {
                Blocker blocker;
                blocker.pid = info[index].Process.dwProcessId;
                blocker.name = info[index].strAppName;
                if (IsForbiddenProcess(blocker.pid) || !IsCurrentSessionProcess(blocker.pid) ||
                    info[index].ApplicationType == RmService || info[index].ApplicationType == RmCritical ||
                    info[index].ApplicationType == RmExplorer) {
                    continue;
                }
                if (!GetProcessCreationTime(blocker.pid, blocker.creationTime)) {
                    continue;
                }
                if (CompareFileTime(&blocker.creationTime, &info[index].Process.ProcessStartTime) != 0) {
                    continue;
                }
                blocker.path = GetProcessImagePath(blocker.pid);
                if (IsExplorerProcess(blocker.pid) || IsProcessCritical(blocker.pid)) {
                    continue;
                }
                HANDLE process = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
                                             FALSE, blocker.pid);
                if (process != nullptr) {
                    blocker.canTerminate = IsSameProcessInstance(process, blocker.creationTime);
                    CloseHandle(process);
                }
                if (blocker.name.empty()) {
                    blocker.name = FileNameOf(blocker.path);
                }
                result.push_back(blocker);
            }
        }
    }
    RmEndSession(session);
    return result;
}

bool RequestGracefulClose(DWORD pid, const FILETIME& expected, int waitMs, bool& exited,
                          const std::atomic<bool>* running)
{
    exited = false;
    if (IsForbiddenProcess(pid) || pid == 0 || IsZeroFileTime(expected) || !IsCurrentSessionProcess(pid) ||
        IsProcessCritical(pid) || IsExplorerProcess(pid)) {
        return false;
    }
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    if (!IsSameProcessInstance(process, expected)) {
        CloseHandle(process);
        return false;
    }
    WindowOwnerSearch search;
    search.pid = pid;
    EnumWindows(CollectWindowsProc, reinterpret_cast<LPARAM>(&search));
    for (HWND window : search.windows) {
        DWORD ownerPid = 0;
        GetWindowThreadProcessId(window, &ownerPid);
        FILETIME currentCreation = {};
        if (ownerPid == pid && IsSameProcessInstance(process, expected) &&
            GetProcessCreationTime(ownerPid, currentCreation) &&
            CompareFileTime(&currentCreation, &expected) == 0) {
            PostMessageW(window, WM_CLOSE, 0, 0);
        }
    }
    if (search.windows.empty()) {
        CloseHandle(process);
        return false;
    }
    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(std::max(waitMs, 0));
    DWORD wait = WAIT_TIMEOUT;
    do {
        if (running != nullptr && !running->load()) {
            break;
        }
        const ULONGLONG remaining = deadline > GetTickCount64() ? deadline - GetTickCount64() : 0;
        wait = WaitForSingleObject(process, static_cast<DWORD>(std::min<ULONGLONG>(remaining, 100)));
        if (wait != WAIT_TIMEOUT) {
            break;
        }
    } while (GetTickCount64() < deadline);
    exited = wait == WAIT_OBJECT_0;
    CloseHandle(process);
    return wait == WAIT_OBJECT_0;
}

bool TerminateProcessById(DWORD pid, const FILETIME& expected, int waitMs)
{
    if (IsForbiddenProcess(pid) || IsProcessCritical(pid) || IsExplorerProcess(pid) ||
        !IsCurrentSessionProcess(pid) || IsZeroFileTime(expected)) {
        return false;
    }
    HANDLE process = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (process == nullptr) {
        LogWrite(LogLevel::Warn, L"OpenProcess for termination failed, pid %lu, %s", pid,
                 FormatWin32Error(GetLastError()).c_str());
        return false;
    }
    if (!IsSameProcessInstance(process, expected)) {
        CloseHandle(process);
        LogWrite(LogLevel::Warn, L"Process %lu is a different instance or identity could not be verified", pid);
        return false;
    }
    const BOOL terminated = TerminateProcess(process, 1);
    if (!terminated) {
        LogWrite(LogLevel::Warn, L"TerminateProcess failed for pid %lu, %s", pid,
                 FormatWin32Error(GetLastError()).c_str());
        CloseHandle(process);
        return false;
    }
    const DWORD wait = WaitForSingleObject(process, static_cast<DWORD>(std::max(waitMs, 0)));
    CloseHandle(process);
    return wait == WAIT_OBJECT_0;
}

std::wstring DescribeBlockers(const std::vector<Blocker>& blockers)
{
    std::wstring text;
    for (const Blocker& blocker : blockers) {
        if (!text.empty()) {
            text += L"\n";
        }
        text += blocker.name;
        text += L" (PID " + ToWide(static_cast<long long>(blocker.pid)) + L")";
        if (!blocker.path.empty()) {
            text += L"\n    " + blocker.path;
        }
        if (!blocker.canTerminate) {
            text += L"\n    " + std::wstring(Text(Str::AdminHint));
        }
    }
    return text;
}

}
