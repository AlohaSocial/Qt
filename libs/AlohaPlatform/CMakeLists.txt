# SPDX-License-Identifier: MIT
set(ALOHA_PLATFORM_SOURCES
    src/ActionTable.cpp
    src/CredentialStore.cpp
    src/MenuBar.cpp
    src/ShareService.cpp
    src/WindowChrome.cpp)

if(APPLE)
    enable_language(OBJCXX)
    list(APPEND ALOHA_PLATFORM_SOURCES
        src/WindowChrome_mac.mm
        src/ShareService_mac.mm
        src/CredentialStore_mac.mm)
endif()

aloha_library(AlohaPlatform
    SOURCES ${ALOHA_PLATFORM_SOURCES}
    HEADERS
        include/aloha/platform/ActionTable.h
        include/aloha/platform/CredentialStore.h
        include/aloha/platform/MenuBar.h
        include/aloha/platform/ShareService.h
        include/aloha/platform/WindowChrome.h
    LINK Qt6::Core Qt6::Gui Qt6::Widgets)

if(APPLE)
    set_source_files_properties(src/WindowChrome_mac.mm src/CredentialStore_mac.mm
        src/ShareService_mac.mm
        PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(AlohaPlatform PRIVATE
        "-framework AppKit" "-framework Security" "-framework Foundation")
endif()
