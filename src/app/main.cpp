#include "App.h"
#include "Autostart.h"
#include "UnlockService.h"
#include "IpcServer.h"

#include "../common/Log.h"
#include "../common/Strings.h"
#include "../common/WinUtil.h"

#include <shellapi.h>
#include <winternl.h>

#include <cwchar>
#include <vector>
#include <string>
#include <memory>

using namespace fur;

namespace {

const wchar_t kInstanceMutex[] = L"Local\\FileUnlockRetry.Instance.v1";
const int kDpiAwarenessPerMonitorV2 = -4;
const int kManifestResourceId = 2;
const int kProcessDpiAwarenessPerMonitor = 2;
const UINT kNotifyMessage = WM_APP + 13;
const UINT kTaskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");
HANDLE g_activationContext = INVALID_HANDLE_VALUE;
ULONG_PTR g_activationCookie = 0;

struct NotificationRequest {
    std::wstring title;
    std::wstring text;
};

void EnableRuntimeFeatures()
{
    typedef BOOL(WINAPI * SetDpiContextFn)(HANDLE);
    typedef HRESULT(WINAPI * SetDpiAwarenessFn)(int);
    SetDpiContextFn setContext = reinterpret_cast<SetDpiContextFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"));
    if (setContext != nullptr) {
        setContext(reinterpret_cast<HANDLE>(static_cast<LONG_PTR>(kDpiAwarenessPerMonitorV2)));
    } else {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        if (shcore != nullptr) {
            SetDpiAwarenessFn setAwareness = reinterpret_cast<SetDpiAwarenessFn>(
                GetProcAddress(shcore, "SetProcessDpiAwareness"));
            if (setAwareness != nullptr) {
                setAwareness(kProcessDpiAwarenessPerMonitor);
            }
        }
    }

    ACTCTXW context = {};
    context.cbSize = sizeof(context);
    context.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_HMODULE_VALID;
    context.lpResourceName = MAKEINTRESOURCEW(kManifestResourceId);
    context.hModule = GetModuleHandleW(nullptr);
    g_activationContext = CreateActCtxW(&context);
    if (g_activationContext != INVALID_HANDLE_VALUE) {
        if (!ActivateActCtx(g_activationContext, &g_activationCookie)) {
            ReleaseActCtx(g_activationContext);
            g_activationContext = INVALID_HANDLE_VALUE;
            g_activationCookie = 0;
        }
    }
}

void DisableRuntimeFeatures()
{
    if (g_activationCookie != 0) {
        DeactivateActCtx(0, g_activationCookie);
        g_activationCookie = 0;
    }
    if (g_activationContext != INVALID_HANDLE_VALUE) {
        ReleaseActCtx(g_activationContext);
        g_activationContext = INVALID_HANDLE_VALUE;
    }
}
const UINT kTrayMessage = WM_APP + 2;
const UINT kShowSettingsMessage = WM_APP + 3;
const UINT kMenuOpen = 40001;
const UINT kMenuToggle = 40002;
const UINT kMenuExit = 40003;
const UINT kTrayIconId = 1;

std::wstring WindowsVersionText()
{
    typedef LONG(WINAPI* RtlGetVersionFn)(PRTL_OSVERSIONINFOW);
    RtlGetVersionFn getVersion = reinterpret_cast<RtlGetVersionFn>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    RTL_OSVERSIONINFOW info = {};
    info.dwOSVersionInfoSize = sizeof(info);
    if (getVersion != nullptr && getVersion(&info) == 0) {
        wchar_t buffer[128] = {};
        swprintf(buffer, 128, L"%lu.%lu.%lu", info.dwMajorVersion, info.dwMinorVersion, info.dwBuildNumber);
        return buffer;
    }
    return L"unknown";
}

std::vector<std::wstring> CommandLineArguments()
{
    std::vector<std::wstring> arguments;
    int count = 0;
    LPWSTR* list = CommandLineToArgvW(GetCommandLineW(), &count);
    if (list == nullptr) {
        return arguments;
    }
    for (int index = 1; index < count; ++index) {
        arguments.emplace_back(list[index]);
    }
    LocalFree(list);
    return arguments;
}

bool StopRunningInstance()
{
    const HWND existing = FindWindowW(kServerClass, nullptr);
    if (existing == nullptr) {
        return true;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(existing, &pid);
    PostMessageW(existing, WM_CLOSE, 0, 0);
    if (pid == 0) {
        return true;
    }
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    const DWORD result = WaitForSingleObject(process, 5000);
    CloseHandle(process);
    return result == WAIT_OBJECT_0;
}

std::wstring ArchitectureText()
{
    SYSTEM_INFO info = {};
    GetNativeSystemInfo(&info);
    switch (info.wProcessorArchitecture) {
    case PROCESSOR_ARCHITECTURE_AMD64:
        return L"x64";
    case PROCESSOR_ARCHITECTURE_ARM64:
        return L"ARM64";
    case PROCESSOR_ARCHITECTURE_INTEL:
        return L"x86";
    default:
        return L"other";
    }
}

}

namespace fur {

bool ActivateAppRuntimeContext(ULONG_PTR* cookie)
{
    if (cookie == nullptr || g_activationContext == INVALID_HANDLE_VALUE) {
        return false;
    }
    *cookie = 0;
    return ActivateActCtx(g_activationContext, cookie) != FALSE;
}

void DeactivateAppRuntimeContext(ULONG_PTR cookie)
{
    if (cookie != 0) {
        DeactivateActCtx(0, cookie);
    }
}

}

Application& Application::Get()
{
    static Application instance;
    return instance;
}

UnlockService& Application::Service()
{
    if (service_ == nullptr) {
        service_ = new UnlockService();
    }
    return *service_;
}

int Application::Run(HINSTANCE instance, int showCommand, bool startHidden)
{
    (void)showCommand;
    instance_ = instance;
    settings_ = store_.Load();
    settings_.autoStart = IsAutoStartEnabled();
    SetLanguage(settings_.language);
    LogInit(AppDataDirectory(), settings_.verboseLog);
    LogWrite(LogLevel::Info, L"application started, language %s", ActiveLanguage().c_str());

    CreateServerWindow();
    if (serverWindow_ == nullptr) {
        LogWrite(LogLevel::Error, L"server window was not created");
        LogShutdown();
        return 1;
    }
    if (!Service().Start(*this)) {
        delete service_;
        service_ = nullptr;
        DestroyWindow(serverWindow_);
        serverWindow_ = nullptr;
        LogShutdown();
        return 1;
    }
    IpcServer ipcServer;
    if (!ipcServer.Start(Service())) {
        LogWrite(LogLevel::Error, L"authenticated IPC server could not be started");
        Service().Stop();
        delete service_;
        service_ = nullptr;
        if (serverWindow_ != nullptr) {
            DestroyWindow(serverWindow_);
            serverWindow_ = nullptr;
        }
        LogShutdown();
        return 1;
    }
    if (settings_.enabled) {
        std::wstring error;
        if (!hooks_.Install(error)) {
            HandleHookFailure(error);
        }
    }
    CreateTrayIcon();
    if (!startHidden) {
        ShowSettings();
    }

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (settingsWindow_ != nullptr && IsWindow(settingsWindow_) &&
            IsDialogMessageW(settingsWindow_, &message)) {
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    ipcServer.Stop();
    Service().Stop();
    delete service_;
    service_ = nullptr;
    hooks_.Unload();
    RemoveTrayIcon();
    LogWrite(LogLevel::Info, L"application stopped");
    LogShutdown();
    return 0;
}

void Application::CreateServerWindow()
{
    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = ServerProc;
    windowClass.hInstance = instance_;
    windowClass.lpszClassName = kServerClass;
    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return;
    }
    serverWindow_ = CreateWindowExW(WS_EX_TOOLWINDOW, kServerClass, L"", WS_POPUP, 0, 0, 0, 0,
                                    nullptr, nullptr, instance_, nullptr);
}

LRESULT CALLBACK Application::ServerProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    Application& app = Application::Get();
    if (message == kTaskbarCreatedMessage) {
        app.trayAdded_ = false;
        app.CreateTrayIcon();
        return 0;
    }
    switch (message) {
    case WM_COPYDATA:
        return FALSE;
    case WM_CLOSE:
        app.Quit();
        return 0;
    case kTrayMessage:
        switch (LOWORD(lParam)) {
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
            app.ShowSettings();
            return 0;
        case WM_RBUTTONUP: {
            POINT point = {};
            GetCursorPos(&point);
            app.ShowTrayMenu(point);
            return 0;
        }
        default:
            return 0;
        }
    case kShowSettingsMessage:
        app.ShowSettings();
        return 0;
    case kRefreshJournalMessage:
        if (app.settingsWindow_ != nullptr && IsWindow(app.settingsWindow_)) {
            PostMessageW(app.settingsWindow_, kRefreshJournalMessage, 0, 0);
        }
        return 0;
    case kNotifyMessage: {
        std::unique_ptr<NotificationRequest> request(reinterpret_cast<NotificationRequest*>(lParam));
        if (request) {
            app.ShowNotification(request->title, request->text);
        }
        return 0;
    }
    case WM_ENDSESSION:
        if (wParam != FALSE) {
            app.Quit();
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void Application::CreateTrayIcon()
{
    if (serverWindow_ == nullptr) {
        return;
    }
    NOTIFYICONDATAW data = {};
    data.cbSize = sizeof(data);
    data.hWnd = serverWindow_;
    data.uID = kTrayIconId;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = kTrayMessage;
    data.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(101));
    if (data.hIcon == nullptr) {
        data.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    }
    wcsncpy(data.szTip, Text(Str::AppName), 127);
    trayAdded_ = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
    UpdateTrayTip();
    if (!settings_.enabled) {
        Notify(Text(Str::AppName), Text(Str::StatusInactive));
    }
}

void Application::RemoveTrayIcon()
{
    if (!trayAdded_ || serverWindow_ == nullptr) {
        return;
    }
    NOTIFYICONDATAW data = {};
    data.cbSize = sizeof(data);
    data.hWnd = serverWindow_;
    data.uID = kTrayIconId;
    Shell_NotifyIconW(NIM_DELETE, &data);
    trayAdded_ = false;
}

void Application::UpdateTrayTip()
{
    if (!trayAdded_) {
        return;
    }
    NOTIFYICONDATAW data = {};
    data.cbSize = sizeof(data);
    data.hWnd = serverWindow_;
    data.uID = kTrayIconId;
    data.uFlags = NIF_TIP;
    wcsncpy(data.szTip, settings_.enabled ? Text(Str::StatusActive) : Text(Str::StatusInactive), 127);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void Application::ShowTrayMenu(POINT point)
{
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    AppendMenuW(menu, MF_STRING, kMenuOpen, Text(Str::TrayOpen));
    AppendMenuW(menu, MF_STRING | (settings_.enabled ? MF_CHECKED : 0), kMenuToggle,
                settings_.enabled ? Text(Str::TrayEnabled) : Text(Str::TrayDisabled));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, Text(Str::TrayExit));
    SetForegroundWindow(serverWindow_);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, point.x, point.y, 0,
                                        serverWindow_, nullptr);
    PostMessageW(serverWindow_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (command == kMenuOpen) {
        ShowSettings();
    } else if (command == kMenuToggle) {
        Settings updated = settings_;
        updated.enabled = !updated.enabled;
        ApplySettings(updated);
    } else if (command == kMenuExit) {
        Quit();
    }
}

void Application::ShowSettings()
{
    ShowSettingsDialog(*this, true);
}

void Application::Quit()
{
    if (settingsWindow_ != nullptr && IsWindow(settingsWindow_)) {
        DestroyWindow(settingsWindow_);
        settingsWindow_ = nullptr;
    }
    PostQuitMessage(0);
}

Settings Application::GetSettings() const
{
    std::lock_guard<std::mutex> guard(settingsMutex_);
    return settings_;
}

void Application::ApplySettings(const Settings& settings)
{
    Settings updated = settings;
    Sanitize(updated);
    const Settings previous = GetSettings();
    bool autoStartApplied = false;
    if (previous.autoStart != updated.autoStart) {
        std::string error;
        if (!ApplyAutoStart(updated.autoStart, &error)) {
            LogWrite(LogLevel::Warn, L"autostart setting could not be applied: %hs", error.c_str());
            updated.autoStart = previous.autoStart;
        } else {
            autoStartApplied = true;
        }
    }
    if (!store_.Save(updated)) {
        if (autoStartApplied) {
            std::string error;
            ApplyAutoStart(previous.autoStart, &error);
        }
        LogWrite(LogLevel::Error, L"settings could not be saved");
        if (settingsWindow_ != nullptr && IsWindow(settingsWindow_)) {
            PostMessageW(settingsWindow_, kRefreshSettingsMessage, 0, 0);
        }
        return;
    }
    {
        std::lock_guard<std::mutex> guard(settingsMutex_);
        settings_ = updated;
    }
    if (previous.language != updated.language) {
        SetLanguage(updated.language);
    }
    if (previous.verboseLog != updated.verboseLog) {
        LogSetVerbose(updated.verboseLog);
    }
    if (previous.enabled != updated.enabled) {
        if (updated.enabled) {
            std::wstring error;
            if (!hooks_.Install(error)) {
                HandleHookFailure(error);
            } else {
                hookFailed_ = false;
                hookError_.clear();
            }
        } else if (!hooks_.Uninstall()) {
            hookFailed_ = true;
            hookError_ = L"The dialog hook could not be fully removed";
            LogWrite(LogLevel::Error, L"%s", hookError_.c_str());
            Notify(Text(Str::ErrorTitle), hookError_);
        } else {
            hookFailed_ = false;
            hookError_.clear();
        }
    }
    UpdateTrayTip();
    if (settingsWindow_ != nullptr && IsWindow(settingsWindow_)) {
        PostMessageW(settingsWindow_, kRefreshSettingsMessage, 0, 0);
    }
    LogWrite(LogLevel::Info, L"settings applied, enabled=%d, timeout=%d", updated.enabled ? 1 : 0,
             updated.waitTimeoutMs);
}

void Application::HandleHookFailure(const std::wstring& error)
{
    hookFailed_ = true;
    hookError_ = error;
    LogWrite(LogLevel::Error, L"hook failure: %s", error.c_str());
    Notify(Text(Str::ErrorTitle), Text(Str::HookErrorText));
}

void Application::Notify(const std::wstring& title, const std::wstring& text)
{
    const Settings settings = GetSettings();
    if (!trayAdded_ || !settings.notifications || text.empty() || serverWindow_ == nullptr) {
        return;
    }
    NotificationRequest* request = new NotificationRequest{title, text};
    if (!PostMessageW(serverWindow_, kNotifyMessage, 0, reinterpret_cast<LPARAM>(request))) {
        delete request;
    }
}

void Application::ShowNotification(const std::wstring& title, const std::wstring& text)
{
    if (!trayAdded_ || text.empty() || serverWindow_ == nullptr) {
        return;
    }
    NOTIFYICONDATAW data = {};
    data.cbSize = sizeof(data);
    data.hWnd = serverWindow_;
    data.uID = kTrayIconId;
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO;
    wcsncpy(data.szInfoTitle, title.c_str(), _countof(data.szInfoTitle) - 1);
    wcsncpy(data.szInfo, text.c_str(), _countof(data.szInfo) - 1);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void Application::AddJournal(const std::wstring& line)
{
    LogWrite(LogLevel::Info, L"%s", line.c_str());
    if (serverWindow_ != nullptr && IsWindow(serverWindow_)) {
        PostMessageW(serverWindow_, kRefreshJournalMessage, 0, 0);
    }
}

std::wstring Application::ReadJournal()
{
    const std::wstring path = LogFilePath();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                              0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return std::wstring();
    }
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(file, &size)) {
        CloseHandle(file);
        return std::wstring();
    }
    const long long limit = 48 * 1024;
    LARGE_INTEGER offset = {};
    offset.QuadPart = size.QuadPart > limit ? size.QuadPart - limit : 0;
    if (SetFilePointerEx(file, offset, nullptr, FILE_BEGIN) == 0) {
        CloseHandle(file);
        return std::wstring();
    }
    const DWORD toRead = static_cast<DWORD>(size.QuadPart - offset.QuadPart);
    std::vector<char> buffer(toRead);
    DWORD read = 0;
    const BOOL readOk = ReadFile(file, buffer.data(), toRead, &read, nullptr);
    CloseHandle(file);
    if (!readOk || read == 0) {
        return std::wstring();
    }
    size_t begin = 0;
    if (offset.QuadPart != 0) {
        while (begin < read && buffer[begin] != '\n') {
            ++begin;
        }
        if (begin < read) {
            ++begin;
        }
    }
    const char* utf8Data = buffer.data() + begin;
    const int utf8Length = static_cast<int>(read - begin);
    const int wideLength = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8Data, utf8Length, nullptr, 0);
    if (wideLength <= 0) {
        return std::wstring();
    }
    std::wstring text(static_cast<size_t>(wideLength), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8Data, utf8Length, text.data(), wideLength);
    return text;
}

