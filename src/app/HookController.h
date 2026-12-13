#pragma once

#include <windows.h>
#include <string>

namespace fur {

class HookController {
public:
    HookController() = default;
    ~HookController();
    HookController(const HookController&) = delete;
    HookController& operator=(const HookController&) = delete;

    bool Load(std::wstring& error);
    bool Install(std::wstring& error);
    bool Uninstall();
    void Unload();
    bool IsInstalled() const;
    bool IsLoaded() const { return module_ != nullptr; }

private:
    typedef BOOL(WINAPI* HookProc)();
    typedef ULONG(WINAPI* VersionProc)();

    HMODULE module_ = nullptr;
    HookProc install_ = nullptr;
    HookProc uninstall_ = nullptr;
    HookProc installed_ = nullptr;
    VersionProc version_ = nullptr;
};

}
