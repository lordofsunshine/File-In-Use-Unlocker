#include "UiaUtil.h"

#include "Log.h"
#include "WinUtil.h"

#include <objbase.h>
#include <uiautomation.h>

#include <algorithm>
#include <vector>

namespace fur {

namespace {

const wchar_t kRetryAutomationId[] = L"eltInterruptRetryBtn";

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
    void Reset()
    {
        if (value != nullptr) {
            value->Release();
            value = nullptr;
        }
    }
};

IUIAutomation* CreateAutomation()
{
    IUIAutomation* automation = nullptr;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        return nullptr;
    }
    IUIAutomation2* automation2 = nullptr;
    if (SUCCEEDED(automation->QueryInterface(IID_PPV_ARGS(&automation2))) && automation2 != nullptr) {
        automation2->put_ConnectionTimeout(2000);
        automation2->put_TransactionTimeout(5000);
        automation2->Release();
    }
    return automation;
}

bool FindRetryElement(IUIAutomation* automation, HWND window, IUIAutomationElement** result)
{
    if (automation == nullptr || !IsWindow(window)) {
        return false;
    }
    Com<IUIAutomationElement> root;
    if (FAILED(automation->ElementFromHandle(window, &root)) || !root) {
        return false;
    }
    VARIANT id;
    VariantInit(&id);
    id.vt = VT_BSTR;
    id.bstrVal = SysAllocString(kRetryAutomationId);
    Com<IUIAutomationCondition> idCondition;
    const HRESULT idStatus = automation->CreatePropertyCondition(UIA_AutomationIdPropertyId, id, &idCondition);
    VariantClear(&id);
    if (FAILED(idStatus) || !idCondition) {
        return false;
    }
    VARIANT offscreen;
    VariantInit(&offscreen);
    offscreen.vt = VT_BOOL;
    offscreen.boolVal = VARIANT_FALSE;
    Com<IUIAutomationCondition> visibleCondition;
    const HRESULT visibleStatus = automation->CreatePropertyCondition(UIA_IsOffscreenPropertyId, offscreen,
                                                                      &visibleCondition);
    VariantClear(&offscreen);
    if (FAILED(visibleStatus) || !visibleCondition) {
        return false;
    }
    Com<IUIAutomationCondition> condition;
    const HRESULT status = automation->CreateAndCondition(idCondition.value, visibleCondition.value, &condition);
    if (FAILED(status) || !condition) {
        return false;
    }
    Com<IUIAutomationElement> element;
    if (FAILED(root->FindFirst(TreeScope_Descendants, condition.value, &element)) || !element) {
        return false;
    }
    BOOL isOffscreen = FALSE;
    if (FAILED(element->get_CurrentIsOffscreen(&isOffscreen)) || isOffscreen) {
        return false;
    }
    if (result != nullptr) {
        element.value->AddRef();
        *result = element.value;
    }
    return true;
}

bool InvokeElement(IUIAutomationElement* element)
{
    Com<IUnknown> pattern;
    if (FAILED(element->GetCurrentPattern(UIA_InvokePatternId, &pattern)) || !pattern) {
        return false;
    }
    Com<IUIAutomationInvokePattern> invoke;
    if (FAILED(pattern.value->QueryInterface(IID_PPV_ARGS(&invoke))) || !invoke) {
        return false;
    }
    return SUCCEEDED(invoke->Invoke());
}

bool LegacyDefaultAction(IUIAutomationElement* element)
{
    Com<IUnknown> pattern;
    if (FAILED(element->GetCurrentPattern(UIA_LegacyIAccessiblePatternId, &pattern)) || !pattern) {
        return false;
    }
    Com<IUIAutomationLegacyIAccessiblePattern> legacy;
    if (FAILED(pattern.value->QueryInterface(IID_PPV_ARGS(&legacy))) || !legacy) {
        return false;
    }
    return SUCCEEDED(legacy->DoDefaultAction());
}

std::wstring ElementName(IUIAutomationElement* element)
{
    BSTR name = nullptr;
    if (FAILED(element->get_CurrentName(&name)) || name == nullptr) {
        return std::wstring();
    }
    std::wstring result(name, SysStringLen(name));
    SysFreeString(name);
    return result;
}

struct WindowSearch {
    const wchar_t* className;
    std::vector<HWND> windows;
};

struct UnlockWindowSearch {
    std::vector<UnlockDialogCandidate> windows;
};

