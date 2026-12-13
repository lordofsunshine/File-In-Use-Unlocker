#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "common/WinUtil.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <string>
#include <vector>

namespace {

const int kDialogId = 5000;
const int kRetryId = IDRETRY;

std::wstring TargetPath(PWSTR commandLine)
{
    int count = 0;
    LPWSTR* arguments = CommandLineToArgvW(commandLine, &count);
    if (arguments != nullptr) {
        std::wstring given;
        if (count > 1) {
            given = arguments[1];
        }
        LocalFree(arguments);
        if (!given.empty()) {
            return given;
        }
    }
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    return std::wstring(temp) + L"fur_mock_target.txt";
}

std::wstring LockerPath()
{
    return fur::JoinPath(fur::ExeDirectory(), L"mock_locker.exe");
}

bool StartLocker(const std::wstring& path)
{
    std::wstring command = L"\"" + LockerPath() + L"\" \"" + path + L"\"";
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    std::vector<wchar_t> buffer(command.begin(), command.end());
    buffer.push_back(0);
    if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void PrepareFile(const std::wstring& path)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        const char text[] = "locked test data";
        DWORD written = 0;
        WriteFile(file, text, sizeof(text) - 1, &written, nullptr);
        CloseHandle(file);
    }
}

INT_PTR CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_INITDIALOG:
        SetDlgItemTextW(dialog, 5001, L"The action can't be completed because the file is open in another program.");
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wParam) == kRetryId) {
            const std::wstring path = TargetPath(GetCommandLineW());
            if (DeleteFileW(path.c_str())) {
                EndDialog(dialog, IDOK);
            } else {
                MessageBoxW(dialog, L"Still locked.", L"Mock File In Use", MB_OK | MB_ICONWARNING);
                EndDialog(dialog, IDRETRY);
            }
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL) {
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        break;
    case WM_CLOSE:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int)
{
    InitCommonControls();
    const std::wstring path = TargetPath(commandLine);
    PrepareFile(path);
    if (!StartLocker(path)) {
        MessageBoxW(nullptr, L"mock_locker.exe was not found.", L"Mock File In Use", MB_OK | MB_ICONERROR);
        return 1;
    }
    Sleep(400);
    for (;;) {
        const INT_PTR result = DialogBoxParamW(instance, MAKEINTRESOURCEW(kDialogId), nullptr, DialogProc, 0);
        if (result != IDRETRY) {
            break;
        }
    }
    DeleteFileW(path.c_str());
    return 0;
}
