# Installation / Установка

[English](#english) | [Русский](#russian)

## English

### With the installer

1. Run `FileUnlockRetrySetup.exe`.
2. Keep the default folder `C:\Program Files\FileUnlockRetry` or pick another one.
3. The setup copies `FileUnlockRetry.exe` and `FileUnlockHook.dll`, adds a Start menu shortcut and an entry in Installed apps.
4. At the end the program starts in the notification area.

The setup needs administrator rights. A running copy is closed first, so an upgrade over the old version works.

The setup also writes `AllowForceTerminate=1` to `%LOCALAPPDATA%\FileUnlockRetry\settings.ini`. This is the only setting it changes.

<details>
<summary>Silent install</summary>

```
FileUnlockRetrySetup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
```

Exit code 0 means success. Add `/LOG="C:\path\install.log"` to get a log file.

</details>

<details>
<summary>Portable copy</summary>

1. Copy `FileUnlockRetry.exe` and `FileUnlockHook.dll` into one folder, for example `C:\Tools\FileUnlockRetry`.
2. Start `FileUnlockRetry.exe`.
3. Turn on **Start with Windows** in the settings if you need it.

The two files must stay together. The program refuses to work without the DLL.

</details>

<details>
<summary>First run</summary>

- With the `--tray` key the program starts without a window. The setup uses this key.
- The status line shows **Modification active** when the hook is installed.
- Every switch applies at once. There is no Save button.
- If the hook fails, the reason is in `%LOCALAPPDATA%\FileUnlockRetry\application.log`.

</details>

<details>
<summary>Command line keys</summary>

| Key | Meaning |
|---|---|
| `--tray` | Start without a window, tray icon only |
| `--shutdown` | Close the running copy and exit. The setup and the uninstaller use it |

</details>

<details>
<summary>Autostart</summary>

Autostart is a value named `FileUnlockRetry` in `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run`. The command is `"<path>\FileUnlockRetry.exe" --tray`. No service is created. The uninstaller removes this value.

</details>

<details>
<summary>Requirements</summary>

- 64 bit Windows 10 or 64 bit Windows 11.
- No other runtime, no .NET, no Visual C++ redistributable.
- Administrator rights only for setup and removal.

</details>

## Russian

### С установщиком

1. Запустите `FileUnlockRetrySetup.exe`.
2. Оставьте папку `C:\Program Files\FileUnlockRetry` или выберите другую.
3. Установщик копирует `FileUnlockRetry.exe` и `FileUnlockHook.dll`, добавляет ярлык в меню «Пуск» и запись в «Установленные приложения».
4. В конце программа запускается в области уведомлений.

Установщику нужны права администратора. Запущенная копия сначала закрывается, поэтому обновление поверх старой версии работает.

Установщик также пишет `AllowForceTerminate=1` в `%LOCALAPPDATA%\FileUnlockRetry\settings.ini`. Это единственная настройка, которую он меняет.

<details>
<summary>Тихая установка</summary>

```
FileUnlockRetrySetup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
```

Код возврата 0 означает успех. Добавьте `/LOG="C:\путь\install.log"`, чтобы получить файл журнала.

</details>

<details>
<summary>Переносная копия</summary>

1. Скопируйте `FileUnlockRetry.exe` и `FileUnlockHook.dll` в одну папку, например `C:\Tools\FileUnlockRetry`.
2. Запустите `FileUnlockRetry.exe`.
3. Включите **Запускать вместе с Windows** в настройках, если это нужно.

Два файла должны лежать вместе. Без DLL программа не работает.

</details>

<details>
<summary>Первый запуск</summary>

- С ключом `--tray` программа запускается без окна. Установщик использует этот ключ.
- Строка состояния показывает **Модификация включена**, когда перехват установлен.
- Каждый переключатель применяется сразу. Кнопки «Сохранить» нет.
- Если перехват не установился, причина будет в `%LOCALAPPDATA%\FileUnlockRetry\application.log`.

</details>

<details>
<summary>Ключи командной строки</summary>

| Ключ | Значение |
|---|---|
| `--tray` | Запуск без окна, только значок в области уведомлений |
| `--shutdown` | Закрыть запущенную копию и выйти. Ключ используют установщик и деинсталлятор |

</details>

<details>
<summary>Автозапуск</summary>

Автозапуск это параметр `FileUnlockRetry` в `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run`. Команда выглядит так: `"<путь>\FileUnlockRetry.exe" --tray`. Служба не создаётся. Деинсталлятор удаляет этот параметр.

</details>

<details>
<summary>Требования</summary>

- 64 битная Windows 10 или 64 битная Windows 11.
- Другие среды не нужны: ни .NET, ни распространяемый пакет Visual C++.
- Права администратора нужны только для установки и удаления.

</details>
