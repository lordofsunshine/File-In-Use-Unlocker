#include "UnlockService.h"

#include "App.h"

#include "../common/Log.h"
#include "../common/ShellSelection.h"
#include "../common/Strings.h"
#include "../common/ThemeUtil.h"
#include "../common/UiaUtil.h"
#include "../common/WinUtil.h"

#include <commctrl.h>

#include <algorithm>
#include <chrono>
#include <objbase.h>
#include <string>
#include <memory>

namespace fur {

namespace {

const int kConfirmButtonId = 100;
const int kCancelButtonId = 101;

typedef HRESULT(WINAPI* TaskDialogIndirectFn)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);

TaskDialogIndirectFn TaskDialogFunction()
{
    static TaskDialogIndirectFn function = []() -> TaskDialogIndirectFn {
        HMODULE module = LoadLibraryW(L"comctl32.dll");
        if (module == nullptr) {
            return nullptr;
        }
        return reinterpret_cast<TaskDialogIndirectFn>(GetProcAddress(module, "TaskDialogIndirect"));
    }();
    return function;
}

struct HostSearch {
    DWORD pid;
    HWND found;
};

BOOL CALLBACK HostSearchProc(HWND window, LPARAM param)
{
    HostSearch* search = reinterpret_cast<HostSearch*>(param);
    wchar_t className[128] = {};
    if (GetClassNameW(window, className, 128) == 0) {
        return TRUE;
    }
    if (_wcsicmp(className, kHookHostClass) != 0) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == search->pid) {
        search->found = window;
        return FALSE;
    }
    return TRUE;
}

HWND FindHookHost(HWND dialog)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(dialog, &pid);
    if (pid == 0) {
        return nullptr;
    }
    HostSearch search = {pid, nullptr};
    EnumWindows(HostSearchProc, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

BOOL CALLBACK CloseWorkerDialogProc(HWND window, LPARAM)
{
    wchar_t className[64] = {};
    if (GetClassNameW(window, className, _countof(className)) > 0 && _wcsicmp(className, L"#32770") == 0) {
        PostMessageW(window, WM_CLOSE, 0, 0);
    }
    return TRUE;
}

bool SendButtonCommand(HWND dialog, IpcCmd command, DialogKind kind, int x, int y, int cx, int cy,
                       const std::wstring& text)
{
    const HWND host = FindHookHost(dialog);
    if (host == nullptr) {
        LogWrite(LogLevel::Warn, L"hook host window was not found for pid of dialog %p", dialog);
        return false;
    }
    IpcMessage message = {};
    message.size = sizeof(message);
    message.cmd = command;
    message.kind = kind;
    message.dialog = dialog;
    message.x = x;
    message.y = y;
    message.cx = cx;
    message.cy = cy;
    SetIpcText(message, text.c_str());
    const HWND sender = FindWindowW(kServerClass, nullptr);
    return SendIpc(host, message, sender);
}

bool AddButtonToStatusWindow(Automation& automation, HWND dialog, const std::wstring& text)
{
    RECT retry = {};
    if (!UiaFindRetryButton(automation, dialog, &retry)) {
        LogWrite(LogLevel::Warn, L"retry element was not found in dialog %p", dialog);
        return false;
    }
    const UINT dpi = DpiOfWindow(dialog);
    HFONT font = CreateUiFont(dpi);
    const SIZE measured = MeasureUiButton(dialog, text, dpi, font);
    DeleteObject(font);
    int height = retry.bottom - retry.top;
    if (height <= 0) {
        height = MulDiv(23, static_cast<int>(dpi), 96);
    }

    POINT anchor = {retry.left, retry.top};
    POINT retryEnd = {retry.right, retry.bottom};
    ScreenToClient(dialog, &anchor);
    ScreenToClient(dialog, &retryEnd);
    const int margin = MulDiv(8, static_cast<int>(dpi), 96);
    RECT client = {};
    GetClientRect(dialog, &client);

    const int minimumWidth = MulDiv(72, static_cast<int>(dpi), 96);
    const int availableWidth = anchor.x - margin * 2;
    if (availableWidth < minimumWidth) {
        return false;
    }
    const int finalWidth = std::min(std::max(static_cast<int>(measured.cx), minimumWidth), availableWidth);
    const int x = anchor.x - margin - finalWidth;
    if (x < 0 || x + finalWidth > retryEnd.x - margin) {
        return false;
    }
    LogWrite(LogLevel::Info, L"extra button rect: x %d, width %d, retry x %d, dialog width %d", x, finalWidth,
             anchor.x, client.right);
    return SendButtonCommand(dialog, IpcCmd::AddButtonAt, DialogKind::StatusWindow, x, anchor.y, finalWidth, height,
                             text);
}

std::wstring BuildBlockerDetails(const std::vector<Blocker>& blockers, const std::vector<std::wstring>& targets)
{
    std::wstring details;
    if (!targets.empty()) {
        details += Text(Str::PathsLabel);
        details += L"\r\n";
        for (size_t index = 0; index < targets.size() && index < 12; ++index) {
            details += L"    " + targets[index] + L"\r\n";
        }
        if (targets.size() > 12) {
            details += L"    ...\r\n";
        }
        details += L"\r\n";
    } else {
        details += Text(Str::NoPathsHint);
        details += L"\r\n\r\n";
    }
    for (const Blocker& blocker : blockers) {
        details += L"    " + blocker.name + L"  (PID " + ToWide(static_cast<long long>(blocker.pid)) + L")\r\n";
        if (!blocker.path.empty()) {
            details += L"        " + blocker.path + L"\r\n";
        }
        if (!blocker.canTerminate) {
            details += std::wstring(L"        ") + Text(Str::AdminHint) + L"\r\n";
        }
    }
    return details;
}

}

