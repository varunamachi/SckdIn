cmake_minimum_required(VERSION 3.16)
project(SckdIn VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Qml
    Quick
    Sql
    Network
    Widgets
)

find_package(Qt6 OPTIONAL_COMPONENTS DBus)

if(APPLE)
    # Qt Creator launched from Finder may have a minimal PATH that omits Homebrew.
    foreach(_brew_prefix "/opt/homebrew" "/usr/local")
        if(EXISTS "${_brew_prefix}/bin/pkg-config" AND NOT PKG_CONFIG_EXECUTABLE)
            set(PKG_CONFIG_EXECUTABLE "${_brew_prefix}/bin/pkg-config" CACHE FILEPATH "pkg-config executable")
        endif()
        if(EXISTS "${_brew_prefix}/lib/pkgconfig")
            if(DEFINED ENV{PKG_CONFIG_PATH} AND NOT "$ENV{PKG_CONFIG_PATH}" STREQUAL "")
                set(ENV{PKG_CONFIG_PATH} "${_brew_prefix}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
            else()
                set(ENV{PKG_CONFIG_PATH} "${_brew_prefix}/lib/pkgconfig")
            endif()
        endif()
    endforeach()
endif()

find_package(PkgConfig)
if(PkgConfig_FOUND)
    pkg_check_modules(MPV mpv)
endif()
if(NOT MPV_FOUND AND APPLE)
    find_path(MPV_INCLUDE_DIRS mpv/client.h
        HINTS /opt/homebrew/include /usr/local/include)
    find_library(MPV_LIBRARIES mpv
        HINTS /opt/homebrew/lib /usr/local/lib)
    if(MPV_INCLUDE_DIRS AND MPV_LIBRARIES)
        set(MPV_FOUND TRUE)
        set(MPV_VERSION "system")
    endif()
endif()
if(MPV_FOUND)
    message(STATUS "libmpv found (${MPV_VERSION}) — native YouTube playback enabled")
else()
    message(WARNING "libmpv not found — building without native mpv renderer. Install mpv-devel (Fedora), libmpv-dev (Debian/Ubuntu), or brew install mpv (macOS) for YouTube playback.")
endif()

if(WIN32)
    set(PLATFORM_BACKEND_SOURCES
        src/core/platform/platformenvironmentbackend.h
        src/core/platform/platformenvironmentbackend_win.cpp
        src/core/platform/powerinhibitorbackend.h
        src/core/platform/powerinhibitorbackend_win.cpp
        src/core/platform/resourcesamplerbackend.h
        src/core/platform/resourcesamplerbackend_win.cpp
        src/core/platform/mediasessionbackend.h
        src/core/platform/mediasessionbackend_win.cpp
        src/core/platform/spectrumbackend.h
        src/core/platform/spectrumbackend_win.cpp
    )
    set(PLATFORM_LINK_LIBS psapi pdh)
elseif(APPLE)
    set(PLATFORM_BACKEND_SOURCES
        src/core/platform/platformenvironmentbackend.h
        src/core/platform/platformenvironmentbackend_mac.cpp
        src/core/platform/powerinhibitorbackend.h
        src/core/platform/powerinhibitorbackend_mac.cpp
        src/core/platform/resourcesamplerbackend.h
        src/core/platform/resourcesamplerbackend_mac.cpp
        src/core/platform/mediasessionbackend.h
        src/core/platform/mediasessionbackend_mac.cpp
        src/core/platform/spectrumbackend.h
        src/core/platform/spectrumbackend_mac.cpp
    )
    set(PLATFORM_LINK_LIBS "-framework IOKit" "-framework CoreFoundation")
else()
    set(PLATFORM_BACKEND_SOURCES
        src/core/platform/platformenvironmentbackend.h
        src/core/platform/platformenvironmentbackend_linux.cpp
        src/core/platform/powerinhibitorbackend.h
        src/core/platform/powerinhibitorbackend_linux.cpp
        src/core/platform/resourcesamplerbackend.h
        src/core/platform/resourcesamplerbackend_linux.cpp
        src/core/platform/mediasessionbackend.h
        src/core/platform/mediasessionbackend_linux.cpp
        src/core/platform/spectrumbackend.h
        src/core/platform/spectrumbackend_linux.cpp
    )
    set(PLATFORM_LINK_LIBS "")
endif()

set(CPP_SOURCES
    src/main.cpp
    src/core/apppaths.h
    src/core/automationserver.h
    src/core/automationserver.cpp
    src/core/buildinfo.h
    src/core/debuglog.h
    src/core/casthttpserver.h
    src/core/casthttpserver.cpp
    src/core/chromecastservice.h
    src/core/chromecastservice.cpp
    src/core/equalizercontroller.h
    src/core/equalizercontroller.cpp
    src/core/globalhistorymodel.h
    src/core/globalhistorymodel.cpp
    src/core/globalhistoryservice.h
    src/core/globalhistoryservice.cpp
    src/core/mprisservice.h
    src/core/mprisservice.cpp
    src/core/powerinhibitor.h
    src/core/powerinhibitor.cpp
    src/core/resourcemonitor.h
    src/core/resourcemonitor.cpp
    src/core/spectrummonitor.h
    src/core/spectrummonitor.cpp
    ${PLATFORM_BACKEND_SOURCES}
    src/core/serviceinterface.h
    src/core/serviceregistry.h
    src/core/serviceregistry.cpp
    src/core/thumbnailcache.h
    src/core/thumbnailcache.cpp
    src/core/tracklistmodel.h
    src/core/tracklistmodel.cpp
    src/services/youtube/dialserver.h
    src/services/youtube/dialserver.cpp
    src/services/youtube/followedchannelsdb.h
    src/services/youtube/followedchannelsdb.cpp
    src/services/youtube/followedchannelsdb_json.cpp
    src/services/youtube/followedchannelsdb_localaudio.cpp
    src/services/youtube/loungeservice.h
    src/services/youtube/loungeservice.cpp
    src/services/youtube/mpvvideoitem.h
    src/services/youtube/mpvvideoitem.cpp
    src/services/youtube/playercontroller.h
    src/services/youtube/playercontroller_helpers.h
    src/services/youtube/playercontroller.cpp
    src/services/youtube/playercontroller_ytdlp.cpp
    src/services/youtube/playercontroller_channels.cpp
    src/services/audioaddict/audioaddictservice.h
    src/services/audioaddict/audioaddictservice.cpp
    src/services/localaudio/localaudioservice.h
    src/services/localaudio/localaudioservice.cpp
    src/services/localaudio/localaudioservice_metadata.cpp
    src/services/localaudio/localaudioservice_queue.cpp
    src/services/podcasts/podcastdb.h
    src/services/podcasts/podcastdb.cpp
    src/services/podcasts/podcastparsers.h
    src/services/podcasts/podcastservice.h
    src/services/podcasts/podcastservice.cpp
    src/services/radio/radiodb.h
    src/services/radio/radiodb.cpp
    src/services/radio/radioparsers.h
    src/services/radio/internetradioservice.h
    src/services/radio/internetradioservice.cpp
)

set(QML_SOURCES
    qml/Main.qml
    qml/AboutView.qml
    qml/DebugView.qml
    qml/GlobalHistoryView.qml
    qml/GlobalPlayerBar.qml
    qml/SettingsView.qml
    qml/SvgIcon.qml
    qml/services/youtube/AddChannelDialog.qml
    qml/services/youtube/PlayerView.qml
    qml/services/youtube/SettingsDialog.qml
    qml/services/youtube/StandbyView.qml
    qml/services/youtube/SubscriptionsPane.qml
    qml/services/youtube/TagChannelDialog.qml
    qml/services/youtube/TVCodeCard.qml
    qml/services/audioaddict/AudioAddictView.qml
    qml/services/localaudio/LocalAudioView.qml
    qml/services/podcasts/PodcastsView.qml
    qml/services/radio/InternetRadioView.qml
)

set(DOC_FILES
    README.md
    REQUIREMENTS.md
    ARCHITECTURE.md
    AGENTS.md
    packaging/appimage/AppRun
    packaging/appimage/build-appimage.sh
    packaging/appimage/README.md
    packaging/flatpak/build-flatpak.sh
    packaging/flatpak/in.amachi.SckdIn.desktop
    packaging/flatpak/in.amachi.SckdIn.metainfo.xml
    packaging/flatpak/in.amachi.SckdIn.svg
    packaging/flatpak/in.amachi.SckdIn.yml
    packaging/flatpak/README.md
    packaging/windows/sckdin.rc
    packaging/windows/sckdin.iss
    packaging/windows/build-windows.ps1
    packaging/windows/README.md
    packaging/macos/Info.plist.in
    packaging/macos/build-macos.sh
    packaging/macos/README.md

)

qt_add_executable(SckdIn
    ${CPP_SOURCES}
    ${QML_SOURCES}
    ${DOC_FILES}
    assets/audio-addict.svg
    assets/audio-addict-wtxt.svg
    assets/zen_radio.svg
    assets/radio_tuner.svg
    assets/jazz_radio.svg
    assets/classical_radio.svg
    assets/rock_radio.svg
    assets/difm-logo.svg
    assets/audio-addict-wtxt.svg
    assets/audio-addict.svg
    .clang-format
)

set(SCKDIN_SOURCE_DIR "${CMAKE_SOURCE_DIR}" CACHE PATH "Source or installed resource directory")

target_compile_definitions(SckdIn PRIVATE
    SCKDIN_SOURCE_DIR="${SCKDIN_SOURCE_DIR}"
    $<$<CONFIG:Debug>:SCKDIN_DEBUG_BUILD=1>
)

target_link_libraries(SckdIn PRIVATE
    Qt6::Core
    Qt6::Qml
    Qt6::Quick
    Qt6::Sql
    Qt6::Network
    Qt6::Widgets
)

if(MPV_FOUND)
    target_include_directories(SckdIn PRIVATE ${MPV_INCLUDE_DIRS})
    target_link_directories(SckdIn PRIVATE ${MPV_LIBRARY_DIRS})
    target_link_libraries(SckdIn PRIVATE ${MPV_LIBRARIES})
    target_compile_definitions(SckdIn PRIVATE HAVE_LIBMPV)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/third_party/taglib/CMakeLists.txt")
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_BINDINGS OFF CACHE BOOL "" FORCE)
    set(WITH_ZLIB OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_SOURCE_DIR}/third_party/taglib" "${CMAKE_BINARY_DIR}/taglib" EXCLUDE_FROM_ALL)
    target_link_libraries(SckdIn PRIVATE tag)
    target_include_directories(SckdIn PRIVATE
        "${CMAKE_SOURCE_DIR}/third_party/taglib"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/toolkit"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/mpeg"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/mpeg/id3v2"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/mpeg/id3v2/frames"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/flac"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/mp4"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/ogg"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/ogg/vorbis"
        "${CMAKE_SOURCE_DIR}/third_party/taglib/taglib/ogg/opus"
        "${CMAKE_BINARY_DIR}/taglib"
    )
    target_compile_definitions(SckdIn PRIVATE HAVE_TAGLIB)
    message(STATUS "Embedded TagLib enabled from third_party/taglib")