BOOL CALLBACK UnlockWindowSearchProc(HWND window, LPARAM param)
{
    UnlockWindowSearch* search = reinterpret_cast<UnlockWindowSearch*>(param);
    if (!IsWindowVisible(window)) {
        return TRUE;
    }
    wchar_t className[128] = {};
    if (GetClassNameW(window, className, _countof(className)) == 0) {
        return TRUE;
    }
    if (_wcsicmp(className, L"OperationStatusWindow") == 0) {
        search->windows.push_back({window, true});
        return search->windows.size() < 128 ? TRUE : FALSE;
    }
    if (_wcsicmp(className, L"#32770") == 0 && GetDlgItem(window, IDRETRY) != nullptr &&
        GetDlgItem(window, IDCANCEL) != nullptr) {
        search->windows.push_back({window, false});
    }
    return search->windows.size() < 128 ? TRUE : FALSE;
}

BOOL CALLBACK WindowSearchProc(HWND window, LPARAM param)
{
    WindowSearch* search = reinterpret_cast<WindowSearch*>(param);
    if (!IsWindowVisible(window)) {
        return TRUE;
    }
    wchar_t className[128] = {};
    if (GetClassNameW(window, className, 128) == 0) {
        return TRUE;
    }
    if (_wcsicmp(className, search->className) != 0) {
        return TRUE;
    }
    search->windows.push_back(window);
    return TRUE;
}

struct TextCollector {
    std::vector<std::wstring> texts;
    ULONGLONG deadline = 0;
};

BOOL CALLBACK TextCollectorProc(HWND child, LPARAM param)
{
    TextCollector* collector = reinterpret_cast<TextCollector*>(param);
    const ULONGLONG now = GetTickCount64();
    if (now >= collector->deadline) {
        return FALSE;
    }
    wchar_t className[64] = {};
    if (GetClassNameW(child, className, _countof(className)) == 0 ||
        (_wcsicmp(className, L"Static") != 0 && _wcsicmp(className, L"Button") != 0)) {
        return TRUE;
    }
    wchar_t buffer[1024] = {};
    DWORD_PTR copied = 0;
    const DWORD timeout = static_cast<DWORD>(std::min<ULONGLONG>(200, collector->deadline - now));
    if (timeout == 0 || SendMessageTimeoutW(child, WM_GETTEXT, 1024, reinterpret_cast<LPARAM>(buffer),
                                            SMTO_ABORTIFHUNG | SMTO_BLOCK, timeout, &copied) == 0) {
        return TRUE;
    }
    const std::wstring text = Trim(buffer);
    if (!text.empty()) {
        collector->texts.push_back(text);
    }
    return TRUE;
}

bool FindRetryButtonControl(HWND dialog, HWND* button)
{
    HWND retry = GetDlgItem(dialog, IDRETRY);
    if (retry == nullptr) {
        return false;
    }
    if (button != nullptr) {
        *button = retry;
    }
    return true;
}

}

struct Automation::Impl {
    IUIAutomation* automation = nullptr;
    HRESULT comStatus = E_FAIL;
    bool cancellationEnabled = false;
};

Automation::Automation()
{
    impl_ = new Impl();
    impl_->comStatus = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(impl_->comStatus)) {
        impl_->cancellationEnabled = SUCCEEDED(CoEnableCallCancellation(nullptr));
    }
    impl_->automation = CreateAutomation();
}

Automation::~Automation()
{
    if (impl_ != nullptr) {
        if (impl_->automation != nullptr) {
            impl_->automation->Release();
        }
        if (impl_->cancellationEnabled) {
            CoDisableCallCancellation(nullptr);
        }
        if (SUCCEEDED(impl_->comStatus)) {
            CoUninitialize();
        }
        delete impl_;
        impl_ = nullptr;
    }
}

bool Automation::Ok() const
{
    return impl_ != nullptr && impl_->automation != nullptr;
}

bool UiaFindRetryButton(Automation& automation, HWND window, RECT* screenRect)
{
    if (!automation.Ok()) {
        return false;
    }
    Com<IUIAutomationElement> element;
    if (!FindRetryElement(automation.Get()->automation, window, &element)) {
        return false;
    }
    if (screenRect != nullptr) {
        RECT rect = {};
        if (FAILED(element->get_CurrentBoundingRectangle(&rect))) {
            return false;
        }
        *screenRect = rect;
    }
    return true;
}

