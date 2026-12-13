# Build / Сборка

[English](#english) | [Русский](#russian)

## English

You need Windows 10 or 11 x64, CMake 3.20 or newer and one of these compilers:

- Visual Studio 2022 with the **Desktop development with C++** workload;
- MinGW-w64 with UCRT, GCC 13 or newer.

No third party library is used. Only the Windows SDK and system libraries.

### Visual Studio

```bat
cmake -S . -B build -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Or run `build.bat`.

Output: `build\bin\Release\FileUnlockRetry.exe` and `build\bin\Release\FileUnlockHook.dll`. The build copies them to `dist` for the installer.

### MinGW-w64

```bat
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
ctest --test-dir build --output-on-failure
```

Output: `build\bin\FileUnlockRetry.exe` and `build\bin\FileUnlockHook.dll`, also copied to `dist`.

<details>
<summary>Build targets</summary>

| Target | Result |
|---|---|
| `FileUnlockRetry` | main program |
| `FileUnlockHook` | hook library, must sit next to the exe |
| `fur_tests` | automatic tests |
| `mock_dialog`, `mock_locker` | test dialog with a locked file |

</details>

<details>
<summary>Things that need care</summary>

- **Manifest.** The embedded manifest uses resource `RT_MANIFEST` number 2 and is activated with `CreateActCtx`. The number does not clash with the manifest that MinGW may add.
- **DPI.** The mode is set with `SetProcessDpiAwarenessContext` at start.
- **Static linking.** MinGW uses `-static`, so no MinGW runtime DLL is needed. MSVC uses the static CRT.
- **Encoding.** Source files are UTF-8. Interface strings are `wchar_t`.

</details>

<details>
<summary>Tests</summary>

```bat
build\bin\Release\fur_tests.exe
```

Exit code 0 means all checks passed.

A short end to end run:

```bat
build\bin\Release\mock_dialog.exe
build\bin\Release\FileUnlockRetry.exe
```

`mock_dialog` creates a test file, starts `mock_locker.exe` to hold it and shows a `#32770` dialog. The program adds the extra button. Details in [TESTING.md](TESTING.md).

</details>

<details>
<summary>Installer</summary>

```bat
installer\build_installer.bat
```

This uses Inno Setup 7 and `installer\FileUnlockRetry.iss`. The result is `installer\FileUnlockRetrySetup.exe`. The `dist` folder must contain a fresh build.

</details>

<details>
<summary>Code signing</summary>

You need a code signing certificate:

```bat
signtool sign /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 FileUnlockRetry.exe FileUnlockHook.dll
signtool sign /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 FileUnlockRetrySetup.exe
```

Sign both binaries and the setup. Without a signature SmartScreen warns on the first run.

</details>

## Russian

Нужны Windows 10 или 11 x64, CMake 3.20 или новее и один из компиляторов:

- Visual Studio 2022 с рабочей нагрузкой **Разработка классических приложений на C++**;
- MinGW-w64 с UCRT, GCC 13 или новее.

Сторонние библиотеки не нужны. Только Windows SDK и системные библиотеки.

### Visual Studio

```bat
cmake -S . -B build -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Или запустите `build.bat`.

Результат: `build\bin\Release\FileUnlockRetry.exe` и `build\bin\Release\FileUnlockHook.dll`. Сборка копирует их в `dist` для установщика.

### MinGW-w64

```bat
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
ctest --test-dir build --output-on-failure
```

Результат: `build\bin\FileUnlockRetry.exe` и `build\bin\FileUnlockHook.dll`, тоже копируются в `dist`.

<details>
<summary>Цели сборки</summary>

| Цель | Что получается |
|---|---|
| `FileUnlockRetry` | основная программа |
| `FileUnlockHook` | библиотека перехвата, должна лежать рядом с exe |
| `fur_tests` | автоматические тесты |
| `mock_dialog`, `mock_locker` | тестовый диалог с занятым файлом |

</details>

<details>
<summary>Что требует внимания</summary>

- **Манифест.** Встроенный манифест лежит в ресурсе `RT_MANIFEST` с номером 2 и включается через `CreateActCtx`. Номер не конфликтует с манифестом, который может добавить MinGW.
- **DPI.** Режим задаётся вызовом `SetProcessDpiAwarenessContext` при старте.
- **Статическая компоновка.** MinGW использует `-static`, поэтому DLL среды MinGW не нужны. MSVC использует статический CRT.
- **Кодировка.** Исходные файлы в UTF-8. Строки интерфейса это `wchar_t`.

</details>

<details>
<summary>Тесты</summary>

```bat
build\bin\Release\fur_tests.exe
```

Код возврата 0 означает, что все проверки прошли.

Короткая сквозная проверка:

```bat
build\bin\Release\mock_dialog.exe
build\bin\Release\FileUnlockRetry.exe
```

`mock_dialog` создаёт тестовый файл, запускает `mock_locker.exe` для удержания файла и показывает диалог `#32770`. Программа добавляет дополнительную кнопку. Подробности в [TESTING.md](TESTING.md).

</details>

<details>
<summary>Установщик</summary>

```bat
installer\build_installer.bat
```

Скрипт использует Inno Setup 7 и `installer\FileUnlockRetry.iss`. Результат: `installer\FileUnlockRetrySetup.exe`. В папке `dist` должна быть свежая сборка.

</details>

<details>
<summary>Подпись кода</summary>

Нужен сертификат подписи кода:

```bat
signtool sign /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 FileUnlockRetry.exe FileUnlockHook.dll
signtool sign /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 FileUnlockRetrySetup.exe
```

Подписывать нужно оба исполняемых файла и установщик. Без подписи SmartScreen предупредит при первом запуске.

</details>
