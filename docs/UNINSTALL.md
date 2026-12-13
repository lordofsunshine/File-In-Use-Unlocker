# Uninstall / Удаление

[English](#english) | [Русский](#russian)

## English

### Normal removal

1. Open Settings, Apps, Installed apps.
2. Find **File In Use Unlocker** and choose Uninstall.

You can also run `unins000.exe` from the install folder.

The uninstaller does this:

- asks the running copy to close with `--shutdown`;
- waits up to 5 seconds for the instance mutex to disappear;
- runs `taskkill /IM FileUnlockRetry.exe /T /F` as a safety net;
- removes both program files, the shortcuts and the Run entry;
- removes the Installed apps entry;
- removes the install folder and `%LOCALAPPDATA%\FileUnlockRetry`.

<details>
<summary>What happens when the DLL is still in use</summary>

`FileUnlockHook.dll` can stay loaded in another process, for example a system host, until that process exits. The uninstaller tries to delete the file 20 times with 250 ms pauses. If the file is still locked, Windows schedules the delete for the next restart through `PendingFileRenameOperations`.

The folder disappears after the restart. Until then the file may stay on disk.

</details>

<details>
<summary>Manual removal</summary>

1. Quit the program: right click the tray icon, then Exit. Or run `FileUnlockRetry.exe --shutdown`.
2. If a process stays, end it: `taskkill /IM FileUnlockRetry.exe /F`.
3. Delete the program folder.
4. Delete the value `FileUnlockRetry` in `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run`.
5. Delete `%LOCALAPPDATA%\FileUnlockRetry`.

If the DLL cannot be deleted, sign out and sign in again, then delete the folder.

</details>

<details>
<summary>What stays on the system</summary>

Nothing. The program:

- installs no service and no driver;
- changes no system file and no system DLL;
- creates no scheduled task;
- writes to the registry only the Run value and the Installed apps entry, and both are removed.

The hook lives in memory of running processes only. After the program exits, Windows windows behave as usual.

</details>

## Russian

### Обычное удаление

1. Откройте «Параметры», «Приложения», «Установленные приложения».
2. Найдите **Разблокировщик занятых файлов** и выберите «Удалить».

Можно также запустить `unins000.exe` из папки установки.

Деинсталлятор делает следующее:

- просит запущенную копию закрыться ключом `--shutdown`;
- ждёт до 5 секунд, пока исчезнет мьютекс экземпляра;
- запускает `taskkill /IM FileUnlockRetry.exe /T /F` как страховку;
- удаляет оба файла программы, ярлыки и запись автозапуска;
- удаляет запись из «Установленных приложений»;
- удаляет папку установки и `%LOCALAPPDATA%\FileUnlockRetry`.

<details>
<summary>Что будет, если DLL всё ещё занята</summary>

`FileUnlockHook.dll` может оставаться загруженной в другом процессе, например в системном узле, до его завершения. Деинсталлятор пробует удалить файл 20 раз с паузами по 250 мс. Если файл всё ещё занят, Windows ставит удаление на следующую перезагрузку через `PendingFileRenameOperations`.

Папка исчезнет после перезагрузки. До этого файл может оставаться на диске.

</details>

<details>
<summary>Ручное удаление</summary>

1. Выйдите из программы: правой кнопкой по значку, затем «Выход». Или выполните `FileUnlockRetry.exe --shutdown`.
2. Если процесс остался, завершите его: `taskkill /IM FileUnlockRetry.exe /F`.
3. Удалите папку программы.
4. Удалите параметр `FileUnlockRetry` в `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run`.
5. Удалите `%LOCALAPPDATA%\FileUnlockRetry`.

Если DLL не удаляется, выйдите из системы и войдите снова, затем удалите папку.

</details>

<details>
<summary>Что остаётся в системе</summary>

Ничего. Программа:

- не устанавливает службу и драйверы;
- не меняет системные файлы и системные DLL;
- не создаёт задачи планировщика;
- пишет в реестр только параметр автозапуска и запись «Установленных приложений», и оба удаляются.

Перехват живёт только в памяти запущенных процессов. После выхода программы окна Windows работают как обычно.

</details>
