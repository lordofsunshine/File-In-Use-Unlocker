#pragma once

#include <windows.h>
#include <cwchar>
#include <cstring>
#include <string>

namespace fur {

inline constexpr wchar_t kServerClass[] = L"FUR.ServerWindow.v1";
inline constexpr wchar_t kHookHostClass[] = L"FUR.HookHost.v1";
inline constexpr wchar_t kHookDllName[] = L"FileUnlockHook.dll";
inline constexpr wchar_t kHookInstallExport[] = L"InstallHook";
inline constexpr wchar_t kHookUninstallExport[] = L"UninstallHook";
inline constexpr wchar_t kHookIsInstalledExport[] = L"IsHookInstalled";
inline constexpr wchar_t kHookVersionExport[] = L"HookVersion";
inline constexpr ULONG_PTR kIpcMagic = 0x46555231;
enum class DialogKind : unsigned int {
    StatusWindow = 0,
    ClassicDialog = 1,
};

enum class IpcCmd : unsigned int {
    UnlockRequest = 1,
    AddButtonClassic = 4,
    AddButtonAt = 5,
    RemoveButton = 6,
    EnableButton = 7,
};

struct IpcMessage {
    unsigned int size;
    IpcCmd cmd;
    DialogKind kind;
    HWND dialog;
    HWND source;
    int x;
    int y;
    int cx;
    int cy;
    wchar_t text[160];
};

inline bool IsValidIpcCommand(IpcCmd command)
{
    return command == IpcCmd::UnlockRequest || command == IpcCmd::AddButtonClassic ||
           command == IpcCmd::AddButtonAt || command == IpcCmd::RemoveButton ||
           command == IpcCmd::EnableButton;
}

inline bool IsValidIpcMessage(const IpcMessage& message)
{
    if (message.size != sizeof(IpcMessage) || !IsValidIpcCommand(message.cmd) ||
        (message.kind != DialogKind::StatusWindow && message.kind != DialogKind::ClassicDialog) ||
        std::wmemchr(message.text, L'\0', _countof(message.text)) == nullptr) {
        return false;
    }
    if (message.cmd == IpcCmd::UnlockRequest && (message.dialog == nullptr || message.source == nullptr)) {
        return false;
    }
    if (message.x < -32768 || message.x > 32768 || message.y < -32768 || message.y > 32768 ||
        message.cx < 0 || message.cx > 32768 || message.cy < 0 || message.cy > 32768) {
        return false;
    }
    return true;
}

inline std::wstring IpcPipeName(DWORD pid)
{
    return L"\\\\.\\pipe\\FileUnlockRetry.v1." + std::to_wstring(pid);
}

inline bool SendUnlockRequest(HWND server, const IpcMessage& sourceMessage, HWND source)
{
    DWORD pid = 0;
    if (server == nullptr || source == nullptr || !IsWindow(server) || !IsWindow(source)) {
        return false;
    }
    wchar_t serverClass[128] = {};
    if (GetClassNameW(server, serverClass, _countof(serverClass)) == 0 ||
        _wcsicmp(serverClass, kServerClass) != 0) {
        return false;
    }
    GetWindowThreadProcessId(server, &pid);
    if (pid == 0) {
        return false;
    }
    IpcMessage message = sourceMessage;
    message.size = sizeof(message);
    message.source = source;
    if (!IsValidIpcMessage(message) || message.cmd != IpcCmd::UnlockRequest) {
        return false;
    }
    const std::wstring pipeName = IpcPipeName(pid);
    if (!WaitNamedPipeW(pipeName.c_str(), 300)) {
        return false;
    }
    HANDLE pipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OVERLAPPED, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        return false;
    }
    ULONG actualServerPid = 0;
    if (!GetNamedPipeServerProcessId(pipe, &actualServerPid) || actualServerPid != pid) {
        CloseHandle(pipe);
        return false;
    }
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (!SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr)) {
        CloseHandle(pipe);
        return false;
    }
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (event == nullptr) {
        CloseHandle(pipe);
        return false;
    }
    OVERLAPPED operation = {};
    operation.hEvent = event;
    DWORD transferred = 0;
    BOOL ok = WriteFile(pipe, &message, sizeof(message), &transferred, &operation);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        ok = WaitForSingleObject(event, 1000) == WAIT_OBJECT_0 &&
             GetOverlappedResult(pipe, &operation, &transferred, FALSE);
    }
    if (!ok || transferred != sizeof(message)) {
        CancelIoEx(pipe, &operation);
        WaitForSingleObject(event, 500);
        CloseHandle(event);
        CloseHandle(pipe);
        return false;
    }
    ResetEvent(event);
    operation = {};
    operation.hEvent = event;
    BOOL accepted = FALSE;
    DWORD responseBytes = 0;
    ok = ReadFile(pipe, &accepted, sizeof(accepted), &responseBytes, &operation);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        ok = WaitForSingleObject(event, 1000) == WAIT_OBJECT_0 &&
             GetOverlappedResult(pipe, &operation, &responseBytes, FALSE);
    }
    if (!ok) {
        CancelIoEx(pipe, &operation);
        WaitForSingleObject(event, 500);
    }
    CloseHandle(event);
    CloseHandle(pipe);
    return ok && responseBytes == sizeof(accepted) && accepted != FALSE;
}

inline bool SendIpc(HWND target, const IpcMessage& message, HWND sender)
{
    if (target == nullptr || sender == nullptr || !IsWindow(target) || !IsWindow(sender) ||
        !IsValidIpcMessage(message) || message.cmd == IpcCmd::UnlockRequest) {
        return false;
    }
    COPYDATASTRUCT data = {};
    data.dwData = kIpcMagic;
    data.cbData = sizeof(IpcMessage);
    data.lpData = const_cast<IpcMessage*>(&message);
    DWORD_PTR result = FALSE;
    const LRESULT delivered = SendMessageTimeoutW(target, WM_COPYDATA, reinterpret_cast<WPARAM>(sender),
                                                   reinterpret_cast<LPARAM>(&data),
                                                   SMTO_ABORTIFHUNG | SMTO_BLOCK, 2000, &result);
    return delivered != 0 && result != FALSE;
}

inline bool ReadIpc(const COPYDATASTRUCT* data, IpcMessage& message)
{
    if (data == nullptr || data->dwData != kIpcMagic || data->lpData == nullptr ||
        data->cbData != sizeof(IpcMessage)) {
        return false;
    }
    std::memcpy(&message, data->lpData, sizeof(IpcMessage));
    return IsValidIpcMessage(message);
}

inline void SetIpcText(IpcMessage& message, const wchar_t* text)
{
    if (text == nullptr) {
        message.text[0] = 0;
        return;
    }
    wcsncpy(message.text, text, _countof(message.text) - 1);
    message.text[_countof(message.text) - 1] = 0;
}

}