endif()

if(Qt6DBus_FOUND)
    target_link_libraries(SckdIn PRIVATE Qt6::DBus)
    target_compile_definitions(SckdIn PRIVATE HAVE_QT_DBUS)
endif()

if(WIN32)
    target_sources(SckdIn PRIVATE packaging/windows/sckdin.rc)
    set_target_properties(SckdIn PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
elseif(APPLE)
    set(MACOS_ICON_FILE "${CMAKE_SOURCE_DIR}/packaging/macos/SckdIn.icns")
    if(EXISTS "${MACOS_ICON_FILE}")
        set_source_files_properties("${MACOS_ICON_FILE}" PROPERTIES
            MACOSX_PACKAGE_LOCATION "Resources"
        )
        target_sources(SckdIn PRIVATE "${MACOS_ICON_FILE}")
    endif()
    set_target_properties(SckdIn PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME "SckdIn"
        MACOSX_BUNDLE_GUI_IDENTIFIER "in.amachi.SckdIn"
        MACOSX_BUNDLE_ICON_FILE "SckdIn.icns"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "0.0.1"
        MACOSX_BUNDLE_BUNDLE_VERSION "0.0.1"
    )
endif()

if(PLATFORM_LINK_LIBS)
    target_link_libraries(SckdIn PRIVATE ${PLATFORM_LINK_LIBS})
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(SckdIn PRIVATE -Wall -Wextra)
endif()

# Install rules (used by Flatpak and system installs)
include(GNUInstallDirs)
install(TARGETS SckdIn RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} BUNDLE DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY qml assets DESTINATION ${CMAKE_INSTALL_DATADIR}/SckdIn)
install(FILES packaging/flatpak/in.amachi.SckdIn.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/flatpak/in.amachi.SckdIn.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES packaging/flatpak/in.amachi.SckdIn.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# QML import path for Qt Creator's QML language server
set(QML_IMPORT_PATH "${CMAKE_SOURCE_DIR}/qml" CACHE STRING "QML import path" FORCE)

option(SCKDIN_BUILD_TESTS "Build C++ unit tests and QML UI tests" ON)
if(SCKDIN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
