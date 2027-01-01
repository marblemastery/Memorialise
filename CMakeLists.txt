cmake_minimum_required(VERSION 3.22)
project(memorialise LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
add_compile_options(-Wall -Wextra)

find_package(Qt6 REQUIRED COMPONENTS Core DBus LinguistTools Multimedia Network Quick QuickControls2 Test Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client)

# Private KWin protocol that streams one window without the portal dialog.
find_path(PLASMA_PROTOCOLS_DIR zkde-screencast-unstable-v1.xml
    PATHS /usr/share /usr/local/share PATH_SUFFIXES plasma-wayland-protocols REQUIRED)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
set(SCREENCAST_XML ${PLASMA_PROTOCOLS_DIR}/zkde-screencast-unstable-v1.xml)
add_custom_command(OUTPUT zkde-screencast.h
    COMMAND ${WAYLAND_SCANNER} client-header ${SCREENCAST_XML} zkde-screencast.h
    DEPENDS ${SCREENCAST_XML})
add_custom_command(OUTPUT zkde-screencast.c
    COMMAND ${WAYLAND_SCANNER} private-code ${SCREENCAST_XML} zkde-screencast.c
    DEPENDS ${SCREENCAST_XML})

add_library(memorialise-core STATIC
    src/audiostreams.cpp
    src/controller.cpp
    src/diskcleaner.cpp
    src/gamedetector.cpp
    src/globalshortcut.cpp
    src/gsrrecorder.cpp
    src/kwinscreencast.cpp
    src/kwinwindows.cpp
    src/settings.cpp src/shotjoiner.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/zkde-screencast.c
    ${CMAKE_CURRENT_BINARY_DIR}/zkde-screencast.h)
target_include_directories(memorialise-core PUBLIC src PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(memorialise-core PUBLIC Qt6::Core Qt6::DBus Qt6::Network PkgConfig::WAYLAND)

add_executable(memorialise src/main.cpp)
target_link_libraries(memorialise PRIVATE memorialise-core Qt6::Widgets)

add_library(memorialise-library STATIC ui/library.cpp)
target_include_directories(memorialise-library PUBLIC ui)
target_link_libraries(memorialise-library PUBLIC Qt6::Gui)

qt_add_executable(memorialise-ui ui/main.cpp ui/backend.cpp)
foreach(name Theme Main LibraryPage PlayerPage SettingsPage AppButton NavItem Choice LimitField)
    list(APPEND qml_files ui/qml/${name}.qml)
    set_source_files_properties(ui/qml/${name}.qml PROPERTIES QT_RESOURCE_ALIAS ${name}.qml)
endforeach()
set_source_files_properties(ui/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(memorialise-ui URI Memorialise VERSION 1.0 RESOURCE_PREFIX /qt/qml NO_PLUGIN
    QML_FILES ${qml_files})
target_link_libraries(memorialise-ui PRIVATE memorialise-core memorialise-library Qt6::Multimedia Qt6::Quick
    Qt6::QuickControls2)

set_source_files_properties(ui/icon.png PROPERTIES QT_RESOURCE_ALIAS icon.png)
foreach(program memorialise memorialise-ui)
    qt_add_resources(${program} icon PREFIX / FILES ui/icon.png)
    qt_add_translations(${program} TS_FILES i18n/memorialise_pl.ts RESOURCE_PREFIX /i18n
        SOURCES src/controller.cpp src/globalshortcut.cpp src/gsrrecorder.cpp src/main.cpp ui/library.cpp
            ui/qml/Theme.qml ui/qml/Main.qml ui/qml/LibraryPage.qml ui/qml/PlayerPage.qml ui/qml/SettingsPage.qml)
endforeach()

# Diagnostics, and window capture through KWin without the portal dialog
add_executable(memorialise-proto src/proto.cpp)
target_link_libraries(memorialise-proto PRIVATE memorialise-core)

enable_testing()
add_executable(memorialise-tests tests/tests.cpp)
target_link_libraries(memorialise-tests PRIVATE memorialise-core memorialise-library Qt6::Test)
add_test(NAME memorialise-tests COMMAND memorialise-tests)

include(GNUInstallDirs)
install(TARGETS memorialise memorialise-ui RUNTIME)
install(FILES packaging/io.github.marblemastery.memorialise.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ui/icon.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
    RENAME io.github.marblemastery.memorialise.png)
install(FILES ui/icon.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    RENAME io.github.marblemastery.memorialise.svg)