UnlockService::UnlockService() = default;

UnlockService::~UnlockService()
{
    Stop();
}

bool UnlockService::Start(Application& app)
{
    if (running_) {
        return true;
    }
    app_ = &app;
    running_ = true;
    try {
        thread_ = std::thread(&UnlockService::ThreadMain, this);
    } catch (...) {
        running_ = false;
        app_ = nullptr;
        LogWrite(LogLevel::Error, L"unlock worker thread could not be started");
        return false;
    }
    return true;
}

void UnlockService::Stop()
{
    {
        std::lock_guard<std::mutex> guard(mutex_);
        running_ = false;
        std::queue<Request> empty;
        queue_.swap(empty);
        submittedDialogs_.clear();
    }
    signal_.notify_all();
    const DWORD workerId = workerThreadId_.load();
    if (workerId != 0) {
        CoCancelCall(workerId, 0);
        EnumThreadWindows(workerId, CloseWorkerDialogProc, 0);
    }
    if (thread_.joinable()) {
        thread_.join();
    }
}

bool UnlockService::Submit(DialogKind kind, HWND dialog, DWORD clientPid)
{
    if (!running_ || !IsWindow(dialog) || clientPid == 0 ||
        (kind != DialogKind::StatusWindow && kind != DialogKind::ClassicDialog)) {
        return false;
    }
    DWORD dialogPid = 0;
    GetWindowThreadProcessId(dialog, &dialogPid);
    FILETIME clientCreationTime = {};
    if (dialogPid != clientPid || !GetProcessCreationTime(clientPid, clientCreationTime)) {
        return false;
    }
    wchar_t dialogClass[128] = {};
    if (GetClassNameW(dialog, dialogClass, _countof(dialogClass)) == 0 ||
        (kind == DialogKind::StatusWindow && _wcsicmp(dialogClass, L"OperationStatusWindow") != 0) ||
        (kind == DialogKind::ClassicDialog && (_wcsicmp(dialogClass, L"#32770") != 0 ||
                                               GetDlgItem(dialog, IDRETRY) == nullptr ||
                                               GetDlgItem(dialog, IDCANCEL) == nullptr))) {
        return false;
    }
    {
        std::lock_guard<std::mutex> guard(mutex_);
        if (!running_ || queue_.size() >= 16 || submittedDialogs_.find(dialog) != submittedDialogs_.end()) {
            return false;
        }
        Request request;
        request.kind = kind;
        request.dialog = dialog;
        request.clientPid = clientPid;
        request.clientCreationTime = clientCreationTime;
        queue_.push(request);
        submittedDialogs_.insert(dialog);
    }
    signal_.notify_one();
    return true;
}

