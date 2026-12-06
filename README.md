# Медиаплеер

Кроссплатформенный настольный медиаплеер: **C++23 + C++ Modules**, **Qt 6.11+ (только Widgets)**,
**FFmpeg/libav напрямую**, **TagLib**, **Lua 5.4/5.5**. Аудио — только Qt (`QAudioSink`),
видео — `QOpenGLWidget`. Зависимости — vcpkg manifest mode, `builtin-baseline` зафиксирован
(`ef557036…`, стек Qt 6.11.3, Lua 5.5.1).

## Требования

- CMake ≥ 3.30, Ninja ≥ 1.11, vcpkg (переменная `VCPKG_ROOT`).
- Компиляторы (рекомендуются последние): **MSVC** 19.40+ (VS 2022 17.10+), **GCC 16+**, **Clang 18+**
  (с libc++ 18+ или libstdc++ от GCC 16). C++-модули требуют поддержки тулчейном.
- Первый запуск собирает Qt/FFmpeg из vcpkg — это долго (десятки минут).

## Сборка

### Windows (x64 Native Tools Command Prompt for VS)
```bat
git clone https://github.com/microsoft/vcpkg %USERPROFILE%\vcpkg
%USERPROFILE%\vcpkg\bootstrap-vcpkg.bat
set VCPKG_ROOT=%USERPROFILE%\vcpkg
cmake --preset win-msvc-dynamic
cmake --build --preset win-msvc-dynamic
ctest --preset win-msvc-dynamic
build\win-msvc-dynamic\mediaplayer.exe
