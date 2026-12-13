#pragma once

#include <string>

namespace fur {

enum class LogLevel {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
};

void LogInit(const std::wstring& directory, bool verbose, const std::wstring& fileName = L"application.log");
void LogShutdown();
void LogSetVerbose(bool verbose);
bool LogIsVerbose();
void LogWrite(LogLevel level, const wchar_t* format, ...);
std::wstring LogFilePath();
std::wstring LogDirectory();

}
