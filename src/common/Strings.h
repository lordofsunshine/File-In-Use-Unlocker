#pragma once

#include <string>

namespace fur {

enum class Str {
    AppName,
    AppTitle,
    BtnClose,
    BtnDiagnostics,
    BtnOpenLog,
    BtnCloseAndRetry,
    ChkEnabled,
    ChkAutoStart,
    ChkConfirm,
    ChkForce,
    ChkNotifications,
    ChkVerboseLog,
    ChkAutoRetry,
    LblTimeout,
    LblGracefulTimeout,
    LblLanguage,
    LangAuto,
    LangEnglish,
    LangRussian,
    StatusActive,
    StatusInactive,
    JournalTitle,
    TrayOpen,
    TrayExit,
    TrayEnabled,
    TrayDisabled,
    ConfirmTitle,
    ConfirmIntro,
    ConfirmWarning,
    ForceConfirmWarning,
    ConfirmNoBlockersHint,
    NoBlockersTitle,
    NoBlockersText,
    StillLockedTitle,
    StillLockedText,
    AdminTitle,
    AdminText,
    DoneTitle,
    DoneText,
    ErrorTitle,
    HookErrorText,
    DiagTitle,
    DiagHook,
    DiagOs,
    DiagBuild,
    DiagArch,
    DiagDialogs,
    DiagLogPath,
    AboutTitle,
    TimeoutInvalid,
    GracefulTimeoutInvalid,
    AdminHint,
    Details,
    PathsLabel,
    NoPathsHint,
    JournalRequest,
    JournalRetried,
    JournalClosed,
    JournalNothing,
};

void SetLanguage(const std::wstring& code);
std::wstring ActiveLanguage();
const wchar_t* Text(Str id);

}
