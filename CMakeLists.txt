cmake_minimum_required(VERSION 3.30)

# Опции объявлены ДО project(): vcpkg toolchain читает VCPKG_MANIFEST_FEATURES при установке.
option(MEDIAPLAYER_ENABLE_GPL_CODECS
       "Link GPL FFmpeg build (whole binary becomes GPL)" OFF)
option(MEDIAPLAYER_ENABLE_NONFREE_CODECS
       "Link nonfree FFmpeg build (not redistributable)" OFF)
if(MEDIAPLAYER_ENABLE_GPL_CODECS)
  list(APPEND VCPKG_MANIFEST_FEATURES "gpl-codecs")
endif()
if(MEDIAPLAYER_ENABLE_NONFREE_CODECS)
  list(APPEND VCPKG_MANIFEST_FEATURES "nonfree-codecs")
endif()

project(mediaplayer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---- Qt 6.11+ (только Widgets; QML/Quick не используются и не линкуются) ----
find_package(Qt6 QUIET COMPONENTS Core)
if(Qt6_FOUND AND Qt6Core_VERSION VERSION_LESS 6.11)
  message(FATAL_ERROR "Требуется Qt >= 6.11, найдено ${Qt6Core_VERSION}. "
    "Проверьте builtin-baseline в vcpkg.json (закреплён стек Qt 6.11.3).")
endif()
find_package(Qt6 6.11 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets
             Multimedia Test LinguistTools)
message(STATUS "Qt version: ${Qt6Core_VERSION} (Widgets only, no QML)")

# ---- Статическая сборка: точная диагностика ----
set(MP_STATIC OFF)
if(VCPKG_TARGET_TRIPLET MATCHES "static")
  set(MP_STATIC ON)
endif()
if(MP_STATIC)
  get_target_property(_mp_qtcore_type Qt6::Core TYPE)
  if(_mp_qtcore_type STREQUAL "SHARED_LIBRARY")
    message(FATAL_ERROR "Запрошен static-триплет '${VCPKG_TARGET_TRIPLET}', но Qt6::Core собран как SHARED. "
      "Удалите build/ и переконфигурируйте: vcpkg должен собрать Qt статически.")
  endif()
  if(MSVC AND VCPKG_TARGET_TRIPLET MATCHES "windows-static$")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  endif()
  message(STATUS "Static build: статические плагины Qt подключаются автоматически импортированными целями Qt6 "
    "(platform integration, imageformats, audio backends). См. THIRD_PARTY_NOTICES.md об обязательствах LGPL.")
endif()

include(cmake/Sanitizers.cmake)
include(cmake/Dependencies.cmake)

option(MEDIAPLAYER_ENABLE_LTO "Release LTO (MSVC/Clang; GCC+modules не поддерживается)" OFF)
if(MEDIAPLAYER_ENABLE_LTO)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(WARNING "GCC: LTO совместно с C++-модулями нестабилен (BMI/LTO). LTO отключён для этой сборки.")
  else()
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _mp_ipo OUTPUT _mp_ipo_err)
    if(_mp_ipo)
      set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    else()
      message(WARNING "LTO не поддерживается тулчейном: ${_mp_ipo_err}")
    endif()
  endif()
endif()

add_library(mp_warnings INTERFACE)
if(MSVC)
  target_compile_options(mp_warnings INTERFACE /W4 /permissive- /utf-8
                         /Zc:__cplusplus)
