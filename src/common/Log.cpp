#include "Log.h"

#include "WinUtil.h"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <vector>
#include <algorithm>

namespace fur {

namespace {

SRWLOCK g_lock = SRWLOCK_INIT;
HANDLE g_file = INVALID_HANDLE_VALUE;
std::wstring g_directory;
std::wstring g_path;
bool g_verbose = false;
const unsigned long long kMaxLogSize = 4ULL * 1024ULL * 1024ULL;

std::wstring Timestamp()
{
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    wchar_t buffer[48] = {};
    swprintf(buffer, 48, L"%04u-%02u-%02u %02u:%02u:%02u.%03u", st.wYear, st.wMonth, st.wDay, st.wHour,
             st.wMinute, st.wSecond, st.wMilliseconds);
    return buffer;
}

void CloseFileLocked()
{
    if (g_file != INVALID_HANDLE_VALUE) {
        CloseHandle(g_file);
        g_file = INVALID_HANDLE_VALUE;
    }
}

bool OpenLocked()
{
    g_file = CreateFileW(g_path.c_str(), FILE_APPEND_DATA | FILE_READ_ATTRIBUTES,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    return g_file != INVALID_HANDLE_VALUE;
}

bool RotateLocked()
{
    CloseFileLocked();
    const std::wstring oldPath = g_path + L".1";
    const bool moved = MoveFileExW(g_path.c_str(), oldPath.c_str(),
                                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!moved) {
        HANDLE file = CreateFileW(g_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE |
                                  FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            return false;
        }
        LARGE_INTEGER zero = {};
        const bool truncated = SetFilePointerEx(file, zero, nullptr, FILE_BEGIN) && SetEndOfFile(file);
        CloseHandle(file);
        if (!truncated) {
            return false;
        }
    }
    return OpenLocked();
}

const wchar_t* LevelTag(LogLevel level)
{
    switch (level) {
    case LogLevel::Debug:
        return L"DBG";
    case LogLevel::Info:
        return L"INF";
    case LogLevel::Warn:
        return L"WRN";
    default:
        return L"ERR";
    }
}

}

void LogInit(const std::wstring& directory, bool verbose, const std::wstring& fileName)
{
    AcquireSRWLockExclusive(&g_lock);
    CloseFileLocked();
    g_directory = directory;
    g_path = JoinPath(directory, fileName.empty() ? L"application.log" : fileName);
    g_verbose = verbose;
    OpenLocked();
    ReleaseSRWLockExclusive(&g_lock);
    LogWrite(LogLevel::Info, L"log started (build %hs %hs)", __DATE__, __TIME__);
}

void LogShutdown()
{
    AcquireSRWLockExclusive(&g_lock);
    CloseFileLocked();
    ReleaseSRWLockExclusive(&g_lock);
}

void LogSetVerbose(bool verbose)
{
    AcquireSRWLockExclusive(&g_lock);
    g_verbose = verbose;
    ReleaseSRWLockExclusive(&g_lock);
}

bool LogIsVerbose()
{
    AcquireSRWLockShared(&g_lock);
    const bool verbose = g_verbose;
    ReleaseSRWLockShared(&g_lock);
    return verbose;
}

void LogWrite(LogLevel level, const wchar_t* format, ...)
{
    if (level == LogLevel::Debug && !LogIsVerbose()) {
        return;
    }
    wchar_t message[2048] = {};
    va_list args;
    va_start(args, format);
    _vsnwprintf(message, 2047, format, args);
    va_end(args);
    for (wchar_t& ch : message) {
        if (ch == L'\r' || ch == L'\n') {
            ch = L' ';
        }
    }
    const std::wstring line = Timestamp() + L" [" + LevelTag(level) + L"] " + message + L"\r\n";
    const int required = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), nullptr, 0,
                                             nullptr, nullptr);
    if (required <= 0) {
        return;
    }
    std::vector<char> utf8(static_cast<size_t>(required));
    WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), utf8.data(), required, nullptr,
                        nullptr);

    AcquireSRWLockExclusive(&g_lock);
    if (g_file == INVALID_HANDLE_VALUE) {
        OpenLocked();
    }
    if (g_file != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size = {};
        if (GetFileSizeEx(g_file, &size) && static_cast<unsigned long long>(size.QuadPart) > kMaxLogSize) {
            RotateLocked();
        }
        if (g_file != INVALID_HANDLE_VALUE) {
            size_t offset = 0;
            while (offset < utf8.size()) {
                DWORD written = 0;
                const DWORD remaining = static_cast<DWORD>(utf8.size() - offset);
                if (!WriteFile(g_file, utf8.data() + offset, remaining, &written, nullptr) || written == 0) {
                    break;
                }
                offset += written;
            }
        }
    }
    ReleaseSRWLockExclusive(&g_lock);

    if (IsDebuggerPresent()) {
        OutputDebugStringW(line.c_str());
    }
}

std::wstring LogFilePath()
{
    AcquireSRWLockShared(&g_lock);
    const std::wstring path = g_path;
    ReleaseSRWLockShared(&g_lock);
    return path;
}

std::wstring LogDirectory()
{
    AcquireSRWLockShared(&g_lock);
    const std::wstring directory = g_directory;
    ReleaseSRWLockShared(&g_lock);
    return directory;
}

}
