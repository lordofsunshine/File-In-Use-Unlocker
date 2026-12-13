#include "common/ProcessUtils.h"
#include "common/Ipc.h"
#include "common/Settings.h"
#include "common/Strings.h"
#include "common/WinUtil.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void Check(bool condition, const char* name)
{
    ++g_checks;
    if (condition) {
        std::printf("  ok   %s\n", name);
    } else {
        std::printf("  FAIL %s\n", name);
        ++g_failures;
    }
}

void TestSettingsSanitize()
{
    fur::Settings settings;
    settings.waitTimeoutMs = 10;
    settings.gracefulTimeoutMs = 999999;
    settings.maxRetries = 99;
    settings.language = L"de";
    fur::Sanitize(settings);
    Check(settings.waitTimeoutMs == 1000, "wait timeout is clamped up");
    Check(settings.gracefulTimeoutMs == 30000, "graceful timeout is clamped down");
    Check(settings.maxRetries == 1, "automatic retry is limited to one press");
    Check(settings.language == L"auto", "unknown language falls back to system");
    Check(settings.enabled, "enabled is on by default");
    Check(settings.requireConfirmation, "confirmation is required by default");
    Check(!settings.allowForceTerminate, "forced termination is disabled by default");
}

void TestStringHelpers()
{
    Check(fur::Trim(L"  text \r\n") == L"text", "trim removes whitespace");
    Check(fur::EqualsNoCase(L"Explorer.exe", L"explorer.EXE"), "case insensitive compare");
    Check(fur::ContainsNoCase(L"Open in Notepad", L"notepad"), "contains ignores case");
    Check(fur::ContainsWholeWordNoCase(L"The file is open in Notepad.", L"Notepad"), "whole word match");
    Check(!fur::ContainsWholeWordNoCase(L"Anotepadthing", L"Notepad"), "no match inside a longer word");
    Check(fur::PathIsUnder(L"C:\\Data\\Sub\\file.txt", L"C:\\Data"), "path under root");
    Check(!fur::PathIsUnder(L"C:\\Data2\\file.txt", L"C:\\Data"), "sibling path is not under root");
    Check(!fur::PathIsUnder(L"C:\\Data\\file.txt", L""), "empty root is rejected");
    Check(fur::EqualsNoCase(fur::NormalizePath(L"\\\\?\\C:\\Data\\"), L"C:\\Data"), "path normalization");
    Check(fur::EqualsNoCase(fur::NormalizePath(L"\\\\?\\C:\\"), L"C:\\"), "extended root path normalization");
    Check(fur::FormatWin32Error(ERROR_ACCESS_DENIED) != L"", "error text is formatted");
}

void TestLocalization()
{
    const fur::Str all[] = {
        fur::Str::AppName,           fur::Str::BtnCloseAndRetry, fur::Str::ChkEnabled,
        fur::Str::ChkAutoStart,      fur::Str::ChkConfirm,       fur::Str::ChkForce,
        fur::Str::LblTimeout,        fur::Str::LblLanguage,      fur::Str::ConfirmTitle,
        fur::Str::ConfirmWarning,    fur::Str::NoBlockersText,   fur::Str::StillLockedText,
        fur::Str::AdminText,         fur::Str::DiagHook,         fur::Str::Details,
    };
    for (const fur::Str id : all) {
        fur::SetLanguage(L"en");
        Check(wcslen(fur::Text(id)) > 0, "english text exists");
        fur::SetLanguage(L"ru");
        Check(wcslen(fur::Text(id)) > 0, "russian text exists");
    }
    fur::SetLanguage(L"ru");
    Check(std::wstring(fur::Text(fur::Str::BtnCloseAndRetry)) == L"Закрыть процесс и повторить попытку",
          "russian button text is fixed");
    fur::SetLanguage(L"en");
    Check(std::wstring(fur::Text(fur::Str::BtnCloseAndRetry)) == L"Close Process and Retry",
          "english button text is fixed");
    fur::SetLanguage(L"auto");
    const std::wstring active = fur::ActiveLanguage();
    Check(active == L"en" || active == L"ru", "system language resolves to a supported language");
}

void TestIpcValidation()
{
    fur::IpcMessage message = {};
    message.size = sizeof(message);
    message.cmd = fur::IpcCmd::AddButtonClassic;
    message.kind = fur::DialogKind::ClassicDialog;
    fur::SetIpcText(message, L"Close Process and Retry");
    Check(fur::IsValidIpcMessage(message), "valid IPC message is accepted");

    message.cmd = static_cast<fur::IpcCmd>(999);
    Check(!fur::IsValidIpcMessage(message), "unknown IPC command is rejected");

    fur::IpcMessage unterminated = {};
    unterminated.size = sizeof(unterminated);
    unterminated.cmd = fur::IpcCmd::AddButtonClassic;
    unterminated.kind = fur::DialogKind::ClassicDialog;
    for (wchar_t& ch : unterminated.text) {
        ch = L'A';
    }
    Check(!fur::IsValidIpcMessage(unterminated), "unterminated IPC text is rejected");

    message = {};
    message.size = sizeof(message);
    message.cmd = fur::IpcCmd::UnlockRequest;
    message.kind = fur::DialogKind::StatusWindow;
    fur::SetIpcText(message, L"");
    Check(!fur::IsValidIpcMessage(message), "unlock request without window handles is rejected");
}

void TestFileLock()
{
    wchar_t tempPath[MAX_PATH] = {};
    wchar_t tempFile[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tempPath);
    GetTempFileNameW(tempPath, L"fur", 0, tempFile);
    Check(fur::IsPathUnlocked(tempFile), "free file is reported as unlocked");

    HANDLE handle = CreateFileW(tempFile, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    Check(handle != INVALID_HANDLE_VALUE, "test file can be locked");
    Check(!fur::IsPathUnlocked(tempFile), "locked file is reported as locked");

    std::vector<std::wstring> paths{tempFile};
    Check(!fur::WaitForUnlock(paths, 200), "wait for unlock reports a timeout");

    CloseHandle(handle);
    Check(fur::IsPathUnlocked(tempFile), "file is unlocked after the handle is closed");
    Check(fur::WaitForUnlock(paths, 1000), "wait for unlock succeeds after the close");

    DeleteFileW(tempFile);
}

void TestSafetyRules()
{
    Check(fur::IsProcessCritical(0), "idle process is treated as critical");
    Check(!fur::IsExplorerProcess(GetCurrentProcessId()), "current process is not explorer");
    Check(fur::GetProcessImagePath(GetCurrentProcessId()) != L"", "own image path is available");
    FILETIME creation = {};
    Check(fur::GetProcessCreationTime(GetCurrentProcessId(), creation), "own creation time is available");
}

}

int main()
{
    std::printf("file unlock retry tests\n");
    std::printf("settings\n");
    TestSettingsSanitize();
    std::printf("text helpers\n");
    TestStringHelpers();
    std::printf("localization\n");
    TestLocalization();
    std::printf("IPC validation\n");
    TestIpcValidation();
    std::printf("file lock\n");
    TestFileLock();
    std::printf("safety rules\n");
    TestSafetyRules();
    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
