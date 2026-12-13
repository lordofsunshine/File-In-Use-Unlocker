cmake_minimum_required(VERSION 3.20)

project(FileUnlockRetry VERSION 1.0.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "FileUnlockRetry can only be built for Windows")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "FileUnlockRetry supports 64-bit Windows builds only")
endif()
if(CMAKE_GENERATOR_PLATFORM AND NOT CMAKE_GENERATOR_PLATFORM STREQUAL "x64")
    message(FATAL_ERROR "FileUnlockRetry supports the x64 generator platform only")
endif()
if(CMAKE_SYSTEM_PROCESSOR AND NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|X86_64|x86_64-.*)$")
    message(FATAL_ERROR "FileUnlockRetry supports x64 targets only")
endif()

enable_language(RC)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)
    add_compile_options(/W4 /permissive- /utf-8 /EHsc /MP)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type)
    add_link_options(-static -static-libgcc -static-libstdc++)
endif()

set(FUR_COMMON_SOURCES
    src/common/WinUtil.cpp
    src/common/Log.cpp
    src/common/Strings.cpp
    src/common/Settings.cpp
    src/common/ProcessUtils.cpp
    src/common/ShellSelection.cpp
    src/common/UiaUtil.cpp
    src/common/ThemeUtil.cpp
)

add_library(fur_common STATIC ${FUR_COMMON_SOURCES})
target_include_directories(fur_common PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(fur_common PUBLIC user32 gdi32 shell32 shlwapi ole32 oleaut32 oleacc uuid advapi32 version rstrtmgr comctl32 uxtheme)

add_library(FileUnlockHook SHARED src/hook/hookdll.cpp)
target_link_libraries(FileUnlockHook PRIVATE fur_common)
set_target_properties(FileUnlockHook PROPERTIES PREFIX "" OUTPUT_NAME "FileUnlockHook")
add_custom_command(TARGET FileUnlockHook POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/dist"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:FileUnlockHook>" "${CMAKE_SOURCE_DIR}/dist/FileUnlockHook.dll"
)

add_executable(FileUnlockRetry WIN32
    src/app/main.cpp
    src/app/MainWindow.cpp
    src/app/UnlockService.cpp
    src/app/IpcServer.cpp
    src/app/HookController.cpp
    src/app/Autostart.cpp
    src/app/app.rc
)
target_link_libraries(FileUnlockRetry PRIVATE fur_common)
set_target_properties(FileUnlockRetry PROPERTIES PREFIX "" OUTPUT_NAME "FileUnlockRetry")
add_custom_command(TARGET FileUnlockRetry POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/dist"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:FileUnlockRetry>" "${CMAKE_SOURCE_DIR}/dist/FileUnlockRetry.exe"
)
if(MINGW)
    target_link_options(FileUnlockRetry PRIVATE -municode)
endif()

add_executable(fur_tests tests/test_core.cpp)
target_link_libraries(fur_tests PRIVATE fur_common)
set_target_properties(fur_tests PROPERTIES OUTPUT_NAME "fur_tests")

add_executable(mock_dialog WIN32 tests/mock_dialog.cpp tests/mock_dialog.rc)
target_link_libraries(mock_dialog PRIVATE fur_common)
set_target_properties(mock_dialog PROPERTIES PREFIX "" OUTPUT_NAME "mock_dialog")
if(MINGW)
    target_link_options(mock_dialog PRIVATE -municode)
endif()

add_executable(mock_locker WIN32 tests/mock_locker.cpp tests/mock_locker.rc)
target_link_libraries(mock_locker PRIVATE fur_common)
set_target_properties(mock_locker PROPERTIES PREFIX "" OUTPUT_NAME "mock_locker")
if(MINGW)
    target_link_options(mock_locker PRIVATE -municode)
endif()

enable_testing()
add_test(NAME fur_tests COMMAND fur_tests)
