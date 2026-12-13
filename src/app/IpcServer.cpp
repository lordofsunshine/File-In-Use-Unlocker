#include "IpcServer.h"

#include "UnlockService.h"
#include "../common/Ipc.h"
#include "../common/ProcessUtils.h"
#include "../common/WinUtil.h"

#include <sddl.h>
#include <vector>
#include <string>

namespace fur {

namespace {

std::wstring PipeName()
{
    return IpcPipeName(GetCurrentProcessId());
}

PSECURITY_DESCRIPTOR CreatePipeSecurity()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return nullptr;
    }
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    const bool read = size != 0 && GetTokenInformation(token, TokenUser, buffer.data(), size, &size) != FALSE;
    CloseHandle(token);
    if (!read) {
        return nullptr;
    }
    const TOKEN_USER* user = reinterpret_cast<const TOKEN_USER*>(buffer.data());
    LPWSTR sid = nullptr;
    if (!ConvertSidToStringSidW(user->User.Sid, &sid)) {
        return nullptr;
    }
    const std::wstring descriptor = L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;" + std::wstring(sid) + L")S:(ML;;NW;;;ME)";
    LocalFree(sid);
    PSECURITY_DESCRIPTOR result = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(descriptor.c_str(), SDDL_REVISION_1,
                                                                &result, nullptr)) {
        return nullptr;
    }
    return result;
}

bool SameUserAndSession(DWORD pid)
{
    DWORD clientSession = 0;
    DWORD currentSession = 0;
    if (!ProcessIdToSessionId(pid, &clientSession) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &currentSession) || clientSession != currentSession) {
        return false;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    HANDLE clientToken = nullptr;
    HANDLE currentToken = nullptr;
    bool sameUser = false;
    if (OpenProcessToken(process, TOKEN_QUERY, &clientToken) &&
        OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &currentToken)) {
        DWORD clientSize = 0;
        DWORD currentSize = 0;
        GetTokenInformation(clientToken, TokenUser, nullptr, 0, &clientSize);
        GetTokenInformation(currentToken, TokenUser, nullptr, 0, &currentSize);
        std::vector<BYTE> clientBuffer(clientSize);
        std::vector<BYTE> currentBuffer(currentSize);
        if (clientSize != 0 && currentSize != 0 &&
            GetTokenInformation(clientToken, TokenUser, clientBuffer.data(), clientSize, &clientSize) &&
            GetTokenInformation(currentToken, TokenUser, currentBuffer.data(), currentSize, &currentSize)) {
            const TOKEN_USER* clientUser = reinterpret_cast<const TOKEN_USER*>(clientBuffer.data());
            const TOKEN_USER* currentUser = reinterpret_cast<const TOKEN_USER*>(currentBuffer.data());
            sameUser = EqualSid(clientUser->User.Sid, currentUser->User.Sid) != FALSE;
        }
    }
    if (clientToken != nullptr) {
        CloseHandle(clientToken);
    }
    if (currentToken != nullptr) {
        CloseHandle(currentToken);
    }
    CloseHandle(process);
    return sameUser;
}

bool IsExplorerClient(DWORD pid)
{
    const std::wstring imagePath = GetProcessImagePath(pid);
    if (imagePath.empty()) {
        return false;
    }
    wchar_t windowsDirectory[MAX_PATH] = {};
    if (GetWindowsDirectoryW(windowsDirectory, MAX_PATH) == 0) {
        return false;
    }
    const std::wstring expected = JoinPath(windowsDirectory, L"explorer.exe");
    return EqualsNoCase(NormalizePath(imagePath), NormalizePath(expected));
}

bool IsValidRequest(const IpcMessage& request, DWORD clientPid)
{
    if (!IsValidIpcMessage(request) || request.cmd != IpcCmd::UnlockRequest ||
        !SameUserAndSession(clientPid) || !IsExplorerClient(clientPid)) {
        return false;
    }
    DWORD dialogPid = 0;
    DWORD sourcePid = 0;
    const DWORD dialogThread = GetWindowThreadProcessId(request.dialog, &dialogPid);
    GetWindowThreadProcessId(request.source, &sourcePid);
    if (dialogThread == 0 || dialogPid != clientPid || sourcePid != clientPid ||
        GetParent(request.source) != request.dialog || !IsWindowVisible(request.source) ||
        !IsWindowEnabled(request.source)) {
        return false;
    }
    wchar_t dialogClass[128] = {};
    wchar_t sourceClass[128] = {};
    if (GetClassNameW(request.dialog, dialogClass, _countof(dialogClass)) == 0 ||
        GetClassNameW(request.source, sourceClass, _countof(sourceClass)) == 0 ||
        _wcsicmp(sourceClass, L"FUR.HookButton.v1") != 0) {
        return false;
    }
    if (request.kind == DialogKind::StatusWindow) {
        return _wcsicmp(dialogClass, L"OperationStatusWindow") == 0;
    }
    return _wcsicmp(dialogClass, L"#32770") == 0 && GetDlgItem(request.dialog, IDRETRY) != nullptr &&
           GetDlgItem(request.dialog, IDCANCEL) != nullptr;
}

bool CompleteOverlapped(HANDLE pipe, OVERLAPPED& operation, HANDLE stopEvent, DWORD timeout, DWORD& transferred)
{
    const HANDLE waits[] = {stopEvent, operation.hEvent};
    const DWORD wait = WaitForMultipleObjects(2, waits, FALSE, timeout);
    if (wait != WAIT_OBJECT_0 + 1) {
        CancelIoEx(pipe, &operation);
        WaitForSingleObject(operation.hEvent, 500);
        return false;
    }
    return GetOverlappedResult(pipe, &operation, &transferred, FALSE) != FALSE;
}

}

