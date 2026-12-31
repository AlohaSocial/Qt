# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.28)

project(AlohaSocial
    VERSION 1.0.0
    DESCRIPTION "A fediverse client for macOS, Windows and Linux"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)

include(AlohaWarnings)

if(WIN32)
    # windows.h defines min, max and a crowd of old short words as macros;
    # the app's own headers use some of them as names.
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

option(ALOHA_BUILD_TESTS "Build the test suites" ON)
option(ALOHA_WITH_MPV     "Build the libmpv video backend" ON)
# 11 §7 — for the packages people download from the releases page. Off for
# everything that is kept up to date by something else: a Flatpak, a
# distribution's package, a build of one's own.
option(ALOHA_UPDATE_CHECK "Ask GitHub once a day for a newer version" OFF)

# 6.8 is the oldest Qt the app is built and tested against (12 §6): the long
# term support release, and the one with the Fluent style Windows needs.
find_package(Qt6 6.8 REQUIRED COMPONENTS
    Core Gui Network OpenGL Sql Qml Quick QuickControls2 Svg WebSockets Widgets
    LinguistTools)

if(ALOHA_WITH_MPV)
    # Here and not in AlohaMedia: the app target has to see it too.
    find_package(Mpv REQUIRED)
endif()

# 01 §1 — only libcrypto, for Ed25519. 3.0 is the first version under the
# Apache licence, which the GPL allows beside it. Here for the same reason.
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto)

if(ALOHA_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
endif()

qt_standard_project_setup(REQUIRES 6.8)

# 01 §3 — the dependency graph is a DAG and the link order below is it.
add_subdirectory(libs/AlohaModels)
add_subdirectory(libs/AlohaHTML)
add_subdirectory(libs/AlohaPlatform)
add_subdirectory(libs/AlohaNetwork)
add_subdirectory(libs/AlohaStore)
add_subdirectory(libs/AlohaMedia)
add_subdirectory(libs/AlohaIntelligence)
add_subdirectory(libs/AlohaDesign)
add_subdirectory(libs/AlohaUI)
add_subdirectory(app)

if(ALOHA_BUILD_TESTS)
    add_subdirectory(tests)
endif()
