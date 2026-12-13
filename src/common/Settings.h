#pragma once

#include <string>

namespace fur {

struct Settings {
    bool enabled = true;
    bool autoStart = false;
    bool requireConfirmation = true;
    bool allowForceTerminate = false;
    bool notifications = true;
    bool verboseLog = false;
    int waitTimeoutMs = 8000;
    int gracefulTimeoutMs = 3000;
    int maxRetries = 1;
    std::wstring language = L"auto";
};

class SettingsStore {
public:
    SettingsStore();
    Settings Load() const;
    bool Save(const Settings& settings) const;
    std::wstring Path() const;
    bool Exists() const;

private:
    std::wstring path_;
};

void Sanitize(Settings& settings);

}
