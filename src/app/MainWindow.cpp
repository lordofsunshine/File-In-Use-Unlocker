#include "App.h"
#include "resource.h"

#include "../common/Log.h"
#include "../common/Strings.h"
#include "../common/ThemeUtil.h"
#include "../common/WinUtil.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <string>
#include <vector>

namespace fur {

namespace {

struct DialogState {
    UINT dpi = 96;
    bool building = false;
};

RECT DialogUnits(HWND dialog, int x, int y, int width, int height)
{
    RECT rect = {x, y, x + width, y + height};
    MapDialogRect(dialog, &rect);
    return rect;
}

HFONT DialogFont(HWND dialog)
{
    return reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
}

HWND CreateControl(HWND dialog, const wchar_t* className, const wchar_t* text, DWORD style, int x, int y, int width,
                   int height, int id)
{
    const RECT rect = DialogUnits(dialog, x, y, width, height);
    HWND control = CreateWindowExW(0, className, text, WS_CHILD | WS_VISIBLE | style, rect.left, rect.top,
                                   rect.right - rect.left, rect.bottom - rect.top, dialog,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    if (control != nullptr) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(DialogFont(dialog)), TRUE);
    }
    return control;
}

void SetControlText(HWND dialog, int id, const wchar_t* text)
{
    HWND control = GetDlgItem(dialog, id);
    if (control != nullptr) {
        SetWindowTextW(control, text);
    }
}

void BuildControls(HWND dialog)
{
    CreateControl(dialog, L"BUTTON", L"", BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP, 8, 8, 284, 14, IDC_ENABLED);
    CreateControl(dialog, L"BUTTON", L"", BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP, 8, 24, 284, 12, IDC_AUTOSTART);
    CreateControl(dialog, L"BUTTON", L"", BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP, 8, 38, 284, 12, IDC_CONFIRM);
    CreateControl(dialog, L"BUTTON", L"", BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP, 8, 52, 284, 20, IDC_FORCE);
    CreateControl(dialog, L"BUTTON", L"", BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP, 8, 74, 284, 12,
                  IDC_NOTIFICATIONS);
    CreateControl(dialog, L"BUTTON", L"", BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP, 8, 88, 284, 12,
                  IDC_VERBOSE_LOG);
    CreateControl(dialog, L"BUTTON", L"", BS_AUTOCHECKBOX | BS_MULTILINE | WS_TABSTOP, 8, 102, 284, 12,
                  IDC_AUTO_RETRY);

    CreateControl(dialog, L"STATIC", L"", SS_LEFT, 8, 120, 160, 10, IDC_TIMEOUT_LABEL);
    CreateControl(dialog, L"EDIT", L"", ES_NUMBER | WS_BORDER | WS_TABSTOP, 172, 118, 60, 13, IDC_TIMEOUT);

    CreateControl(dialog, L"STATIC", L"", SS_LEFT, 8, 138, 160, 10, IDC_GRACEFUL_TIMEOUT_LABEL);
    CreateControl(dialog, L"EDIT", L"", ES_NUMBER | WS_BORDER | WS_TABSTOP, 172, 136, 60, 13,
                  IDC_GRACEFUL_TIMEOUT);

    CreateControl(dialog, L"STATIC", L"", SS_LEFT, 8, 156, 160, 10, IDC_LANGUAGE_LABEL);
    CreateControl(dialog, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 172, 154, 116, 80,
                  IDC_LANGUAGE);

    CreateControl(dialog, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 8, 174, 74, 15, IDC_DIAGNOSTICS);
    CreateControl(dialog, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 86, 174, 84, 15, IDC_OPEN_LOG);
    CreateControl(dialog, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 234, 174, 56, 15, IDC_CLOSE);

    CreateControl(dialog, L"BUTTON", L"", BS_GROUPBOX, 8, 198, 284, 112, IDC_JOURNAL_LABEL);
    CreateControl(dialog, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOSEL, 15, 212, 270,
                  94, IDC_JOURNAL);
    CreateControl(dialog, L"STATIC", L"", SS_LEFT | SS_PATHELLIPSIS, 8, 316, 284, 12, IDC_STATUS);
}

void UpdateTexts(HWND dialog)
{
    Application& app = Application::Get();
    SetWindowTextW(dialog, Text(Str::AppTitle));
    SetControlText(dialog, IDC_ENABLED, Text(Str::ChkEnabled));
    SetControlText(dialog, IDC_AUTOSTART, Text(Str::ChkAutoStart));
    SetControlText(dialog, IDC_CONFIRM, Text(Str::ChkConfirm));
    SetControlText(dialog, IDC_FORCE, Text(Str::ChkForce));
    SetControlText(dialog, IDC_NOTIFICATIONS, Text(Str::ChkNotifications));
    SetControlText(dialog, IDC_VERBOSE_LOG, Text(Str::ChkVerboseLog));
    SetControlText(dialog, IDC_AUTO_RETRY, Text(Str::ChkAutoRetry));
    SetControlText(dialog, IDC_TIMEOUT_LABEL, Text(Str::LblTimeout));
    SetControlText(dialog, IDC_GRACEFUL_TIMEOUT_LABEL, Text(Str::LblGracefulTimeout));
    SetControlText(dialog, IDC_LANGUAGE_LABEL, Text(Str::LblLanguage));
    SetControlText(dialog, IDC_DIAGNOSTICS, Text(Str::BtnDiagnostics));
    SetControlText(dialog, IDC_OPEN_LOG, Text(Str::BtnOpenLog));
    SetControlText(dialog, IDC_CLOSE, Text(Str::BtnClose));

    HWND language = GetDlgItem(dialog, IDC_LANGUAGE);
    if (language != nullptr) {
        const int selected = app.GetSettings().language == L"en" ? 1 : (app.GetSettings().language == L"ru" ? 2 : 0);
        SendMessageW(language, CB_RESETCONTENT, 0, 0);
        SendMessageW(language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text(Str::LangAuto)));
        SendMessageW(language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text(Str::LangEnglish)));
        SendMessageW(language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Text(Str::LangRussian)));
        SendMessageW(language, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
    }
    HWND journalLabel = GetDlgItem(dialog, IDC_JOURNAL_LABEL);
    if (journalLabel != nullptr) {
        SetWindowTextW(journalLabel, Text(Str::JournalTitle));
    }
}

