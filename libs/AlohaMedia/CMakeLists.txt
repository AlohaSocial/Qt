# SPDX-License-Identifier: GPL-3.0-or-later
set(ALOHA_MEDIA_SOURCES src/BlurHash.cpp src/BlurHashProvider.cpp)
set(ALOHA_MEDIA_HEADERS include/aloha/media/BlurHash.h include/aloha/media/BlurHashProvider.h)
set(ALOHA_MEDIA_LINK AlohaModels AlohaNetwork Qt6::Quick Qt6::Gui)

if(ALOHA_WITH_MPV)
    find_package(Mpv REQUIRED)
    list(APPEND ALOHA_MEDIA_SOURCES src/MpvPlayer.cpp)
    list(APPEND ALOHA_MEDIA_HEADERS include/aloha/media/MpvPlayer.h)
    list(APPEND ALOHA_MEDIA_LINK Mpv::Mpv Qt6::OpenGL)
endif()

aloha_library(AlohaMedia
    SOURCES ${ALOHA_MEDIA_SOURCES}
    HEADERS ${ALOHA_MEDIA_HEADERS}
    LINK ${ALOHA_MEDIA_LINK})

if(ALOHA_WITH_MPV)
    target_compile_definitions(AlohaMedia PUBLIC ALOHA_WITH_MPV=1)
endif()