bool UiaCollectPanelTexts(Automation& automation, HWND window, std::vector<std::wstring>& texts)
{
    if (!automation.Ok()) {
        return false;
    }
    IUIAutomation* automationPtr = automation.Get()->automation;
    Com<IUIAutomationElement> retry;
    if (!FindRetryElement(automationPtr, window, &retry)) {
        return false;
    }
    Com<IUIAutomationTreeWalker> walker;
    if (FAILED(automationPtr->get_ControlViewWalker(&walker)) || !walker) {
        return false;
    }
    IUIAutomationElement* container = nullptr;
    if (FAILED(walker->GetParentElement(retry.value, &container)) || container == nullptr) {
        return false;
    }
    VARIANT type;
    VariantInit(&type);
    type.vt = VT_I4;
    type.lVal = UIA_TextControlTypeId;
    Com<IUIAutomationCondition> condition;
    const HRESULT status = automationPtr->CreatePropertyCondition(UIA_ControlTypePropertyId, type, &condition);
    VariantClear(&type);
    if (FAILED(status) || !condition) {
        container->Release();
        return false;
    }
    Com<IUIAutomationElementArray> found;
    if (SUCCEEDED(container->FindAll(TreeScope_Descendants, condition.value, &found)) && found) {
        int length = 0;
        found->get_Length(&length);
        for (int index = 0; index < length && texts.size() < 40; ++index) {
            Com<IUIAutomationElement> item;
            if (SUCCEEDED(found->GetElement(index, &item)) && item) {
                const std::wstring name = ElementName(item.value);
                if (!name.empty() && name.size() < 400) {
                    texts.push_back(name);
                }
            }
        }
    }
    container->Release();
    return !texts.empty();
}

bool UiaPressRetry(Automation& automation, HWND window)
{
    if (!automation.Ok()) {
        return false;
    }
    Com<IUIAutomationElement> element;
    if (FindRetryElement(automation.Get()->automation, window, &element)) {
        if (InvokeElement(element.value)) {
            LogWrite(LogLevel::Info, L"Retry pressed through UI Automation Invoke");
            return true;
        }
        if (LegacyDefaultAction(element.value)) {
            LogWrite(LogLevel::Info, L"Retry pressed through UI Automation default action");
            return true;
        }
    }
    return false;
}

std::vector<HWND> FindStatusWindows()
{
    WindowSearch search;
    search.className = L"OperationStatusWindow";
    EnumWindows(WindowSearchProc, reinterpret_cast<LPARAM>(&search));
    return search.windows;
}

std::vector<HWND> FindClassicRetryDialogs()
{
    WindowSearch search;
    search.className = L"#32770";
    EnumWindows(WindowSearchProc, reinterpret_cast<LPARAM>(&search));
    std::vector<HWND> result;
    for (HWND window : search.windows) {
        HWND retry = GetDlgItem(window, IDRETRY);
        HWND cancel = GetDlgItem(window, IDCANCEL);
        if (retry != nullptr && cancel != nullptr) {
            result.push_back(window);
        }
    }
    return result;
}

std::vector<UnlockDialogCandidate> FindUnlockDialogs()
{
    UnlockWindowSearch search;
    EnumWindows(UnlockWindowSearchProc, reinterpret_cast<LPARAM>(&search));
    return search.windows;
}

std::vector<std::wstring> CollectControlTexts(HWND window)
{
    TextCollector collector;
    collector.deadline = GetTickCount64() + 500;
    EnumChildWindows(window, TextCollectorProc, reinterpret_cast<LPARAM>(&collector));
    return collector.texts;
}

std::wstring WindowClassName(HWND window)
{
    wchar_t buffer[128] = {};
    GetClassNameW(window, buffer, 128);
    return buffer;
}

std::wstring WindowTitle(HWND window)
{
    wchar_t buffer[512] = {};
    GetWindowTextW(window, buffer, _countof(buffer));
    return Trim(buffer);
}

bool PressClassicRetry(HWND dialog)
{
    HWND button = nullptr;
    if (!FindRetryButtonControl(dialog, &button)) {
        return false;
    }
    DWORD_PTR result = 0;
    if (SendMessageTimeoutW(button, BM_CLICK, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 2000, &result) != 0) {
        LogWrite(LogLevel::Info, L"Retry pressed with BM_CLICK");
        return true;
    }
    return false;
}

}
