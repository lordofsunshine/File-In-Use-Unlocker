#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace fur {

struct UnlockDialogCandidate {
    HWND window = nullptr;
    bool statusWindow = false;
};

class Automation {
public:
    Automation();
    ~Automation();
    Automation(const Automation&) = delete;
    Automation& operator=(const Automation&) = delete;
    bool Ok() const;

    struct Impl;
    Impl* Get() const { return impl_; }

private:
    Impl* impl_ = nullptr;
};

bool UiaFindRetryButton(Automation& automation, HWND window, RECT* screenRect);
bool UiaCollectPanelTexts(Automation& automation, HWND window, std::vector<std::wstring>& texts);
bool UiaPressRetry(Automation& automation, HWND window);
std::vector<HWND> FindStatusWindows();
std::vector<HWND> FindClassicRetryDialogs();
std::vector<UnlockDialogCandidate> FindUnlockDialogs();
std::vector<std::wstring> CollectControlTexts(HWND window);
std::wstring WindowClassName(HWND window);
std::wstring WindowTitle(HWND window);
bool PressClassicRetry(HWND dialog);

}
