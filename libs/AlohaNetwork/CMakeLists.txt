# SPDX-License-Identifier: GPL-3.0-or-later
aloha_library(AlohaNetwork
    SOURCES
        src/ApiError.cpp
        src/LinkHeader.cpp
        src/Endpoint.cpp
        src/SocialEndpoints.cpp
        src/Pkce.cpp
        src/LoopbackReceiver.cpp
        src/RateLimiter.cpp
        src/ApiClient.cpp
        src/NetworkManager.cpp
        src/MediaUploader.cpp
        src/StreamingClient.cpp
        src/MockServer.cpp
        src/MockServerPosting.cpp
        src/MockStories.cpp
        src/MockSocial.cpp
        src/MockDav.cpp
        src/ServerProbe.cpp
        src/OAuthFlow.cpp
        src/ServerDirectory.cpp
    HEADERS
        include/aloha/network/ApiError.h
        include/aloha/network/LinkHeader.h
        include/aloha/network/Endpoint.h
        include/aloha/network/SocialEndpoints.h
        include/aloha/network/Pkce.h
        include/aloha/network/LoopbackReceiver.h
        include/aloha/network/RateLimiter.h
        include/aloha/network/ApiClient.h
        include/aloha/network/NetworkManager.h
        include/aloha/network/MediaUploader.h
        include/aloha/network/StreamingClient.h
        include/aloha/network/testing/MockServer.h
        include/aloha/network/ServerProbe.h
        include/aloha/network/OAuthFlow.h
        include/aloha/network/ServerDirectory.h
    LINK AlohaModels AlohaPlatform Qt6::Network Qt6::WebSockets Qt6::Gui)

aloha_test(tst_AlohaNetwork
    SOURCES tests/tst_Network.cpp
    LINK AlohaNetwork)

aloha_test(tst_AlohaServerDirectory
    SOURCES tests/tst_ServerDirectory.cpp
    LINK AlohaNetwork)

if(TARGET tst_AlohaServerDirectory)
    # QFINDTESTDATA depends on source filenames which distro reproducibility flags
    # can remap. Embed the canonical signed vectors; rcc tracks fixture changes.
    qt_add_resources(tst_AlohaServerDirectory "directory_test_vectors" PREFIX "/test-data"
        BASE ${CMAKE_SOURCE_DIR}/libs/AlohaNetwork/tests/data
        FILES ${CMAKE_SOURCE_DIR}/libs/AlohaNetwork/tests/data/directory-vectors.json)
endif()