else()
  target_compile_options(mp_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

if(APPLE OR UNIX)
  set(CMAKE_BUILD_RPATH "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib")
  set(CMAKE_INSTALL_RPATH "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib")
endif()

# Хелпер: библиотека-модуль. Все .cppm идут в FILE_SET CXX_MODULES, .cpp — обычные TU.
function(mp_add_module target)
  cmake_parse_arguments(ARG "" "" "MODULES;SOURCES;DEPS" ${ARGN})
  add_library(${target} STATIC)
  target_sources(${target} PUBLIC FILE_SET CXX_MODULES TYPE CXX_MODULES
                 BASE_DIRS src FILES ${ARG_MODULES} PRIVATE ${ARG_SOURCES})
  target_link_libraries(${target} PUBLIC ${ARG_DEPS} PRIVATE mp_warnings)
  set_target_properties(${target} PROPERTIES AUTOMOC OFF CXX_SCAN_FOR_MODULES
                        ON)
endfunction()

mp_add_module(mp_domain MODULES src/domain/mediaplayer.domain.cppm
              src/domain/domain.errors.cppm src/domain/domain.entities.cppm
              DEPS "")
mp_add_module(mp_audio MODULES src/audio/mediaplayer.audio.cppm
              src/audio/audio.ring.cppm src/audio/audio.clock.cppm
              src/audio/audio.tap.cppm src/audio/audio.fft.cppm SOURCES
              src/audio/audio.fft.cpp DEPS mp_domain)
mp_add_module(mp_video MODULES src/video/mediaplayer.video.cppm DEPS mp_domain)
mp_add_module(mp_playlist MODULES src/playlist/mediaplayer.playlist.cppm
              SOURCES src/playlist/playlist.formats.cpp
              src/playlist/playlist.scan.cpp DEPS "mp_domain;Qt6::Core")
mp_add_module(mp_application MODULES
              src/application/mediaplayer.application.cppm SOURCES
              src/application/application.controller.cpp DEPS
              "mp_domain;mp_audio;mp_video;mp_playlist")
mp_add_module(mp_ffmpeg MODULES src/ffmpeg/mediaplayer.ffmpeg.cppm
              src/ffmpeg/ffmpeg.error.cppm src/ffmpeg/ffmpeg.raii.cppm
              src/ffmpeg/ffmpeg.queue.cppm
              src/ffmpeg/ffmpeg.backend.cppm SOURCES
              src/ffmpeg/ffmpeg.backend.cpp DEPS
              "mp_application;mp_audio;mp_video;mp_domain;mp_ffmpeg_ext")
mp_add_module(mp_metadata MODULES src/metadata/mediaplayer.metadata.cppm
              SOURCES src/metadata/metadata.tags.cpp
              src/metadata/metadata.csv.cpp src/metadata/metadata.backup.cpp
              DEPS "mp_domain;mp_taglib_ext;Qt6::Core")
mp_add_module(mp_artwork MODULES src/artwork/mediaplayer.artwork.cppm SOURCES
              src/artwork/artwork.cache.cpp DEPS
              "mp_domain;mp_metadata;Qt6::Gui")
mp_add_module(mp_visualization MODULES
              src/visualization/mediaplayer.visualization.cppm
              src/visualization/visualization.draw.cppm
              src/visualization/visualization.sandbox.cppm
              src/visualization/visualization.scripts.cppm
              SOURCES src/visualization/visualization.sandbox.cpp
              src/visualization/visualization.engine.cpp DEPS
              "mp_domain;mp_audio;mp_lua_ext;Qt6::Core")
mp_add_module(mp_persistence MODULES
              src/persistence/mediaplayer.persistence.cppm SOURCES
              src/persistence/persistence.cpp DEPS "mp_domain;Qt6::Core")
mp_add_module(mp_ui MODULES src/ui/mediaplayer.ui.cppm SOURCES
              src/ui/ui.theme.cpp DEPS "mp_domain;mp_persistence;Qt6::Widgets")

if(MEDIAPLAYER_ENABLE_GPL_CODECS)
  target_compile_definitions(mp_ffmpeg PUBLIC MEDIAPLAYER_ENABLE_GPL_CODECS=1)
else()
  target_compile_definitions(mp_ffmpeg PUBLIC MEDIAPLAYER_ENABLE_GPL_CODECS=0)
endif()
if(MEDIAPLAYER_ENABLE_NONFREE_CODECS)
  target_compile_definitions(mp_ffmpeg PUBLIC
                             MEDIAPLAYER_ENABLE_NONFREE_CODECS=1)
else()
  target_compile_definitions(mp_ffmpeg PUBLIC
                             MEDIAPLAYER_ENABLE_NONFREE_CODECS=0)
endif()

# ---- Исполняемый файл: GUI-граница (QObject/MOC) + композиционный корень ----
qt_add_executable(mediaplayer
  src/gui/main.cpp src/ffmpeg/av_headers.h
  src/gui/QtAudioSink.h src/gui/QtAudioSink.cpp
  src/gui/VideoWidget.h src/gui/VideoWidget.cpp
  src/gui/VisualizationWidget.h src/gui/VisualizationWidget.cpp
  src/gui/PlaylistModel.h src/gui/PlaylistModel.cpp
  src/gui/LuaEditor.h src/gui/LuaEditor.cpp
  src/gui/Dialogs.h src/gui/Dialogs.cpp
  src/gui/MainWindow.h src/gui/MainWindow.cpp
        src/gui/GuiIcons.h src/gui/GuiIcons.cpp
        src/gui/ArtworkQt.h src/gui/StdPrelude.h
        src/visualization/lua_headers.h)
set_target_properties(mediaplayer PROPERTIES AUTOMOC ON)
target_include_directories(mediaplayer PRIVATE src/gui)
target_link_libraries(mediaplayer PRIVATE
  mp_domain mp_audio mp_video mp_application mp_ffmpeg mp_playlist mp_metadata
  mp_artwork mp_visualization mp_persistence mp_ui
  Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Multimedia mp_warnings)
set_target_properties(mediaplayer PROPERTIES WIN32_EXECUTABLE
                      "$<CONFIG:Release>")
if(APPLE)
  set_target_properties(mediaplayer PROPERTIES MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/Info.plist")
endif()

qt_add_translations(mediaplayer
  TS_FILES translations/mediaplayer_en.ts translations/mediaplayer_ru.ts)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

find_package(Doxygen QUIET)
if(DOXYGEN_FOUND)
  add_custom_target(docs COMMAND Doxygen::doxygen "${CMAKE_SOURCE_DIR}/Doxyfile"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" COMMENT "Doxygen API documentation")
endif()

install(TARGETS mediaplayer RUNTIME DESTINATION bin BUNDLE DESTINATION .)
