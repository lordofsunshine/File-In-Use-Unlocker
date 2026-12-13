#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <shellapi.h>

#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int)
{
    (void)commandLine;
    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    std::wstring path;
    if (arguments != nullptr && argumentCount > 1) {
        path = arguments[1];
    }
    if (arguments != nullptr) {
        LocalFree(arguments);
    }
    if (path.empty()) {
        return 2;
    }
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        MessageBoxW(nullptr, path.c_str(), L"Mock Blocker: cannot open", MB_OK | MB_ICONERROR);
        return 3;
    }
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (stop != nullptr) {
        WaitForSingleObject(stop, 900000);
        CloseHandle(stop);
    } else {
        Sleep(900000);
    }
    CloseHandle(file);
    return 0;
}
