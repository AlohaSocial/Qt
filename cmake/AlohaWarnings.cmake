# SPDX-License-Identifier: GPL-3.0-or-later
# 12 §1 — the warning set, as errors in CI.

function(aloha_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic
            -Wshadow -Wnon-virtual-dtor -Wold-style-cast -Wcast-align
            -Wunused -Woverloaded-virtual -Wdouble-promotion
            -Wimplicit-fallthrough)
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            # Part of -Wshadow in GCC: a lambda's own name hiding a local.
            target_compile_options(${target} PRIVATE -Wshadow-uncaptured-local)
        endif()
    endif()
    if(ALOHA_WARNINGS_AS_ERRORS)
        if(MSVC)
            target_compile_options(${target} PRIVATE /WX)
        else()
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# Declares a library following the 01 §3 layout: include/ public, src/ private.
function(aloha_library name)
    cmake_parse_arguments(A "" "" "SOURCES;HEADERS;LINK;QML" ${ARGN})
    qt_add_library(${name} STATIC ${A_SOURCES} ${A_HEADERS})
    target_include_directories(${name}
        PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(${name} PUBLIC ${A_LINK})
    aloha_set_warnings(${name})
    set_target_properties(${name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endfunction()

function(aloha_test name)
    cmake_parse_arguments(A "" "" "SOURCES;LINK" ${ARGN})
    if(NOT ALOHA_BUILD_TESTS)
        return()
    endif()
    qt_add_executable(${name} ${A_SOURCES})
    target_link_libraries(${name} PRIVATE Qt6::Test ${A_LINK})
    aloha_set_warnings(${name})
    if(WIN32)
        # Qt Test's output does not reach ctest there, so it also goes to a file.
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/Testing)
        add_test(NAME ${name} COMMAND ${name} -o ${CMAKE_BINARY_DIR}/Testing/${name}.txt,txt)
    else()
        add_test(NAME ${name} COMMAND ${name})
    endif()
    set_target_properties(${name} PROPERTIES
        MACOSX_BUNDLE FALSE
        WIN32_EXECUTABLE FALSE)
endfunction()