void UnlockService::ThreadMain()
{
    workerThreadId_ = GetCurrentThreadId();
    ULONG_PTR activationCookie = 0;
    ActivateAppRuntimeContext(&activationCookie);
    automation_ = new Automation();
    for (;;) {
        Request request;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            signal_.wait_for(lock, std::chrono::milliseconds(1200),
                             [this] { return !running_ || !queue_.empty(); });
            if (!running_) {
                break;
            }
            if (queue_.empty()) {
                lock.unlock();
                Housekeeping();
                continue;
            }
            request = queue_.front();
            queue_.pop();
        }
        Process(request);
        {
            std::lock_guard<std::mutex> guard(mutex_);
            submittedDialogs_.erase(request.dialog);
        }
        if (running_ && IsWindow(request.dialog)) {
            DWORD dialogPid = 0;
            GetWindowThreadProcessId(request.dialog, &dialogPid);
            FILETIME currentCreationTime = {};
            wchar_t dialogClass[128] = {};
            const bool sameInstance = dialogPid == request.clientPid &&
                                     GetProcessCreationTime(dialogPid, currentCreationTime) &&
                                     CompareFileTime(&currentCreationTime, &request.clientCreationTime) == 0;
            const bool sameDialog = GetClassNameW(request.dialog, dialogClass, _countof(dialogClass)) > 0 &&
                ((request.kind == DialogKind::StatusWindow &&
                  _wcsicmp(dialogClass, L"OperationStatusWindow") == 0) ||
                 (request.kind == DialogKind::ClassicDialog && _wcsicmp(dialogClass, L"#32770") == 0));
            if (sameInstance && sameDialog) {
                SendButtonCommand(request.dialog, IpcCmd::EnableButton, request.kind, 0, 0, 0, 0, L"");
            }
        }
        if (running_) {
            Housekeeping();
        }
    }
    delete automation_;
    automation_ = nullptr;
    DeactivateAppRuntimeContext(activationCookie);
    workerThreadId_ = 0;
}

void UnlockService::Housekeeping()
{
    if (automation_ == nullptr || app_ == nullptr) {
        return;
    }
    for (auto it = patched_.begin(); it != patched_.end();) {
        const bool sameInstance = IsPatchedDialogCurrent(*it);
        wchar_t buttonText[160] = {};
        DWORD_PTR copied = 0;
        const bool sameText = sameInstance &&
            SendMessageTimeoutW(it->button, WM_GETTEXT, _countof(buttonText), reinterpret_cast<LPARAM>(buttonText),
                                SMTO_ABORTIFHUNG | SMTO_BLOCK, 200, &copied) != 0 &&
            wcscmp(buttonText, Text(Str::BtnCloseAndRetry)) == 0;
        bool remove = !sameInstance || !sameText;
        if (sameInstance && it->kind == DialogKind::StatusWindow) {
            RECT rect = {};
            remove = !UiaFindRetryButton(*automation_, it->dialog, &rect);
        } else if (sameInstance) {
            remove = GetDlgItem(it->dialog, IDRETRY) == nullptr;
        }
        if (remove) {
            if (sameInstance) {
                SendButtonCommand(it->dialog, IpcCmd::RemoveButton, it->kind, 0, 0, 0, 0, L"");
            }
            it = patched_.erase(it);
            continue;
        }
        ++it;
    }
    if (!app_->GetSettings().enabled) {
        return;
    }
    const unsigned long long now = GetTickCount64();
    if (now < nextProbe_) {
        return;
    }
    nextProbe_ = now + 2000;

    auto isPatched = [this](HWND dialog) {
        for (const Patched& item : patched_) {
            if (item.dialog == dialog && IsPatchedDialogCurrent(item)) {
                return true;
            }
        }
        return false;
    };

    for (const UnlockDialogCandidate& candidate : FindUnlockDialogs()) {
        const HWND dialog = candidate.window;
        if (isPatched(dialog)) {
            continue;
        }
        if (candidate.statusWindow) {
            RECT rect = {};
            if (!UiaFindRetryButton(*automation_, dialog, &rect)) {
                continue;
            }
            if (FindHookHost(dialog) == nullptr) {
                LogWrite(LogLevel::Debug, L"hook host is not ready for dialog %p", dialog);
                continue;
            }
            if (AddButtonToStatusWindow(*automation_, dialog, Text(Str::BtnCloseAndRetry))) {
                TrackPatchedDialog(dialog, DialogKind::StatusWindow);
                LogWrite(LogLevel::Info, L"the extra button was added to status window %p", dialog);
            }
        } else {
            DWORD pid = 0;
            GetWindowThreadProcessId(dialog, &pid);
            if (pid == GetCurrentProcessId() || FindHookHost(dialog) == nullptr) {
                continue;
            }
            if (SendButtonCommand(dialog, IpcCmd::AddButtonClassic, DialogKind::ClassicDialog, 0, 0, 0, 0,
                                  Text(Str::BtnCloseAndRetry))) {
                TrackPatchedDialog(dialog, DialogKind::ClassicDialog);
                LogWrite(LogLevel::Info, L"the extra button was added to dialog %p", dialog);
            }
        }
    }
}

