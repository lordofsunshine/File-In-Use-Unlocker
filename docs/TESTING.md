# Testing / Тестирование

[English](#english) | [Русский](#russian)

## English

### Automatic tests

```
fur_tests.exe
```

The suite checks settings limits, string and path helpers, the presence of every interface string in English and Russian, the exact button text in both languages, language selection, file lock detection with the wait loop, and the safety rules for critical processes, Explorer and the program itself.

Exit code 0 means all checks passed.

<details>
<summary>End to end check with the test dialog</summary>

```
mock_dialog.exe      creates a file, starts mock_locker.exe, shows a File In Use dialog
FileUnlockRetry.exe
```

Expected result:

1. an extra button appears in the dialog before **Try Again** and **Cancel**;
2. a click closes `mock_locker.exe` and presses **Try Again**;
3. the dialog closes and `%TEMP%\fur_mock_target.txt` is gone;
4. the log shows the process from Restart Manager and a Retry press entry.

</details>

<details>
<summary>Manual check matrix</summary>

Run these on each Windows build you support.

| Check | Result |
|---|---|
| Delete a file opened in Notepad | |
| Rename and move a locked file | |
| Two processes hold one file | |
| Holding process runs as administrator | |
| Process with unsaved data (Word, Excel) | |
| File held by a system service | |
| File on a network share | |
| File on a removable disk | |
| Scale 100, 125, 150 and 200 percent | |
| Windows language: Russian, English, other (expect English) | |
| Light and dark app theme | |
| Dialog appears again after a failed retry | |
| Dialog was already open before the program started | |
| File stays locked after the process closed | |
| No holding process found | |
| Several dialogs in a row | |
| Explorer restart while the program runs | |
| Uninstall and install again | |
| Work after a Windows update | |
| Autostart after a reboot | |

</details>

<details>
<summary>When something goes wrong</summary>

1. Open `%LOCALAPPDATA%\FileUnlockRetry\application.log`. The hook libraries write to `hook-<PID>.log` in the same folder.
2. Click **Diagnostics** in the settings window. It shows the hook state, the Windows version, the build and the number of open operation windows.
3. Turn on **Detailed logging** for more lines. Text lengths and check results are logged, file paths and window texts are not.

If the operation window count is above zero but the button is missing, the UI Automation identifier of the panel has probably changed. The log then contains `retry element was not found`.

</details>

## Russian

### Автоматические тесты

```
fur_tests.exe
```

Набор проверяет границы настроек, работу со строками и путями, наличие всех строк интерфейса на английском и русском, точный текст кнопки на двух языках, выбор языка, определение блокировки файла с ожиданием и правила безопасности для критических процессов, Проводника и самой программы.

Код возврата 0 означает, что все проверки прошли.

<details>
<summary>Сквозная проверка с тестовым диалогом</summary>

```
mock_dialog.exe      создаёт файл, запускает mock_locker.exe, показывает диалог File In Use
FileUnlockRetry.exe
```

Ожидаемый результат:

1. в диалоге появляется дополнительная кнопка перед **Try Again** и **Cancel**;
2. нажатие закрывает `mock_locker.exe` и нажимает **Try Again**;
3. диалог закрывается, файла `%TEMP%\fur_mock_target.txt` больше нет;
4. в журнале есть процесс из диспетчера перезапуска и запись о нажатии повтора.

</details>

<details>
<summary>Матрица ручных проверок</summary>

Проверяйте на каждой поддерживаемой сборке Windows.

| Проверка | Результат |
|---|---|
| Удаление файла, открытого в Блокноте | |
| Переименование и перемещение занятого файла | |
| Один файл держат два процесса | |
| Удерживающий процесс запущен от администратора | |
| Процесс с несохранёнными данными (Word, Excel) | |
| Файл держит системная служба | |
| Файл в сетевой папке | |
| Файл на съёмном диске | |
| Масштаб 100, 125, 150 и 200 процентов | |
| Язык Windows: русский, английский, другой (ожидается английский) | |
| Светлая и тёмная тема приложений | |
| Диалог появился снова после неудачного повтора | |
| Диалог был открыт до запуска программы | |
| Файл остался занятым после закрытия процесса | |
| Удерживающий процесс не найден | |
| Несколько диалогов подряд | |
| Перезапуск Проводника при работающей программе | |
| Удаление и повторная установка | |
| Работа после обновления Windows | |
| Автозапуск после перезагрузки | |

</details>

<details>
<summary>Если что-то не работает</summary>

1. Откройте `%LOCALAPPDATA%\FileUnlockRetry\application.log`. Библиотеки перехвата пишут в `hook-<PID>.log` в той же папке.
2. Нажмите **Диагностика** в окне настроек. Там состояние перехвата, версия Windows, сборка и число открытых окон операций.
3. Включите **Подробный журнал** для большей детализации. В журнал попадают длины текстов и результаты проверок, но не пути файлов и не тексты окон.

Если число окон операции больше нуля, а кнопки нет, скорее всего изменился идентификатор UI Automation панели. В журнале будет строка `retry element was not found`.

</details>
