cmake_minimum_required(VERSION 3.21)
project(DeepTizBrowser VERSION 1.2.10 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
option(DEEPTIZ_BUILD_TESTS "Build unit tests" ON)

include(GNUInstallDirs)

find_package(Qt6 REQUIRED COMPONENTS
    Widgets
    WebEngineWidgets
    WebEngineCore
    WebChannel
    Svg
    Network
    Concurrent
    Sql
    Qml
)

# KDE-размытие используется только на Linux, если KF6 WindowSystem найден.
if(NOT WIN32)
    find_package(KF6WindowSystem QUIET)
endif()

set(SOURCES
    src/main.cpp
    src/appcore.cpp
    src/adblocker.cpp
    src/bridge.cpp
    src/browsercontext.cpp
    src/browsertab.cpp
    src/browserwindow.cpp
    src/commandpalette.cpp
    src/downloadmanager.cpp
    src/downloadspanel.cpp
    src/filterupdater.cpp
    src/fonts.cpp
    src/filescanner.cpp
    src/firefoximport.cpp
    src/i18n.cpp
    src/icons.cpp
    src/internalpages.cpp
    src/requestinterceptor.cpp
    src/settings.cpp
    src/splashoverlay.cpp
    src/settingspanel.cpp
    src/stores.cpp
    src/tabstrip.cpp
    src/theme.cpp
    src/toolbar.cpp
    src/util.cpp
    src/widgets.cpp
    src/extensionmanager.cpp
    src/extensionspanel.cpp
    src/extensionpopup.cpp
    src/extensionruntime.cpp
    src/localproxy.cpp
    src/updatemanager.cpp
    src/third_party/miniz/miniz.c
    src/third_party/miniz/miniz_tdef.c
    src/third_party/miniz/miniz_tinfl.c
    src/third_party/miniz/miniz_zip.c
)

set(HEADERS
    src/appcore.h
    src/adblocker.h
    src/bridge.h
    src/browsercontext.h
    src/browsertab.h
    src/browserwindow.h
    src/commandpalette.h
    src/downloadmanager.h
    src/downloadspanel.h
    src/filterupdater.h
    src/fonts.h
    src/filescanner.h
    src/firefoximport.h
    src/i18n.h
    src/icons.h
    src/internalpages.h
    src/requestinterceptor.h
    src/settings.h
    src/splashoverlay.h
    src/settingspanel.h
    src/stores.h
    src/tabstrip.h
    src/theme.h
    src/toolbar.h
    src/util.h
    src/widgets.h
    src/extensionmanager.h
    src/extensionspanel.h
    src/extensionpopup.h
    src/extensionruntime.h
    src/localproxy.h
    src/updatemanager.h
)

set(APP_RESOURCES resources/resources.qrc)
if(WIN32)
    add_executable(deeptiz-browser WIN32 ${SOURCES} ${HEADERS} ${APP_RESOURCES} assets/windows.rc)
else()
    add_executable(deeptiz-browser ${SOURCES} ${HEADERS} ${APP_RESOURCES})
endif()

target_compile_definitions(deeptiz-browser PRIVATE DEEPTIZ_VERSION="${PROJECT_VERSION}")

if(KF6WindowSystem_FOUND)
    target_compile_definitions(deeptiz-browser PRIVATE DEEPTIZ_HAVE_KF6=1)
endif()

if(MSVC)
    target_compile_options(deeptiz-browser PRIVATE /utf-8 /permissive- /Zc:__cplusplus)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND NOT WIN32)
    target_compile_options(deeptiz-browser PRIVATE
        $<$<CONFIG:Release>:-march=native>
        $<$<CONFIG:Release>:-fno-plt>
    )
endif()

target_link_libraries(deeptiz-browser PRIVATE
    Qt6::Widgets
    Qt6::WebEngineWidgets
    Qt6::WebEngineCore
    Qt6::WebChannel
    Qt6::Svg
    Qt6::Network
    Qt6::Concurrent
    Qt6::Sql
    Qt6::Qml
)

if(KF6WindowSystem_FOUND)
    target_link_libraries(deeptiz-browser PRIVATE KF6::WindowSystem)
endif()

if(WIN32)
    if(TARGET Qt6::EntryPoint)
        target_link_libraries(deeptiz-browser PRIVATE Qt6::EntryPoint)
    endif()
    target_link_libraries(deeptiz-browser PRIVATE dwmapi user32 shell32 wintrust crypt32)
endif()

if(NOT WIN32)
    install(TARGETS deeptiz-browser RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES assets/deeptiz-browser.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES assets/logo-256.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME deeptiz-browser.png)
    install(FILES assets/logo-512.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps RENAME deeptiz-browser.png)
    install(FILES assets/deeptiz-browser.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
    install(FILES LICENSE README.md CHANGELOG.md PRIVACY.md THIRD_PARTY_NOTICES.md AI_DISCLOSURE.md
            DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/deeptiz-browser)
endif()

if(DEEPTIZ_BUILD_TESTS)
    enable_testing()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_core.cpp")
        add_executable(deeptiz-tests
            tests/test_core.cpp
            ${APP_RESOURCES}
            src/stores.cpp src/stores.h
            src/i18n.cpp src/i18n.h
            src/util.cpp src/util.h
            src/settings.cpp src/settings.h
            src/fonts.cpp src/fonts.h
            src/theme.cpp src/theme.h
            src/adblocker.cpp src/adblocker.h
        )
        target_include_directories(deeptiz-tests PRIVATE src)
        target_compile_definitions(deeptiz-tests PRIVATE
            DEEPTIZ_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
            DEEPTIZ_VERSION="${PROJECT_VERSION}"
        )
        target_link_libraries(deeptiz-tests PRIVATE
            Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg Qt6::Network
            Qt6::WebEngineCore Qt6::Concurrent
        )
        add_test(NAME deeptiz-core COMMAND deeptiz-tests)
        set_tests_properties(deeptiz-core PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()
