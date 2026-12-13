#include "Settings.h"

#include "WinUtil.h"

#include <windows.h>
#include <vector>

namespace fur {

namespace {

const wchar_t kSection[] = L"Main";

std::wstring ReadString(const std::wstring& path, const wchar_t* key, const wchar_t* fallback)
{
    wchar_t buffer[512] = {};
    GetPrivateProfileStringW(kSection, key, fallback, buffer, 512, path.c_str());
    return buffer;
}

int ReadInt(const std::wstring& path, const wchar_t* key, int fallback)
{
    return static_cast<int>(GetPrivateProfileIntW(kSection, key, fallback, path.c_str()));
}

bool WriteString(const std::wstring& path, const wchar_t* key, const std::wstring& value)
{
    return WritePrivateProfileStringW(kSection, key, value.c_str(), path.c_str()) != FALSE;
}

bool WriteBool(const std::wstring& path, const wchar_t* key, bool value)
{
    return WriteString(path, key, value ? L"1" : L"0");
}

bool ReadBool(const std::wstring& path, const wchar_t* key, bool fallback)
{
    return ReadInt(path, key, fallback ? 1 : 0) != 0;
}

int Clamp(int value, int low, int high)
{
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

}

SettingsStore::SettingsStore()
{
    path_ = JoinPath(AppDataDirectory(), L"settings.ini");
}

std::wstring SettingsStore::Path() const
{
    return path_;
}

bool SettingsStore::Exists() const
{
    return GetFileAttributesW(path_.c_str()) != INVALID_FILE_ATTRIBUTES;
}

Settings SettingsStore::Load() const
{
    Settings settings;
    settings.enabled = ReadBool(path_, L"Enabled", settings.enabled);
    settings.autoStart = ReadBool(path_, L"AutoStart", settings.autoStart);
    settings.requireConfirmation = ReadBool(path_, L"RequireConfirmation", settings.requireConfirmation);
    settings.allowForceTerminate = ReadBool(path_, L"AllowForceTerminate", settings.allowForceTerminate);
    settings.notifications = ReadBool(path_, L"Notifications", settings.notifications);
    settings.verboseLog = ReadBool(path_, L"VerboseLog", settings.verboseLog);
    settings.waitTimeoutMs = ReadInt(path_, L"WaitTimeoutMs", settings.waitTimeoutMs);
    settings.gracefulTimeoutMs = ReadInt(path_, L"GracefulTimeoutMs", settings.gracefulTimeoutMs);
    settings.maxRetries = ReadInt(path_, L"MaxRetries", settings.maxRetries);
    settings.language = ReadString(path_, L"Language", settings.language.c_str());
    Sanitize(settings);
    return settings;
}

bool SettingsStore::Save(const Settings& settings) const
{
    Settings value = settings;
    Sanitize(value);
    const std::wstring temporary = path_ + L".tmp." + ToWide(GetCurrentProcessId());
    DeleteFileW(temporary.c_str());
    bool ok = true;
    ok = WriteBool(temporary, L"Enabled", value.enabled) && ok;
    ok = WriteBool(temporary, L"AutoStart", value.autoStart) && ok;
    ok = WriteBool(temporary, L"RequireConfirmation", value.requireConfirmation) && ok;
    ok = WriteBool(temporary, L"AllowForceTerminate", value.allowForceTerminate) && ok;
    ok = WriteBool(temporary, L"Notifications", value.notifications) && ok;
    ok = WriteBool(temporary, L"VerboseLog", value.verboseLog) && ok;
    ok = WriteString(temporary, L"WaitTimeoutMs", ToWide(value.waitTimeoutMs)) && ok;
    ok = WriteString(temporary, L"GracefulTimeoutMs", ToWide(value.gracefulTimeoutMs)) && ok;
    ok = WriteString(temporary, L"MaxRetries", ToWide(value.maxRetries)) && ok;
    ok = WriteString(temporary, L"Language", value.language) && ok;
    if (!ok) {
        DeleteFileW(temporary.c_str());
        return false;
    }
    if (GetFileAttributesW(temporary.c_str()) == INVALID_FILE_ATTRIBUTES) {
        DeleteFileW(temporary.c_str());
        return false;
    }
    if (!MoveFileExW(temporary.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        return false;
    }
    const DWORD attributes = GetFileAttributesW(path_.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

void Sanitize(Settings& settings)
{
    settings.waitTimeoutMs = Clamp(settings.waitTimeoutMs, 1000, 600000);
    settings.gracefulTimeoutMs = Clamp(settings.gracefulTimeoutMs, 500, 30000);
    settings.maxRetries = Clamp(settings.maxRetries, 0, 1);
    if (EqualsNoCase(settings.language, L"auto")) {
        settings.language = L"auto";
    } else if (EqualsNoCase(settings.language, L"en")) {
        settings.language = L"en";
    } else if (EqualsNoCase(settings.language, L"ru")) {
        settings.language = L"ru";
    } else {
        settings.language = L"auto";
    }
}

}
