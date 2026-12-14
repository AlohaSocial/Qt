# SPDX-License-Identifier: GPL-3.0-or-later
# 01 §1 — libmpv. Fails loudly with what to install rather than silently
# disabling the video modes.

find_path(Mpv_INCLUDE_DIR
    NAMES mpv/client.h
    HINTS /opt/homebrew/include /usr/local/include /usr/include
          $ENV{MPV_ROOT}/include)

find_library(Mpv_LIBRARY
    NAMES mpv libmpv
    HINTS /opt/homebrew/lib /usr/local/lib /usr/lib
          $ENV{MPV_ROOT}/lib)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Mpv
    REQUIRED_VARS Mpv_LIBRARY Mpv_INCLUDE_DIR
    FAIL_MESSAGE "libmpv not found. macOS: brew install mpv. Debian/Ubuntu: \
apt install libmpv-dev. Fedora: dnf install mpv-libs-devel. Windows: set \
MPV_ROOT to an unpacked libmpv SDK. Configure with -DALOHA_WITH_MPV=OFF to \
build without the video modes.")

if(Mpv_FOUND AND NOT TARGET Mpv::Mpv)
    add_library(Mpv::Mpv UNKNOWN IMPORTED)
    set_target_properties(Mpv::Mpv PROPERTIES
        IMPORTED_LOCATION "${Mpv_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${Mpv_INCLUDE_DIR}")
endif()

mark_as_advanced(Mpv_INCLUDE_DIR Mpv_LIBRARY)