IpcServer::~IpcServer()
{
    Stop();
}

bool IpcServer::Start(UnlockService& service)
{
    if (running_) {
        return true;
    }
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    readyEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (stopEvent_ == nullptr || readyEvent_ == nullptr) {
        if (stopEvent_ != nullptr) {
            CloseHandle(stopEvent_);
            stopEvent_ = nullptr;
        }
        if (readyEvent_ != nullptr) {
            CloseHandle(readyEvent_);
            readyEvent_ = nullptr;
        }
        return false;
    }
    service_ = &service;
    running_ = true;
    try {
        thread_ = std::thread(&IpcServer::ThreadMain, this);
    } catch (...) {
        running_ = false;
        CloseHandle(stopEvent_);
        CloseHandle(readyEvent_);
        stopEvent_ = nullptr;
        readyEvent_ = nullptr;
        service_ = nullptr;
        return false;
    }
    const bool ready = WaitForSingleObject(readyEvent_, 3000) == WAIT_OBJECT_0;
    if (!ready) {
        Stop();
    }
    return ready;
}

void IpcServer::Stop()
{
    if (!running_ && !thread_.joinable()) {
        return;
    }
    running_ = false;
    if (stopEvent_ != nullptr) {
        SetEvent(stopEvent_);
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    if (stopEvent_ != nullptr) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    if (readyEvent_ != nullptr) {
        CloseHandle(readyEvent_);
        readyEvent_ = nullptr;
    }
    service_ = nullptr;
}

void IpcServer::ThreadMain()
{
    const std::wstring name = PipeName();
    while (running_) {
        PSECURITY_DESCRIPTOR descriptor = CreatePipeSecurity();
        if (descriptor == nullptr) {
            WaitForSingleObject(stopEvent_, 250);
            continue;
        }
        SECURITY_ATTRIBUTES security = {};
        security.nLength = sizeof(security);
        security.lpSecurityDescriptor = descriptor;
        HANDLE pipe = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                       PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT |
                                           PIPE_REJECT_REMOTE_CLIENTS,
                                       1, sizeof(IpcMessage), sizeof(BOOL), 1000, &security);
        LocalFree(descriptor);
        if (pipe == INVALID_HANDLE_VALUE) {
            WaitForSingleObject(stopEvent_, 250);
            continue;
        }
        SetEvent(readyEvent_);
        HANDLE connectEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (connectEvent == nullptr) {
            CloseHandle(pipe);
            WaitForSingleObject(stopEvent_, 100);
            continue;
        }
        OVERLAPPED connectOperation = {};
        connectOperation.hEvent = connectEvent;
        const BOOL connected = ConnectNamedPipe(pipe, &connectOperation);
        DWORD error = connected ? ERROR_SUCCESS : GetLastError();
        if (error == ERROR_PIPE_CONNECTED) {
            SetEvent(connectEvent);
        } else if (error == ERROR_IO_PENDING) {
            const HANDLE waits[] = {stopEvent_, connectEvent};
            const DWORD wait = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            if (wait != WAIT_OBJECT_0 + 1) {
                CancelIoEx(pipe, &connectOperation);
                WaitForSingleObject(connectEvent, 500);
                CloseHandle(connectEvent);
                CloseHandle(pipe);
                break;
            }
            DWORD ignored = 0;
            if (!GetOverlappedResult(pipe, &connectOperation, &ignored, FALSE)) {
                CloseHandle(connectEvent);
                CloseHandle(pipe);
                continue;
            }
        } else if (error != ERROR_SUCCESS) {
            CloseHandle(connectEvent);
            CloseHandle(pipe);
            continue;
        }
        CloseHandle(connectEvent);

        DWORD clientPid = 0;
        IpcMessage request = {};
        HANDLE readEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (readEvent != nullptr && GetNamedPipeClientProcessId(pipe, &clientPid) &&
            SameUserAndSession(clientPid) && IsExplorerClient(clientPid)) {
            OVERLAPPED readOperation = {};
            readOperation.hEvent = readEvent;
            DWORD bytesRead = 0;
            const BOOL read = ReadFile(pipe, &request, sizeof(request), &bytesRead, &readOperation);
            bool readOk = read != FALSE;
            if (!readOk && GetLastError() == ERROR_IO_PENDING) {
                readOk = CompleteOverlapped(pipe, readOperation, stopEvent_, 2000, bytesRead);
            }
            const BOOL accepted = readOk && bytesRead == sizeof(request) && IsValidRequest(request, clientPid) &&
                                  service_ != nullptr && service_->Submit(request.kind, request.dialog, clientPid);
            HANDLE writeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (writeEvent != nullptr) {
                OVERLAPPED writeOperation = {};
                writeOperation.hEvent = writeEvent;
                DWORD written = 0;
                const BOOL write = WriteFile(pipe, &accepted, sizeof(accepted), &written, &writeOperation);
                DWORD writeError = write ? ERROR_SUCCESS : GetLastError();
                if (writeError == ERROR_IO_PENDING) {
                    CompleteOverlapped(pipe, writeOperation, stopEvent_, 1000, written);
                }
                CloseHandle(writeEvent);
            }
        }
        if (readEvent != nullptr) {
            CloseHandle(readEvent);
        }
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}

}
