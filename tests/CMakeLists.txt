find_package(Qt6 REQUIRED COMPONENTS Test QuickTest)

set(DB_SOURCES
    ${CMAKE_SOURCE_DIR}/src/services/youtube/followedchannelsdb.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/followedchannelsdb.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/followedchannelsdb_json.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/followedchannelsdb_localaudio.cpp
)

set(LOCAL_AUDIO_SOURCES
    ${CMAKE_SOURCE_DIR}/src/core/serviceinterface.h
    ${CMAKE_SOURCE_DIR}/src/core/tracklistmodel.h
    ${CMAKE_SOURCE_DIR}/src/core/tracklistmodel.cpp
    ${CMAKE_SOURCE_DIR}/src/services/localaudio/localaudioservice.h
    ${CMAKE_SOURCE_DIR}/src/services/localaudio/localaudioservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/localaudio/localaudioservice_metadata.cpp
    ${CMAKE_SOURCE_DIR}/src/services/localaudio/localaudioservice_queue.cpp
)

if(WIN32)
    set(TEST_ENV_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/platformenvironmentbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/platformenvironmentbackend_win.cpp
    )
    set(TEST_POWER_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/powerinhibitorbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/powerinhibitorbackend_win.cpp
    )
    set(TEST_RESOURCE_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/resourcesamplerbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/resourcesamplerbackend_win.cpp
    )
    set(TEST_SPECTRUM_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/spectrumbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/spectrumbackend_win.cpp
    )
    set(TEST_PLATFORM_LIBS psapi pdh)
elseif(APPLE)
    set(TEST_ENV_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/platformenvironmentbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/platformenvironmentbackend_mac.cpp
    )
    set(TEST_POWER_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/powerinhibitorbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/powerinhibitorbackend_mac.cpp
    )
    set(TEST_RESOURCE_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/resourcesamplerbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/resourcesamplerbackend_mac.cpp
    )
    set(TEST_SPECTRUM_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/spectrumbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/spectrumbackend_mac.cpp
    )
    set(TEST_PLATFORM_LIBS "-framework IOKit" "-framework CoreFoundation")
else()
    set(TEST_ENV_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/platformenvironmentbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/platformenvironmentbackend_linux.cpp
    )
    set(TEST_POWER_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/powerinhibitorbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/powerinhibitorbackend_linux.cpp
    )
    set(TEST_RESOURCE_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/resourcesamplerbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/resourcesamplerbackend_linux.cpp
    )
    set(TEST_SPECTRUM_BACKEND_SOURCES
        ${CMAKE_SOURCE_DIR}/src/core/platform/spectrumbackend.h
        ${CMAKE_SOURCE_DIR}/src/core/platform/spectrumbackend_linux.cpp
    )
    set(TEST_PLATFORM_LIBS "")
endif()

# 1. Typed QAbstractListModel tests
add_executable(tst_core_models
    tst_core_models.cpp
    ${CMAKE_SOURCE_DIR}/src/core/tracklistmodel.h
    ${CMAKE_SOURCE_DIR}/src/core/tracklistmodel.cpp
    ${CMAKE_SOURCE_DIR}/src/core/globalhistorymodel.h
    ${CMAKE_SOURCE_DIR}/src/core/globalhistorymodel.cpp
    ${CMAKE_SOURCE_DIR}/src/core/powerinhibitor.h
    ${CMAKE_SOURCE_DIR}/src/core/powerinhibitor.cpp
    ${CMAKE_SOURCE_DIR}/src/core/resourcemonitor.h
    ${CMAKE_SOURCE_DIR}/src/core/resourcemonitor.cpp
    ${CMAKE_SOURCE_DIR}/src/core/spectrummonitor.h
    ${CMAKE_SOURCE_DIR}/src/core/spectrummonitor.cpp
    ${TEST_ENV_BACKEND_SOURCES}
    ${TEST_POWER_BACKEND_SOURCES}
    ${TEST_RESOURCE_BACKEND_SOURCES}
    ${TEST_SPECTRUM_BACKEND_SOURCES}
)
target_link_libraries(tst_core_models PRIVATE Qt6::Core Qt6::Test ${TEST_PLATFORM_LIBS})
add_test(NAME tst_core_models COMMAND tst_core_models)

# 2. ServiceRegistry + EqualizerController + MockMediaService tests
add_executable(tst_service_framework
    tst_service_framework.cpp
    mockmediaservice.h
    ${CMAKE_SOURCE_DIR}/src/core/serviceinterface.h
    ${CMAKE_SOURCE_DIR}/src/core/serviceregistry.h
    ${CMAKE_SOURCE_DIR}/src/core/serviceregistry.cpp
    ${CMAKE_SOURCE_DIR}/src/core/equalizercontroller.h
    ${CMAKE_SOURCE_DIR}/src/core/equalizercontroller.cpp
    ${DB_SOURCES}
)
target_link_libraries(tst_service_framework PRIVATE Qt6::Core Qt6::Sql Qt6::Test)
add_test(NAME tst_service_framework COMMAND tst_service_framework)

