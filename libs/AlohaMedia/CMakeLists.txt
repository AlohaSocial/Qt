# SPDX-License-Identifier: GPL-3.0-or-later
set(ALOHA_MEDIA_SOURCES src/BlurHash.cpp src/BlurHashProvider.cpp src/MpvPlayerRules.cpp)
set(ALOHA_MEDIA_LINK AlohaModels AlohaNetwork Qt6::Quick Qt6::Gui)

if(ALOHA_WITH_MPV)
    list(APPEND ALOHA_MEDIA_SOURCES src/MpvPlayer.cpp)
    list(APPEND ALOHA_MEDIA_LINK Mpv::Mpv Qt6::OpenGL)
else()
    list(APPEND ALOHA_MEDIA_SOURCES src/MpvPlayerStub.cpp)
endif()

aloha_library(AlohaMedia
    SOURCES ${ALOHA_MEDIA_SOURCES}
    HEADERS
        include/aloha/media/BlurHash.h
        include/aloha/media/BlurHashProvider.h
        include/aloha/media/MpvPlayer.h
    LINK ${ALOHA_MEDIA_LINK})

if(ALOHA_WITH_MPV)
    target_compile_definitions(AlohaMedia PUBLIC ALOHA_WITH_MPV=1)
    # dlsym, to ask FFmpeg for its licence.
    target_link_libraries(AlohaMedia PRIVATE ${CMAKE_DL_LIBS})
    if(MSVC)
        # The app starts without the library, see MpvPlayer::isAvailable().
        target_link_libraries(AlohaMedia PUBLIC delayimp)
        target_link_options(AlohaMedia PUBLIC /DELAYLOAD:libmpv-2.dll)
    endif()
endif()

aloha_test(tst_AlohaMedia
    SOURCES tests/tst_Media.cpp
    LINK AlohaMedia)
if(TARGET tst_AlohaMedia)
    set_tests_properties(tst_AlohaMedia PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# The player at the end of a file, after Stop and before Play.
if(ALOHA_WITH_MPV)
    aloha_test(tst_AlohaPlayback
        SOURCES tests/tst_Playback.cpp
        LINK AlohaMedia)
    if(TARGET tst_AlohaPlayback)
        set_tests_properties(tst_AlohaPlayback PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()
