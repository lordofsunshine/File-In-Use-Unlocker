<div align="center">

<img alt="Uninstaller Tool banner" src="https://i.postimg.cc/2SQKzT9D/image.png">

# File In Use Unlocker

**A fourth button in the Windows "File In Use" window: close the process that holds the file and let Windows retry.**

![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-0b6bcb)
![Version](https://img.shields.io/badge/version-v1.0.0-2ea44f)

[English](#english) | [Русский](#russian)

</div>

## English

You try to delete or rename a file, and Windows says the file is open in another program. Usually you have to find that program yourself. This tool adds one more button to that window. The button finds the program, closes it and presses the built in Retry button for you.

The extra button is a real child control of the Windows window. It is not an overlay, not a separate window and not a fake screenshot.

### What it does

- Adds **Close Process and Retry** next to **Try Again** and **Cancel**.
- Finds the holding program through Windows Restart Manager. It does not guess by process name.
- Sends a normal close request first. Forced termination is off by default.
- Never closes Explorer, critical processes, itself, or processes of another user.
- Keeps the Windows wording and language. The button text follows the Windows display language.
- Saves every setting at once. There is no Save button.

### Install

1. Download `FileUnlockRetrySetup.exe` from the [latest release](https://github.com/lordofsunshine/File-In-Use-Unlocker/releases/latest).
2. Run the setup. It needs administrator rights because it installs into `Program Files`.
3. The program starts in the notification area.

Requires 64 bit Windows 10 or Windows 11. 32 bit programs are not supported.

<details>
<summary>Portable use, without the installer</summary>

Copy `FileUnlockRetry.exe` and `FileUnlockHook.dll` into one folder and start the exe. Both files must stay together. The DLL is the window hook library.

</details>

<details>
<summary>How the button gets inside the Windows window</summary>

The modern file operation window of Explorer has the class name `OperationStatusWindow`. Its content is drawn by DirectUI, so a normal dialog template does not work. The program detects the window, loads a small library into the Explorer process and creates a button control inside that window, left of the Retry button.

Old style dialogs with IDs `IDRETRY` and `IDCANCEL` are handled too: the button is added as a real dialog button and the other buttons move right.

More in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

</details>

<details>
<summary>Settings</summary>

- **Add the extra button to the File In Use dialog**: turns the hook on and off.
- **Start with Windows**: adds a `HKCU` Run entry, no service.
- **Ask before a process is closed**: a confirmation with the process list.
- **Allow forced termination when a normal close fails**: `TerminateProcess` as the last step.
- **Show notifications**: tray messages about operations.
- **Detailed logging**: more lines in the log, no file names.
- **Automatically press Retry**: the program presses the Windows Retry button.
- **Wait time** and **normal close time** in milliseconds.
- **Language**: system, English or Russian.

Settings live in `%LOCALAPPDATA%\FileUnlockRetry\settings.ini` and apply immediately.

</details>

<details>
<summary>Limits you should know</summary>

- The hook is 64 bit. It cannot enter 32 bit processes.
- Processes with higher rights, protected processes, system services and processes of other users are not closed. The program reports this in the log.
- A window that was already open before the program started may get the button later or not at all.
- Inside identifiers of the Explorer panel are not documented by Microsoft. A Windows update can break the detection. The program writes a report to the log when this happens.
- The installer is not code signed. SmartScreen may warn on the first run.

</details>

<details>
<summary>Uninstall</summary>

Use Settings, Apps, Installed apps, then Uninstall. Or run `unins000.exe` from the install folder. The uninstaller closes the running copy, removes both files, the shortcuts, the Run entry and the settings folder. If Windows still holds the DLL, the file is deleted at the next restart.

More in [docs/UNINSTALL.md](docs/UNINSTALL.md).

</details>

### Documentation

| File | Content |
|---|---|
| [docs/INSTALL.md](docs/INSTALL.md) | Setup, first run, command line keys |
| [docs/UNINSTALL.md](docs/UNINSTALL.md) | Removal, manual cleanup |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Components, data flow, safety rules |
| [docs/BUILD.md](docs/BUILD.md) | Build with MSVC or MinGW, installer |
| [docs/TESTING.md](docs/TESTING.md) | Tests, manual checks, log reading |
| [docs/CHANGELOG_FIXES.md](docs/CHANGELOG_FIXES.md) | Changes and known gaps |

### License

MIT. See [LICENSE](LICENSE).

---

## Russian

Вы пытаетесь удалить или переименовать файл, а Windows пишет, что файл открыт в другой программе. Обычно эту программу нужно искать самому. Программа добавляет в это окно ещё одну кнопку. Кнопка находит программу, закрывает её и сама нажимает встроенную кнопку «Повторить попытку».

Дополнительная кнопка это настоящий дочерний элемент окна Windows. Это не оверлей, не отдельное окно и не подделка.

### Что делает

- Добавляет **Close Process and Retry** рядом с **Повторить попытку** и **Отмена**.
- Находит удерживающую программу через диспетчер перезапуска Windows, а не по имени процесса.
- Сначала отправляет обычный запрос на закрытие. Принудительное завершение выключено по умолчанию.
- Не закрывает Проводник, критические процессы, саму себя и процессы другого пользователя.
- Сохраняет формулировки и язык Windows. Текст кнопки зависит от языка системы.
- Сохраняет настройки сразу. Кнопки «Сохранить» нет.

### Установка

1. Скачайте `FileUnlockRetrySetup.exe` из [последнего выпуска](https://github.com/lordofsunshine/File-In-Use-Unlocker/releases/latest).
2. Запустите установщик. Нужны права администратора, потому что установка идёт в `Program Files`.
3. Программа запускается в области уведомлений.

Нужна 64 битная Windows 10 или Windows 11. 32 битные программы не поддерживаются.

<details>
<summary>Работа без установщика</summary>

Скопируйте `FileUnlockRetry.exe` и `FileUnlockHook.dll` в одну папку и запустите exe. Оба файла должны лежать вместе. DLL это библиотека перехвата окон.

</details>

<details>
<summary>Как кнопка попадает в окно Windows</summary>

Современное окно файловой операции Проводника имеет класс `OperationStatusWindow`. Его содержимое рисует DirectUI, поэтому обычный шаблон диалога не подходит. Программа находит окно, загружает небольшую библиотеку в процесс Проводника и создаёт кнопку внутри окна, слева от кнопки повтора.

Старые диалоги с кнопками `IDRETRY` и `IDCANCEL` тоже поддерживаются: кнопка добавляется как обычная кнопка диалога, остальные кнопки сдвигаются вправо.

Подробнее: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

</details>

<details>
<summary>Настройки</summary>

- **Добавлять кнопку в окно «Файл уже используется»**: включает и выключает перехват.
- **Запускать вместе с Windows**: запись в `HKCU`, без службы.
- **Спрашивать перед закрытием процесса**: подтверждение со списком процессов.
- **Разрешать принудительное завершение**: `TerminateProcess` как последний шаг.
- **Показывать уведомления**: сообщения в области уведомлений.
- **Подробный журнал**: больше строк в журнале, без имён файлов.
- **Автоматически нажимать «Повторить попытку»**: программа нажимает кнопку Windows.
- **Время ожидания** и **время обычного закрытия** в миллисекундах.
- **Язык**: как в системе, английский или русский.

Настройки лежат в `%LOCALAPPDATA%\FileUnlockRetry\settings.ini` и применяются сразу.

</details>

<details>
<summary>Ограничения</summary>

- Перехват 64 битный. В 32 битные процессы он не попадает.
- Процессы с большими правами, защищённые процессы, системные службы и процессы других пользователей не закрываются. Программа пишет об этом в журнал.
- Окно, открытое до запуска программы, может получить кнопку позже или не получить совсем.
- Внутренние идентификаторы панели Проводника не документированы Microsoft. Обновление Windows может сломать обнаружение. В этом случае программа пишет отчёт в журнал.
- Установщик не подписан. SmartScreen может показать предупреждение при первом запуске.

</details>

<details>
<summary>Удаление</summary>

Откройте «Параметры», «Приложения», «Установленные приложения» и выберите «Удалить». Или запустите `unins000.exe` из папки установки. Деинсталлятор закрывает запущенную копию, удаляет оба файла, ярлыки, запись автозапуска и папку настроек. Если Windows всё ещё держит DLL, файл удаляется при следующей перезагрузке.

Подробнее: [docs/UNINSTALL.md](docs/UNINSTALL.md).

</details>

### Документация

| Файл | Содержание |
|---|---|
| [docs/INSTALL.md](docs/INSTALL.md) | Установка, первый запуск, ключи командной строки |
| [docs/UNINSTALL.md](docs/UNINSTALL.md) | Удаление, ручная очистка |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Компоненты, поток данных, правила безопасности |
| [docs/BUILD.md](docs/BUILD.md) | Сборка в MSVC и MinGW, установщик |
| [docs/TESTING.md](docs/TESTING.md) | Тесты, ручные проверки, чтение журнала |
| [docs/CHANGELOG_FIXES.md](docs/CHANGELOG_FIXES.md) | Изменения и известные пробелы |

### Лицензия

MIT. См. [LICENSE](LICENSE).