# 3. SQLite Database & Selective JSON Export/Import tests
add_executable(tst_database
    tst_database.cpp
    ${DB_SOURCES}
)
target_link_libraries(tst_database PRIVATE Qt6::Core Qt6::Sql Qt6::Test)
add_test(NAME tst_database COMMAND tst_database)

# 4. CastHttpServer loopback TCP Range/HEAD/404 tests
add_executable(tst_cast_http_server
    tst_cast_http_server.cpp
    ${CMAKE_SOURCE_DIR}/src/core/casthttpserver.h
    ${CMAKE_SOURCE_DIR}/src/core/casthttpserver.cpp
    ${TEST_ENV_BACKEND_SOURCES}
)
target_link_libraries(tst_cast_http_server PRIVATE Qt6::Core Qt6::Network Qt6::Test)
add_test(NAME tst_cast_http_server COMMAND tst_cast_http_server)

# 5. LocalAudio logic tests (primary_artist, bad tags, playlists, queue, shuffle/repeat)
add_executable(tst_local_audio_logic
    tst_local_audio_logic.cpp
    ${LOCAL_AUDIO_SOURCES}
    ${DB_SOURCES}
)
target_link_libraries(tst_local_audio_logic PRIVATE Qt6::Core Qt6::Network Qt6::Sql Qt6::Test)
add_test(NAME tst_local_audio_logic COMMAND tst_local_audio_logic)

