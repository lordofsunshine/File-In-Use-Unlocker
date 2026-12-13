# Changes / Изменения

[English](#english) | [Русский](#russian)

## English

### v1.0.0

First public release.

<details>
<summary>Interface and behaviour</summary>

- The button is created inside the real File In Use window, left of the Retry button.
- Works with `OperationStatusWindow` and with classic `#32770` dialogs that have `IDRETRY` and `IDCANCEL`.
- Detection uses UI Automation identifiers, not window text, so it does not depend on the Windows language.
- The button text follows the Windows display language. English is the fallback.
- Settings apply at once. The Save button was removed.
- Numeric fields save after a short pause and when the field loses focus.
- The settings window has a detailed log switch and a normal close timeout.
- Tray icon, log folder button and diagnostics report.

</details>

<details>
<summary>Safety</summary>

- The click request goes through a named pipe instead of `WM_COPYDATA`. The server checks the client PID, the Explorer path, the user, the session, the message size, the dialog type, the window owner and the child button.
- Button commands inside Explorer are accepted only from the main program window with the expected path, user and session.
- Process start time and critical status are checked before `WM_CLOSE` and before `TerminateProcess`.
- Unknown, protected, critical, system and foreign processes are skipped.
- Forced termination is off by default and needs a separate confirmation for each process.
- The unsafe search by process name was removed. Folder scans are time limited and do not follow reparse points.
- An unclear file state stops the automatic retry.
- The request queue is bounded and one window cannot send two requests at once.
- UI Automation calls have timeouts, COM runs in MTA, and the program no longer steals focus.

</details>

<details>
<summary>Files, settings and build</summary>

- Settings are written through a temporary file, with locks on shared settings and language.
- Logs are split per process, control characters are stripped, rotation reopens the file and cuts on a UTF-8 line boundary.
- Path normalization and `REG_EXPAND_SZ` reading were fixed.
- The DLL version is checked on load. Builds are limited to x64. MSVC uses the static CRT, MinGW uses `-static`.
- Installer paths match the program. Busy files are replaced at reboot and the 64 bit registry view is used.
- The uninstaller closes the running copy, retries file deletion and schedules the rest for the next restart.
- Tests are registered in CTest and cover IPC and settings limits.

</details>

<details>
<summary>Known gaps</summary>

- The MSVC build path is present but the release binaries were built with MinGW-w64.
- The button is created on a receiver thread inside the owner process, not on the original UI thread. Focus behaviour needs a check on real dialogs.
- The panel identifier is not documented by Microsoft and may change after a Windows update.
- Dark theme and mixed DPI setups need a manual check.
- The installer is not code signed.

</details>

## Russian

### v1.0.0

Первый публичный выпуск.

<details>
<summary>Интерфейс и поведение</summary>

- Кнопка создаётся внутри настоящего окна «Файл уже используется», слева от кнопки повтора.
- Поддерживаются `OperationStatusWindow` и классические диалоги `#32770` с `IDRETRY` и `IDCANCEL`.
- Обнаружение идёт по идентификаторам UI Automation, а не по тексту окна, поэтому язык Windows не важен.
- Текст кнопки зависит от языка системы. Английский используется как запасной.
- Настройки применяются сразу. Кнопка «Сохранить» убрана.
- Числовые поля сохраняются после короткой паузы и при уходе из поля.
- В окне настроек есть подробный журнал и время обычного закрытия.
- Значок в области уведомлений, кнопка папки журнала и отчёт диагностики.

</details>

<details>
<summary>Безопасность</summary>

- Запрос на нажатие идёт по именованному каналу вместо `WM_COPYDATA`. Сервер проверяет PID клиента, путь Проводника, пользователя, сеанс, размер сообщения, тип диалога, владельца окна и дочернюю кнопку.
- Команды кнопке внутри Проводника принимаются только от окна основной программы с ожидаемым путём, пользователем и сеансом.
- Время создания и критичность процесса проверяются перед `WM_CLOSE` и перед `TerminateProcess`.
- Неизвестные, защищённые, критические, системные и чужие процессы пропускаются.
- Принудительное завершение выключено по умолчанию и требует отдельного подтверждения для каждого процесса.
- Небезопасный поиск по имени процесса удалён. Сканирование папок ограничено по времени и не идёт по точкам повторной обработки.
- Неясное состояние файла останавливает автоматический повтор.
- Очередь запросов ограничена, одно окно не может отправить два запроса сразу.
- У вызовов UI Automation есть тайм-ауты, COM работает в MTA, программа больше не перехватывает фокус.

</details>

<details>
<summary>Файлы, настройки и сборка</summary>

- Настройки пишутся через временный файл, общие настройки и язык защищены блокировками.
- Журналы разделены по процессам, управляющие символы удаляются, ротация переоткрывает файл и режет по границе строки UTF-8.
- Исправлены нормализация путей и чтение `REG_EXPAND_SZ`.
- Версия DLL проверяется при загрузке. Сборка только x64. MSVC использует статический CRT, MinGW использует `-static`.
- Пути установщика совпадают с программой. Занятые файлы заменяются при перезагрузке, используется 64 битный вид реестра.
- Деинсталлятор закрывает запущенную копию, повторяет удаление файлов и ставит остальное на следующую перезагрузку.
- Тесты зарегистрированы в CTest и покрывают канал и границы настроек.

</details>

<details>
<summary>Известные пробелы</summary>

- Сборка MSVC описана, но выпущенные файлы собраны в MinGW-w64.
- Кнопка создаётся в потоке-приёмнике внутри процесса владельца, а не в исходном UI потоке. Поведение фокуса нужно проверять на настоящих диалогах.
- Идентификатор панели не документирован Microsoft и может измениться после обновления Windows.
- Тёмная тема и разный масштаб мониторов требуют ручной проверки.
- Установщик не подписан.

</details>
