# Architecture / Архитектура

[English](#english) | [Русский](#russian)

## English

### What creates the File In Use window

The file operation window of modern Explorer has the class `OperationStatusWindow`. DirectUI draws its content, and the interrupt panel with **Try Again** and **Cancel** is a set of DirectUI elements, not child windows. The Retry element has the UI Automation identifier `eltInterruptRetryBtn`, so the panel can be found without reading text and without depending on the Windows language.

This means three things:

- the window is not a `#32770` dialog;
- a dialog template cannot add a control to it;
- the practical way to get a real button inside is to create a child window in the process that owns the window.

A second adapter handles classic `#32770` dialogs with `IDRETRY` and `IDCANCEL`. There the button is a normal dialog button, and the other buttons move right.

Dialogs that only look like system ones are left alone. They are rejected when they do not have both expected button IDs.

### How the code reaches Explorer

The program uses a documented Windows feature, the global `WH_CBT` hook (`SetWindowsHookEx`). Windows loads `FileUnlockHook.dll` into a GUI process when that process creates a window. The library does interface work only:

- creates a hidden command window;
- creates and places the extra button;
- sends the click to the main program through a named pipe.

The main program checks the client process ID, the user, the session, the Explorer path and the window ownership. Process search, process closing and the Retry press happen in the main program, never in Explorer, so a fault there cannot damage the shell.

<details>
<summary>Components</summary>

| Part | Files | Role |
|---|---|---|
| Core | `src/app/main.cpp`, `src/app/IpcServer.cpp` | message loop, tray icon, hidden window, named pipe server, hook install |
| Detection | `src/app/UnlockService.cpp`, `src/common/UiaUtil.cpp` | window and panel search, Retry button check |
| Interface | `src/hook/hookdll.cpp` | button inside the window, theme, font, DPI, placement |
| Process lookup | `src/common/ProcessUtils.cpp` | Restart Manager with user, session, start time and critical process checks |
| Process closing | `src/common/ProcessUtils.cpp` | `WM_CLOSE`, then `TerminateProcess` after checks |
| Retry | `src/app/UnlockService.cpp` | UI Automation `Invoke`, then `BM_CLICK` without sending the command twice |
| Settings | `src/common/Settings.cpp` | `%LOCALAPPDATA%\FileUnlockRetry\settings.ini` |
| Language | `src/common/Strings.cpp` | English and Russian, chosen by system language |
| Log | `src/common/Log.cpp`, `src/app/MainWindow.cpp` | `application.log`, diagnostics report |

</details>

<details>
<summary>Data flow</summary>

1. The program starts `UnlockService` in its own thread and installs the hook.
2. Every two seconds the service looks for `OperationStatusWindow` windows and `#32770` dialogs with `IDRETRY` and `IDCANCEL`.
3. For an interrupt panel it checks `eltInterruptRetryBtn` through UI Automation.
4. The hook notices a matching dialog and starts a hidden receiver window in that process.
5. The main program sends a command to add the button.
6. Next to a DirectUI panel the button sits left of Retry and does not cover it. In a classic dialog the original buttons move and the dialog grows.
7. A click goes to the main program through the named pipe. The server checks the real client process, the user, the session, the Explorer path and the link between the button and the dialog.
8. The program reads the panel texts, takes the selected Explorer items and asks Restart Manager for the holding processes.
9. If confirmation is on, a system dialog shows the process list.
10. Each process gets `WM_CLOSE`. Forced termination runs only when the setting allows it and the user confirms it for that process.
11. The program checks that the file can be opened for delete access with read, write and delete sharing. Access errors that make the state unclear stop the wait and go to the log.
12. The built in Retry button is pressed, and Explorer repeats the original operation.

</details>

<details>
<summary>Safety rules</summary>

- The program never closes itself, `explorer.exe`, processes with PID 4 or lower, critical processes, processes of another session and processes of another user.
- If identity or critical status cannot be checked, the process is skipped.
- The process start time is checked before closing, so a reused PID is not hit.
- `TerminateProcess` runs only after a failed normal close, with the setting on and a separate confirmation.
- Confirmation is on by default. Forced termination shows a data loss warning.
- The automatic Retry press can be turned off. One request gets at most one press.

</details>

<details>
<summary>Known limits</summary>

1. **64 bit only.** A 64 bit hook cannot enter 32 bit processes.
2. **Hook scope.** Windows loads the DLL into matching GUI processes of the current desktop. The receiver window appears only when a matching dialog is found, but the DLL load itself is part of `WH_CBT`.
3. **Rights.** A process with higher rights cannot be closed unless the program runs as administrator.
4. **Protected processes** (anti cheat, browser guards) cannot be closed. The program says so.
5. **Windows opened earlier.** The library is not in the process yet, so the button may appear only after the next matching window event.
6. **DirectUI identifiers** are not documented. A Windows update can break panel detection. The program checks the identifier and writes a report; it does not use addresses or build numbers.
7. **Dark theme.** The button uses the system `BUTTON` theme. In dark mode it gets a dark look, but it may not match DirectUI drawing exactly.
8. **DPI.** Sizes and fonts use the window DPI. Mixed monitor scaling needs a manual check.
9. **Window polling** runs every two seconds. It is cheap, but it is not event driven.
10. **Explorer restart** unloads the DLL. The hook stays installed and the button returns after the restart.
11. **File path detection.** The interrupt panel often hides the full path. The program matches the panel text with the selected Explorer items and accepts a single clear match only. A name match is accepted only when exactly one candidate exists.
12. **Code signing.** For public distribution you need a code signing certificate. None is included.
13. **No third party modifiers.** Windhawk and similar tools are not needed.

</details>

## Russian

### Что создаёт окно «Файл уже используется»

Окно файловой операции современного Проводника имеет класс `OperationStatusWindow`. Содержимое рисует DirectUI, а панель прерывания с кнопками «Повторить попытку» и «Отмена» это набор элементов DirectUI, а не дочерних окон. У элемента повтора есть идентификатор UI Automation `eltInterruptRetryBtn`, поэтому панель можно найти без чтения текста и без привязки к языку Windows.

Отсюда три вывода:

- окно не является диалогом `#32770`;
- шаблон диалога не может добавить в него элемент;
- практичный способ получить настоящую кнопку внутри это создать дочернее окно в процессе, которому принадлежит окно.

Отдельный адаптер работает с классическими диалогами `#32770` и кнопками `IDRETRY` и `IDCANCEL`. Там кнопка становится обычной кнопкой диалога, а остальные кнопки сдвигаются вправо.

Диалоги, которые только похожи на системные, не трогаются. Они отклоняются, если у них нет обоих нужных идентификаторов кнопок.

### Как код попадает в Проводник

Программа использует документированную возможность Windows, глобальный перехватчик `WH_CBT` (`SetWindowsHookEx`). Windows загружает `FileUnlockHook.dll` в GUI процесс, когда тот создаёт окно. Библиотека делает только интерфейсную работу:

- создаёт скрытое окно команд;
- создаёт и размещает дополнительную кнопку;
- передаёт нажатие в основную программу через именованный канал.

Основная программа проверяет идентификатор процесса клиента, пользователя, сеанс, путь Проводника и принадлежность окон. Поиск процессов, закрытие и нажатие «Повторить попытку» выполняются в основной программе, а не в Проводнике, поэтому ошибка там не может повредить оболочку.

<details>
<summary>Компоненты</summary>

| Часть | Файлы | Задача |
|---|---|---|
| Ядро | `src/app/main.cpp`, `src/app/IpcServer.cpp` | цикл сообщений, значок, скрытое окно, сервер канала, установка перехвата |
| Обнаружение | `src/app/UnlockService.cpp`, `src/common/UiaUtil.cpp` | поиск окна и панели, проверка кнопки повтора |
| Интерфейс | `src/hook/hookdll.cpp` | кнопка в окне, тема, шрифт, DPI, размещение |
| Поиск процессов | `src/common/ProcessUtils.cpp` | диспетчер перезапуска с проверками пользователя, сеанса, времени создания и критичности |
| Закрытие процессов | `src/common/ProcessUtils.cpp` | `WM_CLOSE`, затем `TerminateProcess` после проверок |
| Повтор | `src/app/UnlockService.cpp` | UI Automation `Invoke`, затем `BM_CLICK` без повторной отправки команды |
| Настройки | `src/common/Settings.cpp` | `%LOCALAPPDATA%\FileUnlockRetry\settings.ini` |
| Язык | `src/common/Strings.cpp` | английский и русский, выбор по языку системы |
| Журнал | `src/common/Log.cpp`, `src/app/MainWindow.cpp` | `application.log`, отчёт диагностики |

</details>

<details>
<summary>Поток данных</summary>

1. Программа запускает `UnlockService` в своём потоке и ставит перехват.
2. Раз в две секунды служба ищет окна `OperationStatusWindow` и диалоги `#32770` с `IDRETRY` и `IDCANCEL`.
3. Для панели прерывания проверяется `eltInterruptRetryBtn` через UI Automation.
4. Перехватчик замечает подходящий диалог и запускает скрытое окно-приёмник в его процессе.
5. Основная программа отправляет команду добавить кнопку.
6. Рядом с панелью DirectUI кнопка стоит слева от повтора и не перекрывает его. В классическом диалоге исходные кнопки сдвигаются, а окно расширяется.
7. Нажатие уходит в основную программу по именованному каналу. Сервер проверяет реальный процесс клиента, пользователя, сеанс, путь Проводника и связь кнопки с диалогом.
8. Программа читает тексты панели, берёт выбранные элементы Проводника и спрашивает диспетчер перезапуска о процессах.
9. Если подтверждение включено, системный диалог показывает список процессов.
10. Каждый процесс получает `WM_CLOSE`. Принудительное завершение выполняется только если это разрешено настройкой и подтверждено для процесса.
11. Программа проверяет, что файл открывается с правом удаления и общим доступом на чтение, запись и удаление. Ошибки доступа, при которых состояние неясно, останавливают ожидание и попадают в журнал.
12. Нажимается встроенная кнопка «Повторить попытку», и Проводник повторяет исходную операцию.

</details>

<details>
<summary>Правила безопасности</summary>

- Программа не закрывает себя, `explorer.exe`, процессы с PID 4 и ниже, критические процессы, процессы другого сеанса и другого пользователя.
- Если нельзя проверить личность или критичность процесса, процесс пропускается.
- Перед закрытием проверяется время создания процесса, чтобы не попасть в процесс с тем же PID.
- `TerminateProcess` выполняется только после неудачного обычного закрытия, при включённой настройке и отдельном подтверждении.
- Подтверждение включено по умолчанию. При принудительном завершении показывается предупреждение о потере данных.
- Автоматическое нажатие «Повторить попытку» можно отключить. На один запрос делается не больше одного нажатия.

</details>

<details>
<summary>Известные ограничения</summary>

1. **Только 64 бита.** 64 битный перехватчик не попадает в 32 битные процессы.
2. **Область перехвата.** Windows загружает DLL в подходящие GUI процессы текущего рабочего стола. Окно-приёмник появляется только при подходящем диалоге, но сама загрузка DLL это свойство `WH_CBT`.
3. **Права.** Процесс с большими правами не закрыть, если программа запущена без прав администратора.
4. **Защищённые процессы** (античиты, защита браузеров) не закрываются. Программа сообщает об этом.
5. **Окна, открытые раньше.** Библиотеки ещё нет в процессе, поэтому кнопка может появиться только после следующего подходящего события окна.
6. **Идентификаторы DirectUI** не документированы. Обновление Windows может сломать обнаружение панели. Программа проверяет идентификатор и пишет отчёт, адреса и номера сборок не используются.
7. **Тёмная тема.** Кнопка использует системную тему `BUTTON`. В тёмном режиме она получает тёмный вид, но может не совпадать с отрисовкой DirectUI.
8. **DPI.** Размеры и шрифты считаются от DPI окна. Разный масштаб мониторов нужно проверять вручную.
9. **Опрос окон** идёт раз в две секунды. Это дешёво, но не событийно.
10. **Перезапуск Проводника** выгружает DLL. Перехват остаётся установленным, и кнопка возвращается после перезапуска.
11. **Определение пути.** Панель прерывания часто скрывает полный путь. Программа сопоставляет текст панели с выбранными элементами Проводника и принимает только однозначное совпадение. Совпадение по имени допускается только при единственном кандидате.
12. **Подпись кода.** Для публичного распространения нужен сертификат подписи. В поставке его нет.
13. **Сторонние модификаторы** вроде Windhawk не нужны.

</details>