# 6. YouTube pure parser tests (video IDs, timestamps, chapters, JSON extraction, dates)
add_executable(tst_youtube_parsers
    tst_youtube_parsers.cpp
    ${TEST_ENV_BACKEND_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/core/serviceinterface.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_helpers.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_ytdlp.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_channels.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/dialserver.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/dialserver.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/loungeservice.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/loungeservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/mpvvideoitem.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/mpvvideoitem.cpp
    ${DB_SOURCES}
)
target_link_libraries(tst_youtube_parsers PRIVATE Qt6::Core Qt6::Gui Qt6::Quick Qt6::Network Qt6::Sql Qt6::Test)
add_test(NAME tst_youtube_parsers COMMAND tst_youtube_parsers)
set_tests_properties(tst_youtube_parsers PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# 7. ThumbnailCache + Chromecast Cast v2 protobuf & mDNS packet tests
add_executable(tst_thumbnail_and_cast_protocol
    tst_thumbnail_and_cast_protocol.cpp
    ${TEST_ENV_BACKEND_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/core/thumbnailcache.h
    ${CMAKE_SOURCE_DIR}/src/core/thumbnailcache.cpp
    ${CMAKE_SOURCE_DIR}/src/core/casthttpserver.h
    ${CMAKE_SOURCE_DIR}/src/core/casthttpserver.cpp
    ${CMAKE_SOURCE_DIR}/src/core/chromecastservice.h
    ${CMAKE_SOURCE_DIR}/src/core/chromecastservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/audioaddict/audioaddictservice.h
    ${CMAKE_SOURCE_DIR}/src/services/audioaddict/audioaddictservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastdb.h
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastdb.cpp
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastparsers.h
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastservice.h
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/radio/radiodb.h
    ${CMAKE_SOURCE_DIR}/src/services/radio/radiodb.cpp
    ${CMAKE_SOURCE_DIR}/src/services/radio/radioparsers.h
    ${CMAKE_SOURCE_DIR}/src/services/radio/internetradioservice.h
    ${CMAKE_SOURCE_DIR}/src/services/radio/internetradioservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_helpers.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_ytdlp.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_channels.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/dialserver.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/dialserver.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/loungeservice.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/loungeservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/mpvvideoitem.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/mpvvideoitem.cpp
    ${LOCAL_AUDIO_SOURCES}
    ${DB_SOURCES}
)
target_link_libraries(tst_thumbnail_and_cast_protocol PRIVATE Qt6::Core Qt6::Gui Qt6::Quick Qt6::Network Qt6::Sql Qt6::Test)
add_test(NAME tst_thumbnail_and_cast_protocol COMMAND tst_thumbnail_and_cast_protocol)
set_tests_properties(tst_thumbnail_and_cast_protocol PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# 9. App paths / Flatpak config resolution tests
add_executable(tst_apppaths
    tst_apppaths.cpp
    ${CMAKE_SOURCE_DIR}/src/core/apppaths.h
    ${CMAKE_SOURCE_DIR}/src/core/buildinfo.h
)
target_compile_definitions(tst_apppaths PRIVATE $<$<CONFIG:Debug>:SCKDIN_DEBUG_BUILD=1>)
target_link_libraries(tst_apppaths PRIVATE Qt6::Core Qt6::Test)
add_test(NAME tst_apppaths COMMAND tst_apppaths)

# 10. AutomationServer loopback JSON-RPC tests
add_executable(tst_automation_server
    tst_automation_server.cpp
    ${CMAKE_SOURCE_DIR}/src/core/automationserver.h
    ${CMAKE_SOURCE_DIR}/src/core/automationserver.cpp
)
target_link_libraries(tst_automation_server PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::Test)
add_test(NAME tst_automation_server COMMAND tst_automation_server)
set_tests_properties(tst_automation_server PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# 8. Automated Headless QML UI Tests (GlobalHistoryView, LocalAudioView, GlobalPlayerBar, DebugView, StandbyView)
add_executable(tst_qml_ui
    tst_qml_ui.cpp
    ${TEST_ENV_BACKEND_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/core/globalhistorymodel.h
    ${CMAKE_SOURCE_DIR}/src/core/globalhistorymodel.cpp
    ${CMAKE_SOURCE_DIR}/src/core/globalhistoryservice.h
    ${CMAKE_SOURCE_DIR}/src/core/globalhistoryservice.cpp
    ${CMAKE_SOURCE_DIR}/src/core/resourcemonitor.h
    ${CMAKE_SOURCE_DIR}/src/core/resourcemonitor.cpp
    ${CMAKE_SOURCE_DIR}/src/core/spectrummonitor.h
    ${CMAKE_SOURCE_DIR}/src/core/spectrummonitor.cpp
    ${TEST_RESOURCE_BACKEND_SOURCES}
    ${TEST_SPECTRUM_BACKEND_SOURCES}
    ${CMAKE_SOURCE_DIR}/src/core/equalizercontroller.h
    ${CMAKE_SOURCE_DIR}/src/core/equalizercontroller.cpp
    ${CMAKE_SOURCE_DIR}/src/core/serviceregistry.h
    ${CMAKE_SOURCE_DIR}/src/core/serviceregistry.cpp
    ${CMAKE_SOURCE_DIR}/src/core/thumbnailcache.h
    ${CMAKE_SOURCE_DIR}/src/core/thumbnailcache.cpp
    ${CMAKE_SOURCE_DIR}/src/core/casthttpserver.h
    ${CMAKE_SOURCE_DIR}/src/core/casthttpserver.cpp
    ${CMAKE_SOURCE_DIR}/src/core/chromecastservice.h
    ${CMAKE_SOURCE_DIR}/src/core/chromecastservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/audioaddict/audioaddictservice.h
    ${CMAKE_SOURCE_DIR}/src/services/audioaddict/audioaddictservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastdb.h
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastdb.cpp
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastparsers.h
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastservice.h
    ${CMAKE_SOURCE_DIR}/src/services/podcasts/podcastservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/radio/radiodb.h
    ${CMAKE_SOURCE_DIR}/src/services/radio/radiodb.cpp
    ${CMAKE_SOURCE_DIR}/src/services/radio/radioparsers.h
    ${CMAKE_SOURCE_DIR}/src/services/radio/internetradioservice.h
    ${CMAKE_SOURCE_DIR}/src/services/radio/internetradioservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_helpers.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_ytdlp.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/playercontroller_channels.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/dialserver.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/dialserver.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/loungeservice.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/loungeservice.cpp
    ${CMAKE_SOURCE_DIR}/src/services/youtube/mpvvideoitem.h
    ${CMAKE_SOURCE_DIR}/src/services/youtube/mpvvideoitem.cpp
    ${LOCAL_AUDIO_SOURCES}
    ${DB_SOURCES}
)
target_link_libraries(tst_qml_ui PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::Sql Qt6::QuickTest ${TEST_PLATFORM_LIBS})
target_compile_definitions(tst_qml_ui PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml")
add_test(NAME tst_qml_ui COMMAND tst_qml_ui)
set_tests_properties(tst_qml_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# 10. Podcasts & Internet Radio parser tests
add_executable(tst_podcasts_and_radio
    tst_podcasts_and_radio.cpp
)
target_link_libraries(tst_podcasts_and_radio PRIVATE Qt6::Core Qt6::Test)
add_test(NAME tst_podcasts_and_radio COMMAND tst_podcasts_and_radio)
