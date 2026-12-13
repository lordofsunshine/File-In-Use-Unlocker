#pragma once

#include <windows.h>
#include <atomic>
#include <thread>

namespace fur {

class UnlockService;

class IpcServer {
public:
    IpcServer() = default;
    ~IpcServer();
    IpcServer(const IpcServer&) = delete;
    IpcServer& operator=(const IpcServer&) = delete;

    bool Start(UnlockService& service);
    void Stop();

private:
    void ThreadMain();

    UnlockService* service_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    HANDLE readyEvent_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{false};
};

}