void UpdateStates(HWND dialog)
{
    Application& app = Application::Get();
    const Settings settings = app.GetSettings();
    CheckDlgButton(dialog, IDC_ENABLED, settings.enabled ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_AUTOSTART, settings.autoStart ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_CONFIRM, settings.requireConfirmation ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_FORCE, settings.allowForceTerminate ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_NOTIFICATIONS, settings.notifications ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_VERBOSE_LOG, settings.verboseLog ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, IDC_AUTO_RETRY, settings.maxRetries > 0 ? BST_CHECKED : BST_UNCHECKED);
    if (GetFocus() != GetDlgItem(dialog, IDC_TIMEOUT)) {
        SetDlgItemInt(dialog, IDC_TIMEOUT, static_cast<UINT>(settings.waitTimeoutMs), FALSE);
    }
    if (GetFocus() != GetDlgItem(dialog, IDC_GRACEFUL_TIMEOUT)) {
        SetDlgItemInt(dialog, IDC_GRACEFUL_TIMEOUT, static_cast<UINT>(settings.gracefulTimeoutMs), FALSE);
    }

    std::wstring status;
    if (app.Hooks().IsInstalled()) {
        status = Text(Str::StatusActive);
    } else if (settings.enabled) {
        status = Text(Str::HookErrorText);
    } else {
        status = Text(Str::StatusInactive);
    }
    SetControlText(dialog, IDC_STATUS, status.c_str());
}

void RefreshJournal(HWND dialog)
{
    Application& app = Application::Get();
    const std::wstring text = app.ReadJournal();
    std::vector<std::wstring> lines;
    std::wstring current;
    for (wchar_t ch : text) {
        if (ch == L'\n') {
            lines.push_back(current);
            current.clear();
        } else if (ch != L'\r') {
            current.push_back(ch);
        }
    }
    if (!current.empty()) {
        lines.push_back(current);
    }
    const size_t limit = 200;
    const size_t start = lines.size() > limit ? lines.size() - limit : 0;
    HWND list = GetDlgItem(dialog, IDC_JOURNAL);
    if (list == nullptr) {
        return;
    }
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (size_t index = start; index < lines.size(); ++index) {
        SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lines[index].c_str()));
    }
    const int count = static_cast<int>(SendMessageW(list, LB_GETCOUNT, 0, 0));
    if (count > 0) {
        SendMessageW(list, LB_SETTOPINDEX, static_cast<WPARAM>(count - 1), 0);
    }
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
}

