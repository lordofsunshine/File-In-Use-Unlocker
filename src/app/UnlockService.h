#pragma once

#include "../common/Ipc.h"
#include "../common/ProcessUtils.h"
#include "../common/UiaUtil.h"

#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <set>
#include <thread>
#include <vector>

namespace fur {

class Application;

class UnlockService {
public:
    UnlockService();
    ~UnlockService();

    bool Start(Application& app);
    void Stop();
    bool Submit(DialogKind kind, HWND dialog, DWORD clientPid);

private:
    struct Request {
        DialogKind kind = DialogKind::StatusWindow;
        HWND dialog = nullptr;
        DWORD clientPid = 0;
        FILETIME clientCreationTime = {};
    };

    void ThreadMain();
    void Process(const Request& request);
    bool AskConfirmation(HWND owner, const std::vector<Blocker>& blockers, const std::wstring& details);
    bool AskForceTermination(HWND owner, const Blocker& blocker);
    void Housekeeping();
    void ShowMessage(HWND owner, const wchar_t* instruction, const wchar_t* content, bool warning);

    Application* app_ = nullptr;
    std::thread thread_;
    std::atomic<DWORD> workerThreadId_{0};
    std::mutex mutex_;
    std::condition_variable signal_;
    std::queue<Request> queue_;
    std::set<HWND> submittedDialogs_;
    std::atomic<bool> running_{false};
    struct Patched {
        HWND dialog = nullptr;
        HWND button = nullptr;
        DialogKind kind = DialogKind::StatusWindow;
        DWORD pid = 0;
        FILETIME creationTime = {};
    };
    void TrackPatchedDialog(HWND dialog, DialogKind kind);
    bool IsPatchedDialogCurrent(const Patched& patched) const;
    std::vector<Patched> patched_;
    Automation* automation_ = nullptr;
    unsigned long long nextProbe_ = 0;
};

}
