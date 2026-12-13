#pragma once

#include "HookController.h"
#include "../common/Settings.h"

#include "../common/Ipc.h"
#include "../common/UiaUtil.h"

#include <windows.h>
#include <string>
#include <vector>
#include <mutex>
#include <atomic>

namespace fur {

class UnlockService;

inline constexpr UINT kRefreshSettingsMessage = WM_APP + 10;
inline constexpr UINT kRefreshJournalMessage = WM_APP + 12;

bool ActivateAppRuntimeContext(ULONG_PTR* cookie);
void DeactivateAppRuntimeContext(ULONG_PTR cookie);

class Application {
public:
    static Application& Get();

    int Run(HINSTANCE instance, int showCommand, bool startHidden);

    HINSTANCE Module() const { return instance_; }
    Settings GetSettings() const;
    SettingsStore& Store() { return store_; }
    HookController& Hooks() { return hooks_; }
    UnlockService& Service();

    HWND SettingsWindow() const { return settingsWindow_; }
    void SetSettingsWindow(HWND window) { settingsWindow_ = window; }

    void ApplySettings(const Settings& settings);
    void ShowSettings();
    void Quit();
    void Notify(const std::wstring& title, const std::wstring& text);
    void UpdateStatus();
    void OpenLogFolder();
    std::wstring DiagnosticsText();
    void AddJournal(const std::wstring& line);
    std::wstring ReadJournal();
    void HandleHookFailure(const std::wstring& error);

private:
    void CreateServerWindow();
    void ShowNotification(const std::wstring& title, const std::wstring& text);
    void CreateTrayIcon();
    void RemoveTrayIcon();
    void UpdateTrayTip();
    void OnServerMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void ShowTrayMenu(POINT point);
    static LRESULT CALLBACK ServerProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    HINSTANCE instance_ = nullptr;
    Settings settings_;
    mutable std::mutex settingsMutex_;
    SettingsStore store_;
    HookController hooks_;
    UnlockService* service_ = nullptr;
    HWND serverWindow_ = nullptr;
    HWND settingsWindow_ = nullptr;
    std::atomic<bool> trayAdded_{false};
    bool hookFailed_ = false;
    std::wstring hookError_;
};

void ShowSettingsDialog(Application& app, bool activate);

}