void UnlockService::TrackPatchedDialog(HWND dialog, DialogKind kind)
{
    DWORD pid = 0;
    FILETIME creationTime = {};
    if (!IsWindow(dialog)) {
        return;
    }
    GetWindowThreadProcessId(dialog, &pid);
    wchar_t dialogClass[128] = {};
    if (pid == 0 || !GetProcessCreationTime(pid, creationTime) ||
        GetClassNameW(dialog, dialogClass, _countof(dialogClass)) == 0 ||
        (kind == DialogKind::StatusWindow && _wcsicmp(dialogClass, L"OperationStatusWindow") != 0) ||
        (kind == DialogKind::ClassicDialog && _wcsicmp(dialogClass, L"#32770") != 0)) {
        return;
    }
    HWND button = FindWindowExW(dialog, nullptr, L"FUR.HookButton.v1", nullptr);
    if (button == nullptr) {
        return;
    }
    DWORD buttonPid = 0;
    GetWindowThreadProcessId(button, &buttonPid);
    if (buttonPid != pid || GetParent(button) != dialog) {
        return;
    }
    Patched patched;
    patched.dialog = dialog;
    patched.button = button;
    patched.kind = kind;
    patched.pid = pid;
    patched.creationTime = creationTime;
    patched_.push_back(patched);
}

bool UnlockService::IsPatchedDialogCurrent(const Patched& patched) const
{
    if (!IsWindow(patched.dialog) || !IsWindow(patched.button) || GetParent(patched.button) != patched.dialog) {
        return false;
    }
    wchar_t dialogClass[128] = {};
    wchar_t buttonClass[64] = {};
    if (GetClassNameW(patched.dialog, dialogClass, _countof(dialogClass)) == 0 ||
        GetClassNameW(patched.button, buttonClass, _countof(buttonClass)) == 0 ||
        _wcsicmp(buttonClass, L"FUR.HookButton.v1") != 0 ||
        (patched.kind == DialogKind::StatusWindow && _wcsicmp(dialogClass, L"OperationStatusWindow") != 0) ||
        (patched.kind == DialogKind::ClassicDialog && _wcsicmp(dialogClass, L"#32770") != 0)) {
        return false;
    }
    DWORD pid = 0;
    DWORD buttonPid = 0;
    GetWindowThreadProcessId(patched.dialog, &pid);
    GetWindowThreadProcessId(patched.button, &buttonPid);
    FILETIME creationTime = {};
    return pid == patched.pid && buttonPid == patched.pid && GetProcessCreationTime(pid, creationTime) &&
           CompareFileTime(&creationTime, &patched.creationTime) == 0;
}

void UnlockService::ShowMessage(HWND owner, const wchar_t* instruction, const wchar_t* content, bool warning)
{
    TASKDIALOGCONFIG config = {};
    config.cbSize = sizeof(config);
    config.hwndParent = IsWindow(owner) ? owner : nullptr;
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT;
    config.pszWindowTitle = Text(Str::AppName);
    config.pszMainIcon = warning ? TD_WARNING_ICON : TD_INFORMATION_ICON;
    config.pszMainInstruction = instruction;
    config.pszContent = content;
    config.dwCommonButtons = TDCBF_OK_BUTTON;
    int pressed = 0;
    TaskDialogIndirectFn function = TaskDialogFunction();
    if (function == nullptr || FAILED(function(&config, &pressed, nullptr, nullptr))) {
        MessageBoxW(IsWindow(owner) ? owner : nullptr, content, instruction,
                    MB_OK | (warning ? MB_ICONWARNING : MB_ICONINFORMATION));
    }
}