bool ApplyControlChange(HWND dialog, int id)
{
    Application& app = Application::Get();
    Settings settings = app.GetSettings();
    if (id == IDC_ENABLED) {
        settings.enabled = IsDlgButtonChecked(dialog, IDC_ENABLED) == BST_CHECKED;
    } else if (id == IDC_AUTOSTART) {
        settings.autoStart = IsDlgButtonChecked(dialog, IDC_AUTOSTART) == BST_CHECKED;
    } else if (id == IDC_CONFIRM) {
        settings.requireConfirmation = IsDlgButtonChecked(dialog, IDC_CONFIRM) == BST_CHECKED;
    } else if (id == IDC_FORCE) {
        settings.allowForceTerminate = IsDlgButtonChecked(dialog, IDC_FORCE) == BST_CHECKED;
    } else if (id == IDC_NOTIFICATIONS) {
        settings.notifications = IsDlgButtonChecked(dialog, IDC_NOTIFICATIONS) == BST_CHECKED;
    } else if (id == IDC_VERBOSE_LOG) {
        settings.verboseLog = IsDlgButtonChecked(dialog, IDC_VERBOSE_LOG) == BST_CHECKED;
    } else if (id == IDC_AUTO_RETRY) {
        settings.maxRetries = IsDlgButtonChecked(dialog, IDC_AUTO_RETRY) == BST_CHECKED ? 1 : 0;
    } else if (id == IDC_TIMEOUT || id == IDC_GRACEFUL_TIMEOUT) {
        BOOL translated = FALSE;
        const UINT timeout = GetDlgItemInt(dialog, id, &translated, FALSE);
        const bool graceful = id == IDC_GRACEFUL_TIMEOUT;
        const UINT minimum = graceful ? 500 : 1000;
        const UINT maximum = graceful ? 30000 : 600000;
        if (translated == FALSE || timeout < minimum || timeout > maximum) {
            const int previous = graceful ? settings.gracefulTimeoutMs : settings.waitTimeoutMs;
            SetDlgItemInt(dialog, id, static_cast<UINT>(previous), FALSE);
            MessageBoxW(dialog, Text(graceful ? Str::GracefulTimeoutInvalid : Str::TimeoutInvalid),
                        Text(Str::ErrorTitle), MB_OK | MB_ICONWARNING);
            return false;
        }
        if (graceful) {
            settings.gracefulTimeoutMs = static_cast<int>(timeout);
        } else {
            settings.waitTimeoutMs = static_cast<int>(timeout);
        }
    } else if (id == IDC_LANGUAGE) {
        HWND language = GetDlgItem(dialog, IDC_LANGUAGE);
        const int selected = language != nullptr ? static_cast<int>(SendMessageW(language, CB_GETCURSEL, 0, 0)) : 0;
        settings.language = selected == 1 ? L"en" : (selected == 2 ? L"ru" : L"auto");
    } else {
        return false;
    }
    app.ApplySettings(settings);
    return true;
}

void FlushTimeoutEdit(HWND dialog, int id)
{
    const bool graceful = id == IDC_GRACEFUL_TIMEOUT;
    KillTimer(dialog, graceful ? 2 : 1);
    const Settings settings = Application::Get().GetSettings();
    const int previous = graceful ? settings.gracefulTimeoutMs : settings.waitTimeoutMs;
    BOOL translated = FALSE;
    const UINT timeout = GetDlgItemInt(dialog, id, &translated, FALSE);
    const UINT minimum = graceful ? 500 : 1000;
    const UINT maximum = graceful ? 30000 : 600000;
    if (translated != FALSE && timeout >= minimum && timeout <= maximum) {
        if (static_cast<int>(timeout) != previous) {
            ApplyControlChange(dialog, id);
        }
    } else {
        SetDlgItemInt(dialog, id, static_cast<UINT>(previous), FALSE);
    }
}

