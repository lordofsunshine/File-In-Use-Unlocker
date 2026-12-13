#include "ShellSelection.h"

#include "Log.h"
#include "WinUtil.h"

#include <windows.h>
#include <exdisp.h>
#include <shlobj.h>
#include <shldisp.h>
#include <shlwapi.h>

#include <algorithm>

namespace fur {

namespace {

template <typename T>
struct Com {
    T* value = nullptr;
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com()
    {
        if (value != nullptr) {
            value->Release();
        }
    }
    T** operator&() { return &value; }
    T* operator->() { return value; }
    explicit operator bool() const { return value != nullptr; }
};

bool AddFromDispatch(IDispatch* dispatch, ExplorerState& state)
{
    if (dispatch == nullptr) {
        return false;
    }
    Com<IWebBrowser2> browser;
    if (FAILED(dispatch->QueryInterface(IID_PPV_ARGS(&browser))) || !browser) {
        return false;
    }
    bool added = false;
    Com<IDispatch> document;
    if (SUCCEEDED(browser->get_Document(&document)) && document) {
        Com<IShellFolderViewDual> view;
        if (SUCCEEDED(document->QueryInterface(IID_PPV_ARGS(&view))) && view) {
            Com<FolderItems> items;
            if (SUCCEEDED(view->SelectedItems(&items)) && items) {
                long count = 0;
                items->get_Count(&count);
                if (count > 2000) {
                    state.truncated = true;
                }
                for (long index = 0; index < count && index < 2000 && state.selected.size() < 2000; ++index) {
                    VARIANT itemIndex;
                    VariantInit(&itemIndex);
                    itemIndex.vt = VT_I4;
                    itemIndex.lVal = index;
                    Com<FolderItem> item;
                    if (SUCCEEDED(items->Item(itemIndex, &item)) && item) {
                        BSTR itemPath = nullptr;
                        if (SUCCEEDED(item->get_Path(&itemPath)) && itemPath != nullptr) {
                            std::wstring value(itemPath, SysStringLen(itemPath));
                            if (!value.empty()) {
                                state.selected.push_back(value);
                                added = true;
                            }
                            SysFreeString(itemPath);
                        }
                    }
                }
                if (state.selected.size() >= 2000 && count > 0) {
                    state.truncated = true;
                }
            }
        }
    }
    return added;
}

bool TextMatchesName(const std::wstring& text, const std::wstring& fileName)
{
    if (text.empty() || fileName.empty()) {
        return false;
    }
    if (EqualsNoCase(text, fileName)) {
        return true;
    }
    const size_t dot = fileName.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) {
        return EqualsNoCase(text, fileName.substr(0, dot));
    }
    return false;
}

bool CollectFiles(const std::wstring& root, std::vector<std::wstring>& files, size_t limit, ULONGLONG deadline)
{
    const DWORD attributes = GetFileAttributesW(root.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        if (files.size() >= limit || GetTickCount64() >= deadline) {
            return false;
        }
        files.push_back(root);
        return true;
    }
    std::vector<std::wstring> pending{root};
    bool complete = true;
    while (!pending.empty()) {
        if (files.size() >= limit || GetTickCount64() >= deadline) {
            complete = false;
            break;
        }
        const std::wstring directory = pending.back();
        pending.pop_back();
        WIN32_FIND_DATAW data = {};
        HANDLE search = FindFirstFileW((directory + L"\\*").c_str(), &data);
        if (search == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_NO_MORE_FILES) {
                complete = false;
            }
            continue;
        }
        bool exhausted = false;
        do {
            if (files.size() >= limit || GetTickCount64() >= deadline) {
                complete = false;
                break;
            }
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) {
                continue;
            }
            const std::wstring full = directory + L"\\" + data.cFileName;
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                if ((data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
                    pending.push_back(full);
                }
            } else {
                files.push_back(NormalizePath(full));
            }
        } while (FindNextFileW(search, &data));
        const DWORD enumerationError = GetLastError();
        exhausted = enumerationError == ERROR_NO_MORE_FILES;
        FindClose(search);
        if (!exhausted && complete) {
            complete = false;
        }
        if (!complete) {
            break;
        }
    }
    return complete;
}

}

bool CollectExplorerState(ExplorerState& state)
{
    Com<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&windows))) || !windows) {
        LogWrite(LogLevel::Warn, L"ShellWindows is not available");
        return false;
    }
    long count = 0;
    windows->get_Count(&count);
    if (count > 100) {
        state.truncated = true;
    }
    for (long index = 0; index < count && index < 100 && state.selected.size() < 2000; ++index) {
        VARIANT itemIndex;
        VariantInit(&itemIndex);
        itemIndex.vt = VT_I4;
        itemIndex.lVal = index;
        Com<IDispatch> dispatch;
        if (SUCCEEDED(windows->Item(itemIndex, &dispatch)) && dispatch) {
            AddFromDispatch(dispatch.value, state);
        }
    }
    if (count > 100 || state.selected.size() >= 2000) {
        state.truncated = true;
    }
    VARIANT empty;
    VariantInit(&empty);
    long handle = 0;
    Com<IDispatch> desktop;
    if (state.selected.size() < 2000 &&
        SUCCEEDED(windows->FindWindowSW(&empty, &empty, SWC_DESKTOP, &handle, SWFO_NEEDDISPATCH, &desktop)) &&
        desktop) {
        AddFromDispatch(desktop.value, state);
    }
    std::sort(state.selected.begin(), state.selected.end());
    state.selected.erase(std::unique(state.selected.begin(), state.selected.end()), state.selected.end());
    return !state.selected.empty();
}

std::vector<std::wstring> ResolveTargets(const ExplorerState& state, const std::vector<std::wstring>& texts)
{
    std::vector<std::wstring> candidates;
    const ULONGLONG deadline = GetTickCount64() + 500;
    bool truncated = state.truncated;
    for (const std::wstring& path : state.selected) {
        if (candidates.size() >= 2000 || GetTickCount64() >= deadline) {
            truncated = true;
            break;
        }
        if (!CollectFiles(path, candidates, 2000, deadline)) {
            const DWORD attributes = GetFileAttributesW(path.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES) {
                LogWrite(LogLevel::Warn, L"selected path is not available during target collection");
            }
            truncated = true;
        }
    }
    if (truncated) {
        LogWrite(LogLevel::Warn, L"Explorer selection scan reached its time or item limit; some entries were skipped");
    }
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    std::vector<std::wstring> result;
    for (const std::wstring& text : texts) {
        std::wstring value = Trim(text);
        if (value.size() >= 2 && value.front() == L'"' && value.back() == L'"') {
            value = value.substr(1, value.size() - 2);
        }
        const std::wstring normalizedText = NormalizePath(value);
        if (normalizedText.find_first_of(L"\\/") != std::wstring::npos) {
            for (const std::wstring& candidate : candidates) {
                if (EqualsNoCase(candidate, normalizedText)) {
                    result.push_back(candidate);
                }
            }
            continue;
        }
        std::vector<std::wstring> matches;
        for (const std::wstring& candidate : candidates) {
            if (TextMatchesName(value, FileNameOf(candidate))) {
                matches.push_back(candidate);
            }
        }
        if (matches.size() == 1) {
            result.push_back(matches.front());
        }
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

}
