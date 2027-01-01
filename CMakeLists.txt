cmake_minimum_required(VERSION 3.22)
project(memorialise LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
add_compile_options(-Wall -Wextra)

find_package(Qt6 REQUIRED COMPONENTS Core DBus Network Test)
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
    src/settings.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/zkde-screencast.c
    ${CMAKE_CURRENT_BINARY_DIR}/zkde-screencast.h)
target_include_directories(memorialise-core PUBLIC src PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(memorialise-core PUBLIC Qt6::Core Qt6::DBus Qt6::Network PkgConfig::WAYLAND)

add_executable(memorialise src/main.cpp)
target_link_libraries(memorialise PRIVATE memorialise-core)

# Diagnostics, and window capture through KWin without the portal dialog
add_executable(memorialise-proto src/proto.cpp)
target_link_libraries(memorialise-proto PRIVATE memorialise-core)

enable_testing()
add_executable(memorialise-tests tests/tests.cpp)
target_link_libraries(memorialise-tests PRIVATE memorialise-core Qt6::Test)
add_test(NAME memorialise-tests COMMAND memorialise-tests)
