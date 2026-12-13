#include "Autostart.h"

#include "../common/Log.h"
#include "../common/WinUtil.h"

#include <windows.h>

namespace fur {

namespace {

const wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t kValueName[] = L"FileUnlockRetry";

}

bool ApplyAutoStart(bool enabled, std::string* errorText)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        if (errorText != nullptr) {
            *errorText = "run key";
        }
        return false;
    }
    bool ok = true;
    if (enabled) {
        const std::wstring command = L"\"" + ExePath() + L"\" --tray";
        ok = RegSetValueExW(key, kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                            static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    } else {
        const LONG status = RegDeleteValueW(key, kValueName);
        ok = status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
    }
    RegCloseKey(key);
    LogWrite(ok ? LogLevel::Info : LogLevel::Warn, L"Autostart set to %s", enabled ? L"on" : L"off");
    return ok;
}

bool IsAutoStartEnabled()
{
    return !RegGetStringValue(HKEY_CURRENT_USER, kRunKey, kValueName).empty();
}

}
