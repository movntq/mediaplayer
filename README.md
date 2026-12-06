# MediaPlayer

MediaPlayer is a cross-platform desktop audio and video player built with C++23, C++ modules, Qt 6 Widgets, FFmpeg, TagLib, and Lua.

The application combines direct FFmpeg demuxing and decoding with Qt's audio sink and OpenGL widgets. It also includes playlist management, metadata editing, artwork handling, Lua-based visualizations, theme and language settings, and CSV tag import/export.

## Features

- Open individual media files or an entire folder
- Load and save playlists
- Play, pause, stop, seek, change speed and volume, and mute audio
- Previous/next navigation, repeat modes, A-B loop, and fullscreen playback
- Qt Multimedia audio output through `QAudioSink`
- OpenGL video rendering through `QOpenGLWidget`
- Hardware decoding with automatic fallback to software decoding
- Playlist search, availability checks, media duration and file metadata
- Cover-art and TagLib metadata editing
- Tag backup and restore
- CSV metadata preview, dry-run, and import/export
- 30 FPS Lua-driven visualizations with live script validation
- Configurable light, dark, and system themes
- English and Russian translations
- Qt system tray integration

## Technology

- **C++23** with CMake `CXX_MODULES`
- **Qt 6.11+ Widgets** only; Qt Quick/QML is not used
- **FFmpeg** (`avcodec`, `avformat`, `avutil`, `swscale`, and `swresample`)
- **TagLib** for media tags and embedded artwork
- **Lua** for sandboxed visualization scripts
- **vcpkg** manifest mode for dependency management
- **CMake presets** and Ninja for cross-platform builds

The code is split into domain, application, FFmpeg, audio, video, playlist, metadata, artwork, persistence, UI, visualization, and Qt GUI modules.

## Requirements

- CMake 3.30 or newer
- Ninja 1.11 or newer
- A C++23 and C++ module-capable compiler and toolchain
- vcpkg
- `VCPKG_ROOT` set to the vcpkg checkout directory
- Qt 6.11 or newer through vcpkg

The repository pins a vcpkg baseline in `vcpkg.json`. Initial builds may take a long time because vcpkg can build Qt, FFmpeg, and their dependencies from source.

## Install vcpkg

### Linux and macOS

```bash
git clone https://github.com/microsoft/vcpkg.git
./vcpkg/bootstrap-vcpkg.sh
export VCPKG_ROOT="$(pwd)/vcpkg"
```

### Windows

Run these commands in an x64 Native Tools Command Prompt for Visual Studio:

```bat
git clone https://github.com/microsoft/vcpkg.git %USERPROFILE%\vcpkg
%USERPROFILE%\vcpkg\bootstrap-vcpkg.bat
set VCPKG_ROOT=%USERPROFILE%\vcpkg
```

## Build

Clone and build MediaPlayer from a terminal:

```bash
git clone https://github.com/movntq/mediaplayer.git
cd mediaplayer
```

### Linux

The default GCC preset uses the dynamically linked vcpkg triplet:

```bash
cmake --preset linux-gcc-dynamic
cmake --build --preset linux-gcc-dynamic
ctest --preset linux-gcc-dynamic
./build/linux-gcc-dynamic/mediaplayer
```

### Windows

Open an x64 Native Tools Command Prompt and run:

```bat
cmake --preset win-msvc-dynamic
cmake --build --preset win-msvc-dynamic
ctest --preset win-msvc-dynamic
build\win-msvc-dynamic\mediaplayer.exe
```

### macOS

The macOS presets target the Apple Silicon `arm64-osx` triplets:

```bash
cmake --preset mac-clang-dynamic
cmake --build --preset mac-clang-dynamic
ctest --preset mac-clang-dynamic
open build/mac-clang-dynamic/mediaplayer.app
```

The preset also uses Clang and dynamically linked dependencies. Static variants and platform-specific debug, release, and sanitizer variants are listed below.

## CMake presets

| Platform | Presets |
| --- | --- |
| Windows | `win-msvc-dynamic`, `win-msvc-static`, `win-msvc-debug`, `win-msvc-release`, `win-msvc-asan` |
| Linux/GCC | `linux-gcc-dynamic`, `linux-gcc-static`, `linux-gcc-debug`, `linux-gcc-release`, `linux-gcc-asan`, `linux-gcc-tsan`, `linux-gcc-gpl` |
| Linux/Clang | `linux-clang-dynamic` |
| macOS/Clang | `mac-clang-dynamic`, `mac-clang-static`, `mac-clang-debug`, `mac-clang-release` |

Configure and test a preset by replacing `linux-gcc-dynamic` with the desired configure and test preset name.

## Tests

CTest covers queues, playlists, Lua visualizations, CSV metadata, the cache clock, and backups:

```bash
ctest --preset linux-gcc-dynamic --output-on-failure
```

Available test names:

- `test_queue`
- `test_playlist`
- `test_lua`
- `test_csv`
- `test_cache_clock`
- `test_backup`

Run one test with a regex filter:

```bash
ctest --preset linux-gcc-dynamic -R '^test_queue$' --output-on-failure
```

Build only the required test target while iterating:

```bash
cmake --build --preset linux-gcc-dynamic --target test_queue
ctest --preset linux-gcc-dynamic -R '^test_queue$' --output-on-failure
```

## Architecture

- `src/domain/` contains policy and entities without Qt, FFmpeg, filesystem, or device dependencies.
- `src/application/` owns playback policy and application interfaces.
- `src/ffmpeg/` provides the demux, decode, conversion, queue, and rendering backend.
- `src/audio/`, `src/video/`, `src/playlist/`, `src/metadata/`, `src/artwork/`, `src/persistence/`, `src/ui/`, and `src/visualization/` contain focused modules.
- `src/gui/` is the Qt composition boundary, including MOC objects, `MainWindow`, audio/video widgets, playlist model, and dialogs.
- `src/gui/main.cpp` creates the application and wires Qt implementations to the application interfaces.

The FFmpeg backend uses five `std::jthread` roles: demux, audio decode, video decode, audio render, and video render. Bounded packet and frame queues enforce count and byte limits.

## Optional codec features

GPL and nonfree FFmpeg builds are opt-in. GPL support is enabled with:

```bash
cmake --preset linux-gcc-gpl
cmake --build --preset linux-gcc-gpl
```

The `MEDIAPLAYER_ENABLE_GPL_CODECS` and `MEDIAPLAYER_ENABLE_NONFREE_CODECS` CMake options are also available. Their corresponding vcpkg features are `gpl-codecs` and `nonfree-codecs`.

Enabling GPL or nonfree codecs changes redistribution and licensing obligations. Nonfree FFmpeg builds are not redistributable.

## License

No top-level license file is currently included in this repository. Third-party dependency licenses remain with their respective projects. GPL or nonfree codec builds must not be redistributed unless they comply with the applicable license terms.