bool UnlockService::AskForceTermination(HWND owner, const Blocker& blocker)
{
    std::wstring warning = Text(Str::ForceConfirmWarning);
    warning += L"\r\n\r\n" + blocker.name + L" (PID " +
               ToWide(static_cast<long long>(blocker.pid)) + L")";
    const int result = MessageBoxW(IsWindow(owner) ? owner : nullptr, warning.c_str(), Text(Str::ConfirmTitle),
                                   MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_SETFOREGROUND);
    return result == IDYES;
}

bool UnlockService::AskConfirmation(HWND owner, const std::vector<Blocker>& blockers, const std::wstring& details)
{
    std::wstring content = Text(Str::ConfirmIntro);
    content += L"\r\n\r\n";
    for (const Blocker& blocker : blockers) {
        content += L"\u2022 " + blocker.name + L"   (PID " + ToWide(static_cast<long long>(blocker.pid)) + L")";
        if (!blocker.canTerminate) {
            content += L" - ";
            content += Text(Str::AdminHint);
        }
        content += L"\r\n";
    }
    content += L"\r\n";
    content += Text(Str::ConfirmWarning);

    TASKDIALOG_BUTTON buttons[2] = {};
    buttons[0].nButtonID = kConfirmButtonId;
    buttons[0].pszButtonText = Text(Str::BtnCloseAndRetry);
    buttons[1].nButtonID = kCancelButtonId;
    buttons[1].pszButtonText = Text(Str::BtnClose);

    TASKDIALOGCONFIG config = {};
    config.cbSize = sizeof(config);
    config.hwndParent = IsWindow(owner) ? owner : nullptr;
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    config.pszWindowTitle = Text(Str::AppName);
    config.pszMainIcon = TD_WARNING_ICON;
    config.pszMainInstruction = Text(Str::ConfirmTitle);
    config.pszContent = content.c_str();
    config.cButtons = 2;
    config.pButtons = buttons;
    config.nDefaultButton = kConfirmButtonId;
    config.pszExpandedInformation = details.c_str();
    config.pszExpandedControlText = Text(Str::Details);

    int pressed = 0;
    TaskDialogIndirectFn function = TaskDialogFunction();
    if (function == nullptr) {
        const int answer = MessageBoxW(IsWindow(owner) ? owner : nullptr, content.c_str(), config.pszWindowTitle,
                                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        return answer == IDYES;
    }
    const HRESULT status = function(&config, &pressed, nullptr, nullptr);
    if (FAILED(status)) {
        LogWrite(LogLevel::Warn, L"TaskDialogIndirect failed, continuing without confirmation");
        return true;
    }
    return pressed == kConfirmButtonId;
}

void UnlockService::Process(const Request& request)
{
    if (app_ == nullptr || automation_ == nullptr) {
        return;
    }
    Application& app = *app_;
    if (!IsWindow(request.dialog)) {
        return;
    }
    DWORD dialogPid = 0;
    GetWindowThreadProcessId(request.dialog, &dialogPid);
    FILETIME currentCreationTime = {};
    if (dialogPid != request.clientPid || !GetProcessCreationTime(dialogPid, currentCreationTime) ||
        CompareFileTime(&currentCreationTime, &request.clientCreationTime) != 0) {
        return;
    }
    wchar_t dialogClass[128] = {};
    if (GetClassNameW(request.dialog, dialogClass, _countof(dialogClass)) == 0 ||
        (request.kind == DialogKind::StatusWindow && _wcsicmp(dialogClass, L"OperationStatusWindow") != 0) ||
        (request.kind == DialogKind::ClassicDialog && (_wcsicmp(dialogClass, L"#32770") != 0 ||
                                                       GetDlgItem(request.dialog, IDRETRY) == nullptr ||
                                                       GetDlgItem(request.dialog, IDCANCEL) == nullptr))) {
        return;
    }
    const Settings settings = app.GetSettings();

    LogWrite(LogLevel::Info, L"unlock request for dialog %p, kind %d", request.dialog,
             static_cast<int>(request.kind));
    app.AddJournal(Text(Str::JournalRequest));

    std::vector<std::wstring> texts;
    if (request.kind == DialogKind::StatusWindow) {
        UiaCollectPanelTexts(*automation_, request.dialog, texts);
    }
    if (texts.empty()) {
        texts = CollectControlTexts(request.dialog);
    }

    for (const std::wstring& text : texts) {
        LogWrite(LogLevel::Debug, L"dialog text length: %zu", text.size());
    }

    ExplorerState explorerState;
    CollectExplorerState(explorerState);
    const std::vector<std::wstring> targets = ResolveTargets(explorerState, texts);
    LogWrite(LogLevel::Info, L"%zu dialog texts, %zu target items", texts.size(), targets.size());

    std::vector<Blocker> blockers = FindBlockersWithRestartManager(targets);

    if (blockers.empty()) {
        LogWrite(LogLevel::Info, L"no blockers found");
        app.AddJournal(Text(Str::JournalNothing));
        ShowMessage(request.dialog, Text(Str::NoBlockersTitle), Text(Str::NoBlockersText), false);
        return;
    }

    const std::wstring details = BuildBlockerDetails(blockers, targets);
    if (settings.requireConfirmation && !AskConfirmation(request.dialog, blockers, details)) {
        LogWrite(LogLevel::Info, L"the user cancelled the close request");
        return;
    }

    bool adminNeeded = false;
    bool closedAny = false;
    for (const Blocker& blocker : blockers) {
        if (!running_) {
            return;
        }
        bool exited = false;
        RequestGracefulClose(blocker.pid, blocker.creationTime, settings.gracefulTimeoutMs, exited, &running_);
        if (!running_) {
            return;
        }
        if (!exited && settings.allowForceTerminate && blocker.canTerminate && running_ &&
            AskForceTermination(request.dialog, blocker)) {
            if (!running_) {
                return;
            }
            exited = TerminateProcessById(blocker.pid, blocker.creationTime, 3000);
        }
        if (!exited && !blocker.canTerminate) {
            adminNeeded = true;
        }
        if (exited) {
            closedAny = true;
            app.AddJournal(std::wstring(Text(Str::JournalClosed)) + L": " + blocker.name + L" (PID " +
                           ToWide(static_cast<long long>(blocker.pid)) + L")");
        } else {
            LogWrite(LogLevel::Warn, L"process %lu was not closed", blocker.pid);
        }
    }

    bool released = true;
    if (!targets.empty()) {
        released = WaitForUnlock(targets, settings.waitTimeoutMs, &running_);
        LogWrite(LogLevel::Info, L"items released after closing: %d", released ? 1 : 0);
    } else {
        Sleep(600);
    }

    if (!running_) {
        return;
    }
    if (!closedAny && adminNeeded) {
        ShowMessage(request.dialog, Text(Str::AdminTitle), Text(Str::AdminText), true);
        return;
    }
    if (!closedAny && !released && !targets.empty()) {
        ShowMessage(request.dialog, Text(Str::StillLockedTitle), Text(Str::StillLockedText), true);
        return;
    }
    if (!closedAny && targets.empty()) {
        ShowMessage(request.dialog, Text(Str::NoBlockersTitle), Text(Str::NoBlockersText), true);
        return;
    }

    bool retried = false;
    if (settings.maxRetries > 0 && released) {
        if (request.kind == DialogKind::StatusWindow) {
            retried = UiaPressRetry(*automation_, request.dialog);
            if (!retried) {
                retried = PressClassicRetry(request.dialog);
            }
        } else {
            retried = PressClassicRetry(request.dialog);
        }
    }
    if (retried) {
        app.AddJournal(Text(Str::JournalRetried));
    }

    if (!released && !targets.empty()) {
        ShowMessage(request.dialog, Text(Str::StillLockedTitle), Text(Str::StillLockedText), true);
        app.Notify(Text(Str::StillLockedTitle), Text(Str::StillLockedText));
    } else if (retried) {
        app.Notify(Text(Str::AppName), Text(Str::DoneText));
    }

    for (int elapsed = 0; elapsed < 900 && running_; elapsed += 50) {
        Sleep(50);
    }
    if (running_ && IsWindow(request.dialog) && request.kind == DialogKind::StatusWindow) {
        RECT rect = {};
        if (UiaFindRetryButton(*automation_, request.dialog, &rect)) {
            SendButtonCommand(request.dialog, IpcCmd::RemoveButton, request.kind, 0, 0, 0, 0, L"");
            for (auto it = patched_.begin(); it != patched_.end(); ++it) {
                if (it->dialog == request.dialog) {
                    patched_.erase(it);
                    break;
                }
            }
            if (AddButtonToStatusWindow(*automation_, request.dialog, Text(Str::BtnCloseAndRetry))) {
                TrackPatchedDialog(request.dialog, request.kind);
            }
        }
    }
}

}
