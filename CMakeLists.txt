cmake_minimum_required(VERSION 3.16)
project(SckdIn VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Qml
    Quick
    Multimedia
    Sql
    WebEngineCore
    WebEngineQuick
    Network
    Widgets
)

find_package(Qt6 OPTIONAL_COMPONENTS DBus)

set(CPP_SOURCES
    src/main.cpp
    src/core/mprisservice.h
    src/core/mprisservice.cpp
    src/core/serviceinterface.h
    src/core/serviceregistry.h
    src/core/serviceregistry.cpp
    src/core/thumbnailcache.h
    src/core/thumbnailcache.cpp
    src/services/youtube/dialserver.h
    src/services/youtube/dialserver.cpp
    src/services/youtube/followedchannelsdb.h
    src/services/youtube/followedchannelsdb.cpp
    src/services/youtube/loungeservice.h
    src/services/youtube/loungeservice.cpp
    src/services/youtube/playercontroller.h
    src/services/youtube/playercontroller.cpp
    src/services/audioaddict/audioaddictservice.h
    src/services/audioaddict/audioaddictservice.cpp
)

set(QML_SOURCES
    qml/Main.qml
    qml/DebugView.qml
    qml/FavouritesView.qml
    qml/GlobalPlayerBar.qml
    qml/SettingsView.qml
    qml/services/youtube/AddChannelDialog.qml
    qml/services/youtube/PlayerView.qml
    qml/services/youtube/SettingsDialog.qml
    qml/services/youtube/StandbyView.qml
    qml/services/youtube/SubscriptionsPane.qml
    qml/services/youtube/TagChannelDialog.qml
    qml/services/youtube/TVCodeCard.qml
    qml/services/audioaddict/AudioAddictView.qml
)

set(WEB_ASSETS
    web/player.html
)

set(DOC_FILES
    README.md
    ARCHITECTURE.md
    AGENTS.md
    new_plan.txt
    flatpak/build-flatpak.sh
    flatpak/in.amachi.SckdIn.desktop
    flatpak/in.amachi.SckdIn.metainfo.xml
    flatpak/in.amachi.SckdIn.svg
    flatpak/in.amachi.SckdIn.yml
    flatpak/README.md

)

qt_add_executable(SckdIn
    ${CPP_SOURCES}
    ${QML_SOURCES}
    ${WEB_ASSETS}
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
)

set(SCKDIN_SOURCE_DIR "${CMAKE_SOURCE_DIR}" CACHE PATH "Source or installed resource directory")

target_compile_definitions(SckdIn PRIVATE
    SCKDIN_SOURCE_DIR="${SCKDIN_SOURCE_DIR}"
)

target_link_libraries(SckdIn PRIVATE
    Qt6::Core
    Qt6::Qml
    Qt6::Quick
    Qt6::Multimedia
    Qt6::Sql
    Qt6::WebEngineCore
    Qt6::WebEngineQuick
    Qt6::Network
    Qt6::Widgets
)

if(Qt6DBus_FOUND)
    target_link_libraries(SckdIn PRIVATE Qt6::DBus)
    target_compile_definitions(SckdIn PRIVATE HAVE_QT_DBUS)
endif()

# Install rules (used by Flatpak and system installs)
include(GNUInstallDirs)
install(TARGETS SckdIn RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY qml web assets DESTINATION ${CMAKE_INSTALL_DATADIR}/SckdIn)
install(FILES flatpak/in.amachi.SckdIn.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES flatpak/in.amachi.SckdIn.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES flatpak/in.amachi.SckdIn.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# QML import path for Qt Creator's QML language server
set(QML_IMPORT_PATH "${CMAKE_SOURCE_DIR}/qml" CACHE STRING "QML import path" FORCE)
