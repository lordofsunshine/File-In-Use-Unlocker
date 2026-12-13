#include "HookController.h"

#include "../common/Ipc.h"
#include "../common/Log.h"
#include "../common/WinUtil.h"

namespace fur {

HookController::~HookController()
{
    Unload();
}

bool HookController::Load(std::wstring& error)
{
    if (module_ != nullptr) {
        return true;
    }
    const std::wstring path = JoinPath(ExeDirectory(), kHookDllName);
    module_ = LoadLibraryW(path.c_str());
    if (module_ == nullptr) {
        error = L"LoadLibrary failed for the hook library: " + FormatWin32Error(GetLastError());
        LogWrite(LogLevel::Error, L"%s", error.c_str());
        return false;
    }
    install_ = reinterpret_cast<HookProc>(GetProcAddress(module_, "InstallHook"));
    uninstall_ = reinterpret_cast<HookProc>(GetProcAddress(module_, "UninstallHook"));
    installed_ = reinterpret_cast<HookProc>(GetProcAddress(module_, "IsHookInstalled"));
    version_ = reinterpret_cast<VersionProc>(GetProcAddress(module_, "HookVersion"));
    if (install_ == nullptr || uninstall_ == nullptr || installed_ == nullptr || version_ == nullptr ||
        version_() != 0x00010001) {
        error = L"The hook library does not export the required functions";
        LogWrite(LogLevel::Error, L"%s", error.c_str());
        FreeLibrary(module_);
        module_ = nullptr;
        install_ = nullptr;
        uninstall_ = nullptr;
        installed_ = nullptr;
        version_ = nullptr;
        return false;
    }
    LogWrite(LogLevel::Info, L"Hook library loaded");
    return true;
}

bool HookController::Install(std::wstring& error)
{
    if (module_ == nullptr && !Load(error)) {
        return false;
    }
    if (!install_()) {
        error = L"SetWindowsHookEx failed: " + FormatWin32Error(GetLastError());
        LogWrite(LogLevel::Error, L"%s", error.c_str());
        return false;
    }
    LogWrite(LogLevel::Info, L"Dialog hook installed");
    return true;
}

bool HookController::Uninstall()
{
    if (module_ == nullptr || uninstall_ == nullptr) {
        return true;
    }
    if (!uninstall_()) {
        LogWrite(LogLevel::Warn, L"Dialog hook could not be fully removed");
        return false;
    }
    LogWrite(LogLevel::Info, L"Dialog hook removed");
    return true;
}

void HookController::Unload()
{
    if (module_ == nullptr || !Uninstall()) {
        return;
    }
    FreeLibrary(module_);
    module_ = nullptr;
    install_ = nullptr;
    uninstall_ = nullptr;
    installed_ = nullptr;
    version_ = nullptr;
}

bool HookController::IsInstalled() const
{
    return module_ != nullptr && installed_ != nullptr && installed_();
}

}