std::wstring Application::DiagnosticsText()
{
    std::wstring text;
    text += std::wstring(Text(Str::DiagHook)) + L": " +
            (hooks_.IsInstalled() ? L"OK" : L"OFF") + L"\r\n";
    if (!hookError_.empty()) {
        text += L"    " + hookError_ + L"\r\n";
    }
    text += std::wstring(Text(Str::DiagOs)) + L": " + WindowsVersionText() + L"\r\n";
    text += std::wstring(Text(Str::DiagBuild)) + L": 1.0.0.0\r\n";
    text += std::wstring(Text(Str::DiagArch)) + L": " + ArchitectureText() + L"\r\n";
    {
        const std::vector<HWND> windows = FindStatusWindows();
        text += std::wstring(Text(Str::DiagDialogs)) + L": " + ToWide(static_cast<long long>(windows.size())) + L"\r\n";
    }
    text += std::wstring(Text(Str::DiagLogPath)) + L": " + LogFilePath() + L"\r\n";
    return text;
}

void Application::OpenLogFolder()
{
    ShellExecuteW(nullptr, L"open", LogDirectory().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void Application::UpdateStatus()
{
    if (settingsWindow_ != nullptr && IsWindow(settingsWindow_)) {
        PostMessageW(settingsWindow_, kRefreshSettingsMessage, 0, 0);
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    EnableRuntimeFeatures();
    const std::vector<std::wstring> arguments = CommandLineArguments();
    for (const std::wstring& argument : arguments) {
        if (_wcsicmp(argument.c_str(), L"--shutdown") == 0) {
            const bool stopped = StopRunningInstance();
            DisableRuntimeFeatures();
            return stopped ? 0 : 1;
        }
    }
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kInstanceMutex);
    if (mutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(kServerClass, nullptr);
        if (existing != nullptr) {
            PostMessageW(existing, kShowSettingsMessage, 0, 0);
        }
        CloseHandle(mutex);
        DisableRuntimeFeatures();
        return 0;
    }

    bool startHidden = false;
    for (const std::wstring& argument : arguments) {
        if (_wcsicmp(argument.c_str(), L"--tray") == 0) {
            startHidden = true;
            break;
        }
    }
    const int result = Application::Get().Run(instance, showCommand, startHidden);
    DisableRuntimeFeatures();
    if (mutex != nullptr) {
        CloseHandle(mutex);
    }
    return result;
}
