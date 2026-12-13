#include "WinUtil.h"

#include <shlobj.h>
#include <algorithm>
#include <cwctype>
#include <vector>

namespace fur {

namespace {

bool IsSeparator(wchar_t ch)
{
    return ch == L'\\' || ch == L'/';
}

}

std::wstring ExePath()
{
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return std::wstring();
        }
        if (length < buffer.size() - 1) {
            return std::wstring(buffer.data(), length);
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring ExeDirectory()
{
    return DirectoryOf(ExePath());
}

std::wstring AppDataDirectory()
{
    wchar_t path[MAX_PATH] = {};
    std::wstring base;
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path))) {
        base = path;
    } else {
        wchar_t temp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, temp);
        base = temp;
    }
    std::wstring result = JoinPath(base, L"FileUnlockRetry");
    CreateDirectoryW(result.c_str(), nullptr);
    return result;
}

std::wstring JoinPath(const std::wstring& left, const std::wstring& right)
{
    if (left.empty()) {
        return right;
    }
    if (right.empty()) {
        return left;
    }
    std::wstring result = left;
    if (!IsSeparator(result.back())) {
        result.push_back(L'\\');
    }
    size_t start = 0;
    while (start < right.size() && IsSeparator(right[start])) {
        ++start;
    }
    result.append(right.substr(start));
    return result;
}

std::wstring FileNameOf(const std::wstring& path)
{
    size_t pos = path.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return path;
    }
    return path.substr(pos + 1);
}

std::wstring DirectoryOf(const std::wstring& path)
{
    size_t pos = path.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return std::wstring();
    }
    if (pos == 2 && path.size() > 2 && path[1] == L':') {
        return path.substr(0, 3);
    }
    return path.substr(0, pos);
}

std::wstring FormatWin32Error(DWORD code)
{
    wchar_t* text = nullptr;
    DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                      FORMAT_MESSAGE_IGNORE_INSERTS,
                                  nullptr, code, 0, reinterpret_cast<wchar_t*>(&text), 0, nullptr);
    std::wstring result;
    if (length != 0 && text != nullptr) {
        result.assign(text, length);
        LocalFree(text);
        result = Trim(result);
    }
    if (result.empty()) {
        result = L"error " + ToWide(static_cast<long long>(code));
    }
    return result;
}

std::wstring Trim(const std::wstring& value)
{
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end && iswspace(value[begin])) {
        ++begin;
    }
    while (end > begin && iswspace(value[end - 1])) {
        --end;
    }
    return value.substr(begin, end - begin);
}

std::wstring ToLower(const std::wstring& value)
{
    std::wstring result = value;
    std::transform(result.begin(), result.end(), result.begin(),
                   [](wchar_t ch) { return static_cast<wchar_t>(towlower(ch)); });
    return result;
}

bool EqualsNoCase(const std::wstring& left, const std::wstring& right)
{
    if (left.size() != right.size()) {
        return false;
    }
    return _wcsicmp(left.c_str(), right.c_str()) == 0;
}

bool ContainsNoCase(const std::wstring& haystack, const std::wstring& needle)
{
    if (needle.empty() || haystack.size() < needle.size()) {
        return false;
    }
    return ToLower(haystack).find(ToLower(needle)) != std::wstring::npos;
}

bool ContainsWholeWordNoCase(const std::wstring& haystack, const std::wstring& word)
{
    if (word.empty()) {
        return false;
    }
    const std::wstring hay = ToLower(haystack);
    const std::wstring needle = ToLower(word);
    size_t pos = hay.find(needle);
    while (pos != std::wstring::npos) {
        const bool leftOk = pos == 0 || !iswalnum(hay[pos - 1]);
        const size_t after = pos + needle.size();
        const bool rightOk = after >= hay.size() || !iswalnum(hay[after]);
        if (leftOk && rightOk) {
            return true;
        }
        pos = hay.find(needle, pos + 1);
    }
    return false;
}

std::wstring NormalizePath(std::wstring path)
{
    if (path.rfind(L"\\\\?\\UNC\\", 0) == 0) {
        path = L"\\\\" + path.substr(8);
    } else if (path.rfind(L"\\\\?\\", 0) == 0) {
        path = path.substr(4);
    }
    while (path.size() > 3 && !path.empty() && IsSeparator(path.back())) {
        path.pop_back();
    }
    return path;
}

namespace {

std::wstring CanonicalPath(const std::wstring& input)
{
    if (input.empty()) {
        return std::wstring();
    }
    const DWORD required = GetFullPathNameW(input.c_str(), 0, nullptr, nullptr);
    std::wstring full;
    if (required != 0) {
        full.resize(required);
        const DWORD length = GetFullPathNameW(input.c_str(), required, full.data(), nullptr);
        if (length != 0 && length < required) {
            full.resize(length);
        } else {
            full.clear();
        }
    }
    if (full.empty()) {
        full = input;
    }
    HANDLE file = CreateFileW(full.c_str(), FILE_READ_ATTRIBUTES,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                              FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        std::vector<wchar_t> buffer(32768);
        const DWORD length = GetFinalPathNameByHandleW(file, buffer.data(), static_cast<DWORD>(buffer.size()),
                                                        FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (length != 0 && length < buffer.size()) {
            full.assign(buffer.data(), length);
        }
        CloseHandle(file);
    }
    return NormalizePath(full);
}

}

bool PathIsUnder(const std::wstring& path, const std::wstring& root)
{
    if (path.empty() || root.empty()) {
        return false;
    }
    const std::wstring a = ToLower(CanonicalPath(path));
    const std::wstring b = ToLower(CanonicalPath(root));
    if (a.empty() || b.empty() || a.size() < b.size() || a.compare(0, b.size(), b) != 0) {
        return false;
    }
    if (a.size() == b.size()) {
        return true;
    }
    return IsSeparator(b.back()) || IsSeparator(a[b.size()]);
}

std::wstring RegGetStringValue(HKEY root, const wchar_t* subKey, const wchar_t* name)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return std::wstring();
    }
    std::vector<wchar_t> buffer(512);
    for (;;) {
        DWORD size = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
        DWORD type = 0;
        const LONG status = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buffer.data()), &size);
        if (status == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
            RegCloseKey(key);
            size_t length = size / sizeof(wchar_t);
            while (length > 0 && buffer[length - 1] == L'\0') {
                --length;
            }
            std::wstring value(buffer.data(), length);
            if (type == REG_EXPAND_SZ && !value.empty()) {
                const DWORD required = ExpandEnvironmentStringsW(value.c_str(), nullptr, 0);
                if (required != 0) {
                    std::vector<wchar_t> expanded(required);
                    const DWORD written = ExpandEnvironmentStringsW(value.c_str(), expanded.data(), required);
                    if (written != 0 && written <= required) {
                        value.assign(expanded.data(), written - 1);
                    }
                }
            }
            return value;
        }
        if (status == ERROR_MORE_DATA) {
            buffer.resize(buffer.size() * 2);
            continue;
        }
        break;
    }
    RegCloseKey(key);
    return std::wstring();
}

std::wstring FormatNumber(long long value)
{
    return ToWide(value);
}

std::wstring ToWide(long long value)
{
    wchar_t buffer[32] = {};
    swprintf(buffer, 32, L"%lld", value);
    return buffer;
}

}
