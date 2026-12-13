#include "../common/Ipc.h"
#include "../common/Log.h"
#include "../common/ThemeUtil.h"
#include "../common/WinUtil.h"

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <oleacc.h>
#include <sddl.h>

#include <algorithm>
#include <string>
#include <vector>
#include <memory>

using fur::DialogKind;
using fur::IpcCmd;
using fur::IpcMessage;
using fur::ReadIpc;
using fur::SendIpc;

namespace {

const wchar_t* const kServerClassLocal = fur::kServerClass;
const wchar_t* const kHostClassLocal = fur::kHookHostClass;

HINSTANCE g_instance = nullptr;
HHOOK g_hook = nullptr;
DWORD g_ownerPid = 0;
volatile LONG g_hostState = 0;
const wchar_t kButtonClass[] = L"FUR.HookButton.v1";
const wchar_t kDialogEntryProperty[] = L"FUR.HookButton.Entry.v1";
LONG g_entryToken = 0;

struct ButtonState {
    ~ButtonState()
    {
        if (font != nullptr) {
            DeleteObject(font);
        }
    }
    HFONT font = nullptr;
    UINT dpi = 96;
    bool hot = false;
    bool pressed = false;
    bool tracking = false;
    HWND dialog = nullptr;
    HWND button = nullptr;
    DialogKind kind = DialogKind::StatusWindow;
};

struct MovedControl {
    HWND window = nullptr;
    RECT rect = {};
};

struct Entry {
    HWND dialog = nullptr;
    HWND button = nullptr;
    DialogKind kind = DialogKind::StatusWindow;
    bool layoutChanged = false;
    HANDLE token = nullptr;
    int originalWindowWidth = 0;
    int originalWindowHeight = 0;
    std::vector<MovedControl> movedControls;
};

std::vector<Entry> g_entries;

bool IsEntryCurrent(const Entry& entry)
{
    return IsWindow(entry.dialog) && entry.token != nullptr &&
           GetPropW(entry.dialog, kDialogEntryProperty) == entry.token;
}

void RestoreDialogLayout(Entry& entry)
{
    const bool sameWindow = IsEntryCurrent(entry);
    if (sameWindow && entry.layoutChanged) {
        for (const MovedControl& control : entry.movedControls) {
            if (IsWindow(control.window)) {
                SetWindowPos(control.window, nullptr, control.rect.left, control.rect.top,
                             control.rect.right - control.rect.left, control.rect.bottom - control.rect.top,
                             SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            }
        }
        if (entry.originalWindowWidth > 0 && entry.originalWindowHeight > 0) {
            SetWindowPos(entry.dialog, nullptr, 0, 0, entry.originalWindowWidth, entry.originalWindowHeight,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        }
    }
    if (sameWindow) {
        RemovePropW(entry.dialog, kDialogEntryProperty);
    }
    entry.layoutChanged = false;
    entry.movedControls.clear();
}

bool IsTrustedServerWindow(HWND sender);
void NotifyServer(ButtonState* state);

bool IsSupportedButtonText(const wchar_t* text)
{
    return wcscmp(text, L"Close Process and Retry") == 0 ||
           wcscmp(text, L"Закрыть процесс и повторить попытку") == 0;
}

void PaintButton(HWND window, ButtonState* state)
{
    PAINTSTRUCT paint = {};
    HDC dc = BeginPaint(window, &paint);
    if (dc == nullptr) {
        return;
    }
    RECT client;
    GetClientRect(window, &client);
    if (client.right <= client.left || client.bottom <= client.top) {
        EndPaint(window, &paint);
        return;
    }
    const bool enabled = IsWindowEnabled(window) != FALSE;
    const int themeState = !enabled ? PBS_DISABLED : (state->pressed ? PBS_PRESSED : (state->hot ? PBS_HOT : PBS_NORMAL));
    wchar_t text[160] = {};
    GetWindowTextW(window, text, 160);

    HTHEME theme = OpenThemeData(window, L"BUTTON");
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ previousFont = SelectObject(dc, state->font);
    if (theme != nullptr) {
        DrawThemeBackground(theme, dc, BP_PUSHBUTTON, themeState, &client, nullptr);
        RECT textRect = client;
        const int side = MulDiv(6, static_cast<int>(state->dpi), 96);
        textRect.left += side;
        textRect.right -= side;
        DrawThemeText(theme, dc, BP_PUSHBUTTON, themeState, text, -1,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, 0, &textRect);
        CloseThemeData(theme);
    } else {
        UINT flags = DFCS_BUTTONPUSH;
        if (state->pressed) {
            flags |= DFCS_PUSHED;
        }
        if (!enabled) {
            flags |= DFCS_INACTIVE;
        }
        DrawFrameControl(dc, &client, DFC_BUTTON, flags);
        if (state->hot && enabled) {
            RECT border = client;
            InflateRect(&border, -1, -1);
            HBRUSH brush = CreateSolidBrush(GetSysColor(COLOR_HIGHLIGHT));
            FrameRect(dc, &border, brush);
            DeleteObject(brush);
        }
        RECT textRect = client;
        if (state->pressed) {
            OffsetRect(&textRect, 1, 1);
        }
        DrawTextW(dc, text, -1, &textRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    if (GetFocus() == window) {
        RECT focus = client;
        InflateRect(&focus, -MulDiv(3, static_cast<int>(state->dpi), 96), -MulDiv(3, static_cast<int>(state->dpi), 96));
        DrawFocusRect(dc, &focus);
    }
    SelectObject(dc, previousFont);
    EndPaint(window, &paint);
}

void SetHot(HWND window, ButtonState* state, bool hot)
{
    if (state->hot == hot) {
        return;
    }
    state->hot = hot;
    if (hot && !state->tracking) {
        TRACKMOUSEEVENT track = {};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = window;
        TrackMouseEvent(&track);
        state->tracking = true;
    }
    InvalidateRect(window, nullptr, FALSE);
}

LRESULT CALLBACK ButtonProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    ButtonState* state = reinterpret_cast<ButtonState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_NCCREATE: {
        CREATESTRUCTW* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* owner = reinterpret_cast<std::unique_ptr<ButtonState>*>(create->lpCreateParams);
        if (owner == nullptr || !*owner) {
            return FALSE;
        }
        ButtonState* attached = owner->release();
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(attached));
        return DefWindowProcW(window, message, wParam, lParam);
    }
    case WM_ERASEBKGND:
        return state != nullptr ? 1 : 0;
    case WM_PAINT:
        if (state != nullptr) {
            PaintButton(window, state);
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
        if (state != nullptr) {
            SetHot(window, state, true);
        }
        return 0;
    case WM_MOUSELEAVE:
        if (state != nullptr) {
            state->tracking = false;
            SetHot(window, state, false);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (state != nullptr && IsWindowEnabled(window)) {
            state->pressed = true;
            SetCapture(window);
            SetFocus(window);
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (state != nullptr && state->pressed) {
            state->pressed = false;
            if (GetCapture() == window) {
                ReleaseCapture();
            }
            InvalidateRect(window, nullptr, FALSE);
            RECT client;
            GetClientRect(window, &client);
            POINT point = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (PtInRect(&client, point) && IsWindowEnabled(window)) {
                NotifyServer(state);
            }
        }
        return 0;
    case WM_ENABLE:
        InvalidateRect(window, nullptr, FALSE);
        break;
    case WM_GETOBJECT:
        if (lParam == OBJID_CLIENT) {
            IAccessible* accessible = nullptr;
            if (SUCCEEDED(CreateStdAccessibleObject(window, OBJID_CLIENT, IID_IAccessible,
                                                    reinterpret_cast<void**>(&accessible))) && accessible != nullptr) {
                const LRESULT result = LresultFromObject(IID_IAccessible, wParam, accessible);
                accessible->Release();
                return result;
            }
        }
        break;
    case WM_DPICHANGED_AFTERPARENT:
    case WM_DPICHANGED:
        if (state != nullptr) {
            const UINT oldDpi = state->dpi == 0 ? 96 : state->dpi;
            const UINT newDpi = fur::DpiOfWindow(state->dialog);
            if (newDpi != oldDpi) {
                RECT rect = {};
                if (GetWindowRect(window, &rect)) {
                    POINT position = {rect.left, rect.top};
                    ScreenToClient(state->dialog, &position);
                    const int width = MulDiv(rect.right - rect.left, static_cast<int>(newDpi),
                                             static_cast<int>(oldDpi));
                    const int height = MulDiv(rect.bottom - rect.top, static_cast<int>(newDpi),
                                              static_cast<int>(oldDpi));
                    position.x = MulDiv(position.x, static_cast<int>(newDpi), static_cast<int>(oldDpi));
                    position.y = MulDiv(position.y, static_cast<int>(newDpi), static_cast<int>(oldDpi));
                    if (state->font != nullptr) {
                        DeleteObject(state->font);
                    }
                    state->font = fur::CreateUiFont(newDpi);
                    state->dpi = newDpi;
                    SendMessageW(window, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), FALSE);
                    SetWindowPos(window, nullptr, position.x, position.y, width, height,
                                 SWP_NOZORDER | SWP_NOACTIVATE);
                    InvalidateRect(window, nullptr, FALSE);
                }
            }
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (state != nullptr && state->pressed) {
            state->pressed = false;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if (state != nullptr && (wParam == VK_SPACE || wParam == VK_RETURN) && IsWindowEnabled(window)) {
            state->pressed = true;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_KEYUP:
        if (state != nullptr && (wParam == VK_SPACE || wParam == VK_RETURN) && state->pressed) {
            state->pressed = false;
            InvalidateRect(window, nullptr, FALSE);
            NotifyServer(state);
        }
        return 0;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_BUTTON;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return TRUE;
    case WM_NCDESTROY:
        if (state != nullptr) {
            delete state;
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        }
        return DefWindowProcW(window, message, wParam, lParam);
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void NotifyServer(ButtonState* state)
{
    IpcMessage message = {};
    message.size = sizeof(message);
    message.cmd = IpcCmd::UnlockRequest;
    message.kind = state->kind;
    message.dialog = state->dialog;
    HWND server = FindWindowW(kServerClassLocal, nullptr);
    if (IsTrustedServerWindow(server) && fur::SendUnlockRequest(server, message, state->button)) {
        EnableWindow(state->button, FALSE);
    }
}

HWND CreatePatchedButton(HWND dialog, const std::wstring& text, RECT rect, DialogKind kind)
{
    for (auto it = g_entries.begin(); it != g_entries.end();) {
        if (!IsWindow(it->button) || it->dialog == dialog) {
            const bool sameWindow = IsEntryCurrent(*it);
            RestoreDialogLayout(*it);
            if (sameWindow && IsWindow(it->button) && GetParent(it->button) == it->dialog) {
                wchar_t buttonClass[64] = {};
                if (GetClassNameW(it->button, buttonClass, _countof(buttonClass)) > 0 &&
                    _wcsicmp(buttonClass, kButtonClass) == 0) {
                    DestroyWindow(it->button);
                }
            }
            it = g_entries.erase(it);
            continue;
        }
        ++it;
    }
    auto state = std::make_unique<ButtonState>();
    state->dialog = dialog;
    state->kind = kind;
    state->dpi = fur::DpiOfWindow(dialog);
    state->font = fur::CreateUiFont(state->dpi);
    HWND window = CreateWindowExW(WS_EX_NOPARENTNOTIFY, kButtonClass, text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                  rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, dialog, nullptr,
                                  g_instance, &state);
    if (window == nullptr) {
        return nullptr;
    }
    ButtonState* attached = reinterpret_cast<ButtonState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (attached == nullptr) {
        DestroyWindow(window);
        return nullptr;
    }
    attached->button = window;
    const HANDLE token = reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(InterlockedIncrement(&g_entryToken)));
    if (!SetPropW(dialog, kDialogEntryProperty, token)) {
        DestroyWindow(window);
        return nullptr;
    }
    {
        wchar_t check[160] = {};
        GetWindowTextW(window, check, 160);
        fur::LogWrite(fur::LogLevel::Info, L"button %p created, window text length %zu", window, wcslen(check));
    }
    SendMessageW(window, WM_SETFONT, reinterpret_cast<WPARAM>(attached->font), FALSE);
    SetWindowPos(window, HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    Entry entry;
    entry.dialog = dialog;
    entry.button = window;
    entry.kind = kind;
    entry.token = token;
    g_entries.push_back(entry);
    return window;
}

bool ResizeDialogToFit(HWND dialog, int extraWidth)
{
    RECT windowRect;
    if (!GetWindowRect(dialog, &windowRect)) {
        return false;
    }
    return SetWindowPos(dialog, nullptr, 0, 0, windowRect.right - windowRect.left + extraWidth,
                        windowRect.bottom - windowRect.top,
                        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS) != FALSE;
}

HWND AddToClassicDialog(HWND dialog, const std::wstring& text, SIZE* resultSize)
{
    HWND retry = GetDlgItem(dialog, IDRETRY);
    HWND cancel = GetDlgItem(dialog, IDCANCEL);
    HWND anchor = retry != nullptr ? retry : cancel;
    if (anchor == nullptr) {
        return nullptr;
    }
    const UINT dpi = fur::DpiOfWindow(dialog);
    HFONT font = fur::CreateUiFont(dpi);
    const SIZE measured = fur::MeasureUiButton(dialog, text, dpi, font);
    if (resultSize != nullptr) {
        *resultSize = measured;
    }
    RECT dialogRect = {};
    if (!GetWindowRect(dialog, &dialogRect)) {
        DeleteObject(font);
        return nullptr;
    }
    RECT anchorRect;
    if (!GetWindowRect(anchor, &anchorRect)) {
        DeleteObject(font);
        return nullptr;
    }
    POINT anchorPoint = {anchorRect.left, anchorRect.top};
    ScreenToClient(dialog, &anchorPoint);
    const int height = anchorRect.bottom - anchorRect.top;
    int width = std::max(static_cast<int>(measured.cx), MulDiv(60, static_cast<int>(dpi), 96));
    const int gap = std::max(4, MulDiv(7, static_cast<int>(dpi), 96));
    if (anchorPoint.x <= gap) {
        DeleteObject(font);
        return nullptr;
    }
    width = std::min(width, static_cast<int>(anchorPoint.x) - gap);
    const int delta = width + gap;

    struct Item {
        HWND window;
        RECT rect;
    };
    std::vector<Item> items;
    for (HWND child = GetWindow(dialog, GW_CHILD); child != nullptr; child = GetWindow(child, GW_HWNDNEXT)) {
        wchar_t className[64] = {};
        GetClassNameW(child, className, 64);
        if (_wcsicmp(className, L"Button") != 0) {
            continue;
        }
        RECT rect;
        if (!GetWindowRect(child, &rect)) {
            continue;
        }
        POINT point = {rect.left, rect.top};
        ScreenToClient(dialog, &point);
        if (point.x >= anchorPoint.x) {
            RECT clientRect = {point.x, point.y, point.x + rect.right - rect.left,
                               point.y + rect.bottom - rect.top};
            items.push_back({child, clientRect});
        }
    }
    const int originalWindowWidth = dialogRect.right - dialogRect.left;
    const int originalWindowHeight = dialogRect.bottom - dialogRect.top;
    if (!ResizeDialogToFit(dialog, delta)) {
        DeleteObject(font);
        return nullptr;
    }
    for (const Item& item : items) {
        SetWindowPos(item.window, nullptr, item.rect.left + delta, item.rect.top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
    RECT rect = {};
    rect.left = anchorPoint.x - gap - width;
    rect.top = anchorPoint.y;
    rect.right = rect.left + width;
    rect.bottom = rect.top + height;
    if (rect.left < 0) {
        rect.left = 0;
        rect.right = width;
    }
    HWND button = CreatePatchedButton(dialog, text, rect, DialogKind::ClassicDialog);
    if (button != nullptr) {
        for (Entry& entry : g_entries) {
            if (entry.dialog == dialog && entry.button == button) {
                entry.layoutChanged = true;
                entry.originalWindowWidth = originalWindowWidth;
                entry.originalWindowHeight = originalWindowHeight;
                entry.movedControls.reserve(items.size());
                for (const Item& item : items) {
                    entry.movedControls.push_back({item.window, item.rect});
                }
                break;
            }
        }
    } else {
        for (const Item& item : items) {
            if (IsWindow(item.window)) {
                SetWindowPos(item.window, nullptr, item.rect.left, item.rect.top,
                             item.rect.right - item.rect.left, item.rect.bottom - item.rect.top,
                             SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            }
        }
        SetWindowPos(dialog, nullptr, 0, 0, originalWindowWidth, originalWindowHeight,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
    DeleteObject(font);
    return button;
}

void RemovePatchedButton(HWND dialog)
{
    for (auto it = g_entries.begin(); it != g_entries.end();) {
        if (it->dialog == dialog) {
            const bool sameWindow = IsEntryCurrent(*it);
            RestoreDialogLayout(*it);
            if (sameWindow && IsWindow(it->button) && GetParent(it->button) == it->dialog) {
                wchar_t buttonClass[64] = {};
                if (GetClassNameW(it->button, buttonClass, _countof(buttonClass)) > 0 &&
                    _wcsicmp(buttonClass, kButtonClass) == 0) {
                    DestroyWindow(it->button);
                }
            }
            it = g_entries.erase(it);
            continue;
        }
        ++it;
    }
}

bool HasPatchedDialog(HWND dialog)
{
    for (const Entry& entry : g_entries) {
        if (entry.dialog == dialog && IsWindow(entry.button) && IsEntryCurrent(entry)) {
            return true;
        }
    }
    return false;
}

void PruneButtons()
{
    for (auto it = g_entries.begin(); it != g_entries.end();) {
        if (!IsEntryCurrent(*it) || !IsWindow(it->button)) {
            const bool sameWindow = IsEntryCurrent(*it);
            RestoreDialogLayout(*it);
            if (sameWindow && IsWindow(it->button) && GetParent(it->button) == it->dialog) {
                wchar_t buttonClass[64] = {};
                if (GetClassNameW(it->button, buttonClass, _countof(buttonClass)) > 0 &&
                    _wcsicmp(buttonClass, kButtonClass) == 0) {
                    DestroyWindow(it->button);
                }
            }
            it = g_entries.erase(it);
            continue;
        }
        const bool visible = IsWindowVisible(it->dialog) != FALSE;
        const bool buttonVisible = IsWindowVisible(it->button) != FALSE;
        if (visible && !buttonVisible) {
            ShowWindow(it->button, SW_SHOW);
        } else if (!visible && buttonVisible) {
            ShowWindow(it->button, SW_HIDE);
        }
        if (visible) {
            RECT rect = {};
            GetWindowRect(it->button, &rect);
            POINT center = {(rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2};
            if (WindowFromPoint(center) != it->button) {
                SetWindowPos(it->button, HWND_TOP, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            }
        }
        ++it;
    }
}

bool SameUserAndSession(DWORD pid)
{
    DWORD senderSession = 0;
    DWORD currentSession = 0;
    if (!ProcessIdToSessionId(pid, &senderSession) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &currentSession) || senderSession != currentSession) {
        return false;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    HANDLE senderToken = nullptr;
    HANDLE currentToken = nullptr;
    bool result = false;
    if (OpenProcessToken(process, TOKEN_QUERY, &senderToken) &&
        OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &currentToken)) {
        DWORD senderSize = 0;
        DWORD currentSize = 0;
        GetTokenInformation(senderToken, TokenUser, nullptr, 0, &senderSize);
        GetTokenInformation(currentToken, TokenUser, nullptr, 0, &currentSize);
        std::vector<BYTE> senderBuffer(senderSize);
        std::vector<BYTE> currentBuffer(currentSize);
        if (senderSize != 0 && currentSize != 0 &&
            GetTokenInformation(senderToken, TokenUser, senderBuffer.data(), senderSize, &senderSize) &&
            GetTokenInformation(currentToken, TokenUser, currentBuffer.data(), currentSize, &currentSize)) {
            const TOKEN_USER* senderUser = reinterpret_cast<const TOKEN_USER*>(senderBuffer.data());
            const TOKEN_USER* currentUser = reinterpret_cast<const TOKEN_USER*>(currentBuffer.data());
            result = EqualSid(senderUser->User.Sid, currentUser->User.Sid) != FALSE;
        }
    }
    if (senderToken != nullptr) {
        CloseHandle(senderToken);
    }
    if (currentToken != nullptr) {
        CloseHandle(currentToken);
    }
    CloseHandle(process);
    return result;
}

bool IsTrustedServerWindow(HWND sender)
{
    if (sender == nullptr || !IsWindow(sender)) {
        return false;
    }
    wchar_t className[128] = {};
    if (GetClassNameW(sender, className, _countof(className)) == 0 ||
        _wcsicmp(className, kServerClassLocal) != 0) {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(sender, &pid);
    if (pid == 0 || !SameUserAndSession(pid)) {
        return false;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    std::vector<wchar_t> path(32768);
    DWORD length = static_cast<DWORD>(path.size());
    const BOOL queried = QueryFullProcessImageNameW(process, 0, path.data(), &length);
    CloseHandle(process);
    if (!queried) {
        return false;
    }
    wchar_t dllPath[32768] = {};
    const DWORD dllLength = GetModuleFileNameW(g_instance, dllPath, _countof(dllPath));
    if (dllLength == 0 || dllLength >= _countof(dllPath)) {
        return false;
    }
    const std::wstring expected = fur::JoinPath(fur::DirectoryOf(std::wstring(dllPath, dllLength)),
                                                 L"FileUnlockRetry.exe");
    return fur::EqualsNoCase(fur::NormalizePath(std::wstring(path.data(), length)),
                             fur::NormalizePath(expected));
}

BOOL CALLBACK CloseHostWindowsProc(HWND window, LPARAM)
{
    wchar_t className[128] = {};
    if (GetClassNameW(window, className, _countof(className)) > 0 &&
        _wcsicmp(className, kHostClassLocal) == 0) {
        PostMessageW(window, WM_CLOSE, 0, 0);
    }
    return TRUE;
}

LRESULT CALLBACK HostProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_CREATE:
        SetTimer(window, 1, 1000, nullptr);
        return 0;
    case WM_TIMER:
        PruneButtons();
        return 0;
    case WM_COPYDATA: {
        const COPYDATASTRUCT* data = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        IpcMessage ipc = {};
        if (!IsTrustedServerWindow(reinterpret_cast<HWND>(wParam)) || !ReadIpc(data, ipc) ||
            ipc.cmd == IpcCmd::UnlockRequest || !IsWindow(ipc.dialog)) {
            return FALSE;
        }
        DWORD dialogPid = 0;
        GetWindowThreadProcessId(ipc.dialog, &dialogPid);
        if (dialogPid != GetCurrentProcessId()) {
            return FALSE;
        }
        wchar_t dialogClass[128] = {};
        if (GetClassNameW(ipc.dialog, dialogClass, _countof(dialogClass)) == 0) {
            return FALSE;
        }
        if (ipc.cmd == IpcCmd::AddButtonClassic) {
            if (ipc.kind != DialogKind::ClassicDialog || _wcsicmp(dialogClass, L"#32770") != 0 ||
                GetDlgItem(ipc.dialog, IDRETRY) == nullptr || GetDlgItem(ipc.dialog, IDCANCEL) == nullptr ||
                !IsSupportedButtonText(ipc.text)) {
                return FALSE;
            }
        } else if (ipc.kind == DialogKind::StatusWindow) {
            if (_wcsicmp(dialogClass, L"OperationStatusWindow") != 0 ||
                (ipc.cmd == IpcCmd::AddButtonAt && !IsSupportedButtonText(ipc.text)) ||
                ((ipc.cmd == IpcCmd::RemoveButton || ipc.cmd == IpcCmd::EnableButton) && ipc.text[0] != L'\0')) {
                return FALSE;
            }
        } else if (ipc.kind == DialogKind::ClassicDialog) {
            if (_wcsicmp(dialogClass, L"#32770") != 0 ||
                ((ipc.cmd == IpcCmd::RemoveButton || ipc.cmd == IpcCmd::EnableButton) && ipc.text[0] != L'\0')) {
                return FALSE;
            }
        } else {
            return FALSE;
        }
        fur::LogWrite(fur::LogLevel::Info, L"host command %u for dialog %p, text length %zu",
                      static_cast<unsigned int>(ipc.cmd), ipc.dialog, wcslen(ipc.text));
        bool succeeded = false;
        switch (ipc.cmd) {
        case IpcCmd::AddButtonClassic:
            succeeded = HasPatchedDialog(ipc.dialog) || AddToClassicDialog(ipc.dialog, ipc.text, nullptr) != nullptr;
            break;
        case IpcCmd::AddButtonAt: {
            RECT client = {};
            const UINT dpi = fur::DpiOfWindow(ipc.dialog);
            if (!GetClientRect(ipc.dialog, &client) || ipc.x < 0 || ipc.y < 0 || ipc.cx <= 0 || ipc.cy <= 0 ||
                ipc.cx > MulDiv(600, static_cast<int>(dpi), 96) ||
                ipc.cy > MulDiv(60, static_cast<int>(dpi), 96) || ipc.x + ipc.cx > client.right ||
                ipc.y + ipc.cy > client.bottom || !IsSupportedButtonText(ipc.text)) {
                return FALSE;
            }
            if (HasPatchedDialog(ipc.dialog)) {
                succeeded = true;
                break;
            }
            RECT rect = {ipc.x, ipc.y, ipc.x + ipc.cx, ipc.y + ipc.cy};
            succeeded = CreatePatchedButton(ipc.dialog, ipc.text, rect, ipc.kind) != nullptr;
            break;
        }
        case IpcCmd::RemoveButton:
            RemovePatchedButton(ipc.dialog);
            succeeded = true;
            break;
        case IpcCmd::EnableButton:
            for (const Entry& entry : g_entries) {
                if (entry.dialog == ipc.dialog && IsEntryCurrent(entry) && IsWindow(entry.button) &&
                    GetParent(entry.button) == entry.dialog) {
                    EnableWindow(entry.button, TRUE);
                    InvalidateRect(entry.button, nullptr, FALSE);
                    succeeded = true;
                }
            }
            break;
        default:
            break;
        }
        return succeeded ? TRUE : FALSE;
    }
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        KillTimer(window, 1);
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

DWORD WINAPI HostThreadProc(LPVOID parameter)
{
    HMODULE moduleHold = reinterpret_cast<HMODULE>(parameter);
    fur::LogInit(fur::AppDataDirectory(), false, L"hook-" + fur::ToWide(GetCurrentProcessId()) + L".log");
    WNDCLASSEXW hostClass = {};
    hostClass.cbSize = sizeof(hostClass);
    hostClass.lpfnWndProc = HostProc;
    hostClass.hInstance = g_instance;
    hostClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    hostClass.lpszClassName = kHostClassLocal;
    const ATOM hostAtom = RegisterClassExW(&hostClass);
    if (hostAtom == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        InterlockedExchange(&g_hostState, 0);
        fur::LogShutdown();
        if (moduleHold != nullptr) {
            FreeLibraryAndExitThread(moduleHold, 0);
        }
        return 0;
    }
    WNDCLASSEXW buttonClass = {};
    buttonClass.cbSize = sizeof(buttonClass);
    buttonClass.lpfnWndProc = ButtonProc;
    buttonClass.hInstance = g_instance;
    buttonClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    buttonClass.lpszClassName = kButtonClass;
    const ATOM buttonAtom = RegisterClassExW(&buttonClass);
    if (buttonAtom == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        UnregisterClassW(kHostClassLocal, g_instance);
        InterlockedExchange(&g_hostState, 0);
        fur::LogShutdown();
        if (moduleHold != nullptr) {
            FreeLibraryAndExitThread(moduleHold, 0);
        }
        return 0;
    }
    HWND host = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClassLocal, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                g_instance, nullptr);
    if (host == nullptr) {
        UnregisterClassW(kButtonClass, g_instance);
        UnregisterClassW(kHostClassLocal, g_instance);
        InterlockedExchange(&g_hostState, 0);
        fur::LogShutdown();
        if (moduleHold != nullptr) {
            FreeLibraryAndExitThread(moduleHold, 0);
        }
        return 0;
    }
    InterlockedExchange(&g_hostState, 2);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    for (Entry& entry : g_entries) {
        const bool sameWindow = IsEntryCurrent(entry);
        RestoreDialogLayout(entry);
        if (sameWindow && IsWindow(entry.button) && GetParent(entry.button) == entry.dialog) {
            wchar_t buttonClass[64] = {};
            if (GetClassNameW(entry.button, buttonClass, _countof(buttonClass)) > 0 &&
                _wcsicmp(buttonClass, kButtonClass) == 0) {
                DestroyWindow(entry.button);
            }
        }
    }
    g_entries.clear();
    UnregisterClassW(kButtonClass, g_instance);
    UnregisterClassW(kHostClassLocal, g_instance);
    InterlockedExchange(&g_hostState, 0);
    fur::LogShutdown();
    if (moduleHold != nullptr) {
        FreeLibraryAndExitThread(moduleHold, 0);
    }
    return 0;
}

void EnsureHostWindow()
{
    if (InterlockedCompareExchange(&g_hostState, 1, 0) != 0) {
        return;
    }
    if (g_ownerPid != 0 && GetCurrentProcessId() == g_ownerPid) {
        InterlockedExchange(&g_hostState, 0);
        return;
    }
    HMODULE moduleHold = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(&HostThreadProc), &moduleHold)) {
        InterlockedExchange(&g_hostState, 0);
        return;
    }
    HANDLE thread = CreateThread(nullptr, 0, HostThreadProc, moduleHold, 0, nullptr);
    if (thread == nullptr) {
        FreeLibrary(moduleHold);
        InterlockedExchange(&g_hostState, 0);
        return;
    }
    CloseHandle(thread);
}

bool IsCandidateClass(const wchar_t* className)
{
    return className != nullptr && _wcsicmp(className, L"OperationStatusWindow") == 0;
}

bool IsClassicRetryDialog(HWND window)
{
    wchar_t className[64] = {};
    return GetClassNameW(window, className, _countof(className)) > 0 && _wcsicmp(className, L"#32770") == 0 &&
           GetDlgItem(window, IDRETRY) != nullptr && GetDlgItem(window, IDCANCEL) != nullptr;
}

LRESULT CALLBACK CbtProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HCBT_CREATEWND) {
        wchar_t className[64] = {};
        bool candidate = false;
        if (GetClassNameW(reinterpret_cast<HWND>(wParam), className, 64) > 0) {
            candidate = IsCandidateClass(className);
        } else {
            const CBT_CREATEWNDW* create = reinterpret_cast<const CBT_CREATEWNDW*>(lParam);
            if (create != nullptr && create->lpcs != nullptr && create->lpcs->lpszClass != nullptr &&
                !IS_INTRESOURCE(create->lpcs->lpszClass)) {
                candidate = IsCandidateClass(create->lpcs->lpszClass);
            }
        }
        if (candidate) {
            EnsureHostWindow();
        }
    } else if (code == HCBT_ACTIVATE) {
        HWND window = reinterpret_cast<HWND>(wParam);
        wchar_t className[64] = {};
        if ((GetClassNameW(window, className, _countof(className)) > 0 && IsCandidateClass(className)) ||
            IsClassicRetryDialog(window)) {
            EnsureHostWindow();
        }
    }
    return CallNextHookEx(g_hook, code, wParam, lParam);
}

}

extern "C" __declspec(dllexport) BOOL WINAPI InstallHook()
{
    if (g_hook != nullptr) {
        return TRUE;
    }
    g_ownerPid = GetCurrentProcessId();
    g_hook = SetWindowsHookExW(WH_CBT, CbtProc, g_instance, 0);
    return g_hook != nullptr;
}

extern "C" __declspec(dllexport) BOOL WINAPI UninstallHook()
{
    bool ok = true;
    if (g_hook != nullptr) {
        if (!UnhookWindowsHookEx(g_hook)) {
            ok = false;
        } else {
            g_hook = nullptr;
        }
    }
    EnumWindows(CloseHostWindowsProc, 0);
    return ok ? TRUE : FALSE;
}

extern "C" __declspec(dllexport) BOOL WINAPI IsHookInstalled()
{
    return g_hook != nullptr;
}

extern "C" __declspec(dllexport) LRESULT CALLBACK CbtHookProc(int code, WPARAM wParam, LPARAM lParam)
{
    return CbtProc(code, wParam, lParam);
}

extern "C" __declspec(dllexport) ULONG WINAPI HookVersion()
{
    return 0x00010001;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_instance = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}
