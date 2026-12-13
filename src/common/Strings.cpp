#include "Strings.h"

#include "WinUtil.h"

#include <windows.h>
#include <iterator>

namespace fur {

namespace {

struct Entry {
    Str id;
    const wchar_t* en;
    const wchar_t* ru;
};

const Entry kEntries[] = {
    {Str::AppName, L"File In Use Unlocker", L"Разблокировщик занятых файлов"},
    {Str::AppTitle, L"File In Use Unlocker", L"Разблокировщик занятых файлов"},
    {Str::BtnClose, L"Close", L"Закрыть"},
    {Str::BtnDiagnostics, L"Diagnostics", L"Диагностика"},
    {Str::BtnOpenLog, L"Open log folder", L"Открыть папку журнала"},
    {Str::BtnCloseAndRetry, L"Close Process and Retry", L"Закрыть процесс и повторить попытку"},
    {Str::ChkEnabled, L"Add the extra button to the File In Use dialog", L"Добавлять кнопку в окно «Файл уже используется»"},
    {Str::ChkAutoStart, L"Start with Windows", L"Запускать вместе с Windows"},
    {Str::ChkConfirm, L"Ask before a process is closed", L"Спрашивать перед закрытием процесса"},
    {Str::ChkForce, L"Allow forced termination when a normal close fails", L"Разрешать принудительное завершение, если обычное закрытие не удалось"},
    {Str::ChkNotifications, L"Show notifications", L"Показывать уведомления"},
    {Str::ChkVerboseLog, L"Detailed logging", L"Подробный журнал"},
    {Str::ChkAutoRetry, L"Automatically press Retry", L"Автоматически нажимать «Повторить попытку»"},
    {Str::LblTimeout, L"Wait for the file to be released, ms", L"Ожидание освобождения файла, мс"},
    {Str::LblGracefulTimeout, L"Wait for normal process close, ms", L"Ожидание обычного закрытия процесса, мс"},
    {Str::LblLanguage, L"Language", L"Язык"},
    {Str::LangAuto, L"System language", L"Как в системе"},
    {Str::LangEnglish, L"English", L"English"},
    {Str::LangRussian, L"Russian", L"Русский"},
    {Str::StatusActive, L"Modification active", L"Модификация включена"},
    {Str::StatusInactive, L"Modification off", L"Модификация выключена"},
    {Str::JournalTitle, L"Recent operations", L"Последние операции"},
    {Str::TrayOpen, L"Open settings", L"Открыть настройки"},
    {Str::TrayExit, L"Exit", L"Выход"},
    {Str::TrayEnabled, L"Extra button on", L"Дополнительная кнопка включена"},
    {Str::TrayDisabled, L"Extra button off", L"Дополнительная кнопка выключена"},
    {Str::ConfirmTitle, L"Item is in use", L"Элемент используется"},
    {Str::ConfirmIntro, L"These processes hold the item:", L"Эти процессы удерживают элемент:"},
    {Str::ConfirmWarning, L"The application will receive a close request. If forced termination is enabled, unsaved data may be lost.", L"Приложение получит запрос на закрытие. Если разрешено принудительное завершение, несохранённые данные могут быть потеряны."},
    {Str::ForceConfirmWarning, L"The process did not close normally. Force termination may cause loss of unsaved data. Terminate it now?", L"Процесс не закрылся обычным способом. Принудительное завершение может привести к потере несохранённых данных. Завершить его?"},
    {Str::ConfirmNoBlockersHint, L"No holder was found. Try the Retry button in the dialog.", L"Диспетчер перезапуска Windows не сообщил о блокирующем процессе. Элемент может удерживаться системным компонентом или процессом, который Windows не предоставила."},
    {Str::NoBlockersTitle, L"No blocking process found", L"Блокирующий процесс не найден"},
    {Str::NoBlockersText, L"Windows Restart Manager did not report a process that can be safely identified as holding this item. Close the application manually or select the exact file in Explorer and try again.", L"Диспетчер перезапуска Windows не сообщил о процессе, который можно надёжно определить как блокирующий этот элемент. Закройте приложение вручную или выберите точный файл в Проводнике и повторите попытку."},
    {Str::StillLockedTitle, L"The item is still in use", L"Элемент всё ещё используется"},
    {Str::StillLockedText, L"The item is still in use, or Windows could not verify its state because access was denied. Close the remaining application or check file permissions.", L"Элемент всё ещё используется либо Windows не удалось проверить его состояние из-за отказа в доступе. Закройте приложение или проверьте права на файл."},
    {Str::AdminTitle, L"Administrator rights needed", L"Нужны права администратора"},
    {Str::AdminText, L"Windows denied access to this process. Restart the program as administrator to close it.", L"Windows запретила доступ к этому процессу. Перезапустите программу от имени администратора, чтобы закрыть его."},
    {Str::DoneTitle, L"Done", L"Готово"},
    {Str::DoneText, L"The retry request was sent to the dialog.", L"Запрос на повторную попытку отправлен в окно."},
    {Str::ErrorTitle, L"Error", L"Ошибка"},
    {Str::HookErrorText, L"The dialog hook could not be installed. The extra button is not available.", L"Не удалось установить перехват окон. Дополнительная кнопка недоступна."},
    {Str::DiagTitle, L"Diagnostics", L"Диагностика"},
    {Str::DiagHook, L"Dialog hook", L"Перехват окон"},
    {Str::DiagOs, L"Windows version", L"Версия Windows"},
    {Str::DiagBuild, L"Build", L"Сборка"},
    {Str::DiagArch, L"Architecture", L"Архитектура"},
    {Str::DiagDialogs, L"Open file operation dialogs", L"Открытые окна файловых операций"},
    {Str::DiagLogPath, L"Log file", L"Файл журнала"},
    {Str::AboutTitle, L"About", L"О программе"},
    {Str::TimeoutInvalid, L"The wait time must be a number from 1000 to 600000.", L"Время ожидания должно быть числом от 1000 до 600000."},
    {Str::GracefulTimeoutInvalid, L"The normal close wait must be a number from 500 to 30000.", L"Время обычного закрытия должно быть числом от 500 до 30000."},
    {Str::AdminHint, L"cannot be force-terminated with the current permissions", L"нельзя принудительно завершить с текущими правами"},
    {Str::Details, L"Details", L"Подробности"},
    {Str::PathsLabel, L"Items from the file operation:", L"Элементы файловой операции:"},
    {Str::NoPathsHint, L"The dialog does not show a file path. A process could not be matched reliably.", L"В окне нет пути к файлу. Надёжно определить блокирующий процесс не удалось."},
    {Str::JournalRequest, L"Request received from the File In Use dialog", L"Получен запрос из окна «Файл уже используется»"},
    {Str::JournalRetried, L"Retry was pressed in the dialog", L"В окне нажата кнопка «Повторить попытку»"},
    {Str::JournalClosed, L"Closed", L"Закрыт"},
    {Str::JournalNothing, L"No blocking process was found", L"Блокирующий процесс не найден"},
};

std::wstring g_language = L"en";
SRWLOCK g_languageLock = SRWLOCK_INIT;

bool IsRussianSystem()
{
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN;
}

}

void SetLanguage(const std::wstring& code)
{
    std::wstring language;
    if (EqualsNoCase(code, L"ru")) {
        language = L"ru";
    } else if (EqualsNoCase(code, L"en")) {
        language = L"en";
    } else {
        language = IsRussianSystem() ? L"ru" : L"en";
    }
    AcquireSRWLockExclusive(&g_languageLock);
    g_language = language;
    ReleaseSRWLockExclusive(&g_languageLock);
}

std::wstring ActiveLanguage()
{
    AcquireSRWLockShared(&g_languageLock);
    const std::wstring language = g_language;
    ReleaseSRWLockShared(&g_languageLock);
    return language;
}

const wchar_t* Text(Str id)
{
    AcquireSRWLockShared(&g_languageLock);
    const bool russian = g_language == L"ru";
    ReleaseSRWLockShared(&g_languageLock);
    for (const Entry& entry : kEntries) {
        if (entry.id == id) {
            return russian ? entry.ru : entry.en;
        }
    }
    return L"";
}

}