void CenterOnCursorMonitor(HWND dialog)
{
    RECT window;
    if (!GetWindowRect(dialog, &window)) {
        return;
    }
    POINT cursor = {};
    GetCursorPos(&cursor);
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
        const int width = window.right - window.left;
        const int height = window.bottom - window.top;
        int x = info.rcWork.left + ((info.rcWork.right - info.rcWork.left) - width) / 2;
        int y = info.rcWork.top + ((info.rcWork.bottom - info.rcWork.top) - height) / 2;
        if (x < info.rcWork.left) {
            x = info.rcWork.left;
        }
        if (y < info.rcWork.top) {
            y = info.rcWork.top;
        }
        SetWindowPos(dialog, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

INT_PTR CALLBACK SettingsProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    Application& app = Application::Get();
    DialogState* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, GWLP_USERDATA));

    switch (message) {
    case WM_INITDIALOG: {
        state = new DialogState();
        state->dpi = DpiOfWindow(dialog);
        SetWindowLongPtrW(dialog, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        app.SetSettingsWindow(dialog);
        state->building = true;
        BuildControls(dialog);
        UpdateTexts(dialog);
        UpdateStates(dialog);
        RefreshJournal(dialog);
        state->building = false;

        RECT client = DialogUnits(dialog, 0, 0, 300, 344);
        RECT window = client;
        AdjustWindowRectEx(&window, static_cast<DWORD>(GetWindowLongPtrW(dialog, GWL_STYLE)), FALSE,
                           static_cast<DWORD>(GetWindowLongPtrW(dialog, GWL_EXSTYLE)));
        SetWindowPos(dialog, nullptr, 0, 0, window.right - window.left, window.bottom - window.top,
                     SWP_NOMOVE | SWP_NOZORDER);
        CenterOnCursorMonitor(dialog);
        return TRUE;
    }
    case kRefreshJournalMessage:
    case WM_APP + 11:
        RefreshJournal(dialog);
        return TRUE;
    case kRefreshSettingsMessage:
        if (state != nullptr && !state->building) {
            UpdateTexts(dialog);
            UpdateStates(dialog);
            RefreshJournal(dialog);
        }
        return TRUE;
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (state != nullptr && !state->building) {
            if ((id == IDC_ENABLED || id == IDC_AUTOSTART || id == IDC_CONFIRM || id == IDC_FORCE ||
                 id == IDC_NOTIFICATIONS || id == IDC_VERBOSE_LOG || id == IDC_AUTO_RETRY) && code == BN_CLICKED) {
                ApplyControlChange(dialog, id);
                return TRUE;
            }
            if ((id == IDC_TIMEOUT || id == IDC_GRACEFUL_TIMEOUT) && code == EN_CHANGE &&
                GetFocus() == GetDlgItem(dialog, id)) {
                SetTimer(dialog, id == IDC_TIMEOUT ? 1 : 2, 350, nullptr);
                return TRUE;
            }
            if ((id == IDC_TIMEOUT || id == IDC_GRACEFUL_TIMEOUT) && code == EN_KILLFOCUS) {
                KillTimer(dialog, id == IDC_TIMEOUT ? 1 : 2);
                ApplyControlChange(dialog, id);
                return TRUE;
            }
            if (id == IDC_LANGUAGE && code == CBN_SELCHANGE) {
                ApplyControlChange(dialog, id);
                UpdateTexts(dialog);
                return TRUE;
            }
        }
        if ((id == IDC_CLOSE || id == IDCANCEL) && code == BN_CLICKED) {
            DestroyWindow(dialog);
            return TRUE;
        }
        if (id == IDC_DIAGNOSTICS && code == BN_CLICKED) {
            const std::wstring report = app.DiagnosticsText();
            MessageBoxW(dialog, report.c_str(), Text(Str::DiagTitle), MB_OK | MB_ICONINFORMATION);
            return TRUE;
        }
        if (id == IDC_OPEN_LOG && code == BN_CLICKED) {
            app.OpenLogFolder();
            return TRUE;
        }
        return FALSE;
    }
    case WM_TIMER:
        if (wParam == 1 || wParam == 2) {
            KillTimer(dialog, static_cast<UINT_PTR>(wParam));
            if (state != nullptr && !state->building) {
                const int control = wParam == 1 ? IDC_TIMEOUT : IDC_GRACEFUL_TIMEOUT;
                BOOL translated = FALSE;
                const UINT timeout = GetDlgItemInt(dialog, control, &translated, FALSE);
                const Settings settings = app.GetSettings();
                const bool graceful = control == IDC_GRACEFUL_TIMEOUT;
                const UINT minimum = graceful ? 500 : 1000;
                const UINT maximum = graceful ? 30000 : 600000;
                const int current = graceful ? settings.gracefulTimeoutMs : settings.waitTimeoutMs;
                if (translated != FALSE && timeout >= minimum && timeout <= maximum &&
                    static_cast<int>(timeout) != current) {
                    ApplyControlChange(dialog, control);
                }
            }
            return TRUE;
        }
        break;
    case WM_CLOSE:
        KillTimer(dialog, 1);
        KillTimer(dialog, 2);
        DestroyWindow(dialog);
        return TRUE;
    case WM_DESTROY:
        KillTimer(dialog, 1);
        KillTimer(dialog, 2);
        app.SetSettingsWindow(nullptr);
        FlushTimeoutEdit(dialog, IDC_TIMEOUT);
        FlushTimeoutEdit(dialog, IDC_GRACEFUL_TIMEOUT);
        delete state;
        SetWindowLongPtrW(dialog, GWLP_USERDATA, 0);
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

}

void ShowSettingsDialog(Application& app, bool activate)
{
    HWND existing = app.SettingsWindow();
    if (existing != nullptr && IsWindow(existing)) {
        ShowWindow(existing, SW_RESTORE);
        SetForegroundWindow(existing);
        PostMessageW(existing, kRefreshSettingsMessage, 0, 0);
        return;
    }
    HWND dialog = CreateDialogParamW(app.Module(), MAKEINTRESOURCEW(IDD_SETTINGS), nullptr, SettingsProc, 0);
    if (dialog == nullptr) {
        LogWrite(LogLevel::Error, L"settings dialog was not created, %s", FormatWin32Error(GetLastError()).c_str());
        return;
    }
    ShowWindow(dialog, activate ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);
    if (activate) {
        SetForegroundWindow(dialog);
    }
}

}
