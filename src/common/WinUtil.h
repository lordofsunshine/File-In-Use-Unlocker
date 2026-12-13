#pragma once

#include <windows.h>
#include <string>

namespace fur {

std::wstring ExeDirectory();
std::wstring ExePath();
std::wstring AppDataDirectory();
std::wstring JoinPath(const std::wstring& left, const std::wstring& right);
std::wstring FileNameOf(const std::wstring& path);
std::wstring DirectoryOf(const std::wstring& path);
std::wstring FormatWin32Error(DWORD code);
std::wstring Trim(const std::wstring& value);
std::wstring ToLower(const std::wstring& value);
bool EqualsNoCase(const std::wstring& left, const std::wstring& right);
bool ContainsNoCase(const std::wstring& haystack, const std::wstring& needle);
bool ContainsWholeWordNoCase(const std::wstring& haystack, const std::wstring& word);
bool PathIsUnder(const std::wstring& path, const std::wstring& root);
std::wstring NormalizePath(std::wstring path);
std::wstring RegGetStringValue(HKEY root, const wchar_t* subKey, const wchar_t* name);
std::wstring FormatNumber(long long value);
std::wstring ToWide(long long value);

}
