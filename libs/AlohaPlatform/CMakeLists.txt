# SPDX-License-Identifier: GPL-3.0-or-later
set(ALOHA_PLATFORM_SOURCES
    src/ActionTable.cpp
    src/AppIdentity.cpp
    src/AutostartService.cpp
    src/BadgeService.cpp
    src/CredentialStore.cpp
    src/Icons.cpp
    src/NowPlayingService.cpp
    src/MenuBar.cpp
    src/NotificationService.cpp
    src/ShareService.cpp
    src/SignatureVerifier.cpp
    src/GlobalShortcut.cpp
    src/SingleInstance.cpp
    src/SystemLook.cpp
    src/ToastXml.cpp
    src/TrayService.cpp
    src/WindowChrome.cpp)

if(APPLE)
    enable_language(OBJCXX)
    list(APPEND ALOHA_PLATFORM_SOURCES
        src/WindowChrome_mac.mm
        src/ShareService_mac.mm
        src/CredentialStore_mac.mm
        src/NotificationService_mac.mm
        src/BadgeService_mac.mm
        src/AutostartService_mac.mm
        src/Icons_mac.mm
        src/NowPlayingService_mac.mm
        src/GlobalShortcut_mac.mm
        src/PowerState_mac.mm)
elseif(UNIX)
    # 09 §3 — notifications and the launcher badge go over the session bus.
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    list(APPEND ALOHA_PLATFORM_SOURCES src/NotificationService_linux.cpp
        src/WindowChrome_linux.cpp
        src/Icons_theme.cpp
        src/NowPlayingService_linux.cpp
        src/GlobalShortcut_linux.cpp
        src/PortalAutostart.cpp
        src/PortalGlobalShortcut.cpp
        src/PortalRequest.cpp
        src/PowerState_linux.cpp
        src/CredentialStore_secretservice.cpp
        src/PortalCredentialStore.cpp)
elseif(WIN32)
    list(APPEND ALOHA_PLATFORM_SOURCES src/WindowChrome_win.cpp src/Icons_win.cpp
        src/GlobalShortcut_win.cpp src/CredentialStore_win.cpp
        src/NotificationService_win.cpp src/NowPlayingService_win.cpp
        src/PowerState_win.cpp)
endif()

aloha_library(AlohaPlatform
    SOURCES ${ALOHA_PLATFORM_SOURCES}
    HEADERS
        include/aloha/platform/ActionTable.h
        include/aloha/platform/AppIdentity.h
        include/aloha/platform/AutostartService.h
        include/aloha/platform/BadgeService.h
        include/aloha/platform/CredentialStore.h
        include/aloha/platform/Icons.h
        include/aloha/platform/NowPlayingService.h
        include/aloha/platform/MenuBar.h
        include/aloha/platform/NotificationService.h
        include/aloha/platform/PowerState.h
        include/aloha/platform/ShareService.h
        include/aloha/platform/SignatureVerifier.h
        include/aloha/platform/GlobalShortcut.h
        include/aloha/platform/SingleInstance.h
        include/aloha/platform/SystemLook.h
        include/aloha/platform/TrayService.h
        include/aloha/platform/WindowChrome.h
    LINK Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)

# 01 §1 — libcrypto for signature verification and the Linux portal vault.
target_link_libraries(AlohaPlatform PRIVATE OpenSSL::Crypto)

# The one version: PROJECT_VERSION, read by everything through AppIdentity.
set_source_files_properties(src/AppIdentity.cpp PROPERTIES
    COMPILE_DEFINITIONS "ALOHA_VERSION=\"${PROJECT_VERSION}\"")

if(APPLE)
    set_source_files_properties(src/WindowChrome_mac.mm src/CredentialStore_mac.mm
        src/ShareService_mac.mm src/NotificationService_mac.mm src/BadgeService_mac.mm
        src/AutostartService_mac.mm src/Icons_mac.mm src/NowPlayingService_mac.mm
        src/GlobalShortcut_mac.mm src/PowerState_mac.mm
        PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(AlohaPlatform PRIVATE
        "-framework AppKit" "-framework Security" "-framework Foundation"
        "-framework UserNotifications" "-framework ServiceManagement" "-framework MediaPlayer"
        "-framework Carbon")
elseif(UNIX)
    target_link_libraries(AlohaPlatform PRIVATE Qt6::DBus)
elseif(WIN32)
    # ITaskbarList3 for the taskbar overlay badge; DWM for the title bar.
    # advapi32 for Credential Manager; windowsapp for WinRT (toasts and the
    # media controls).
    target_link_libraries(AlohaPlatform PRIVATE ole32 shell32 uuid dwmapi advapi32 windowsapp)
endif()

aloha_test(tst_AlohaSystemLook
    SOURCES tests/tst_SystemLook.cpp
    LINK AlohaPlatform)

aloha_test(tst_AlohaSignatureVerifier
    SOURCES tests/tst_SignatureVerifier.cpp
    LINK AlohaPlatform)

aloha_test(tst_AlohaToast
    SOURCES tests/tst_Toast.cpp
    LINK AlohaPlatform)
if(TARGET tst_AlohaToast)
    target_include_directories(tst_AlohaToast PRIVATE src)
endif()

aloha_test(tst_AlohaGlobalShortcut
    SOURCES tests/tst_GlobalShortcut.cpp
    LINK AlohaPlatform)
if(TARGET tst_AlohaGlobalShortcut)
    set_tests_properties(tst_AlohaGlobalShortcut PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# The Secret Service store is part of AlohaPlatform on Linux; elsewhere the
# test compiles it in itself, so it is exercised on every build machine that
# has QtDBus.
find_package(Qt6 QUIET COMPONENTS DBus)
if(TARGET Qt6::DBus AND NOT WIN32)
    if(APPLE)
        set(_aloha_secret_sources tests/tst_SecretService.cpp src/CredentialStore_secretservice.cpp)
    else()
        set(_aloha_secret_sources tests/tst_SecretService.cpp)
    endif()
    aloha_test(tst_AlohaSecretService
        SOURCES ${_aloha_secret_sources}
        LINK AlohaPlatform Qt6::DBus)
    if(TARGET tst_AlohaSecretService)
        target_include_directories(tst_AlohaSecretService PRIVATE src)
    endif()

    # The same for what talks to the desktop over the session bus:
    # notifications, the portals, the media controls.
    set(_aloha_desktop_sources tests/tst_LinuxDesktop.cpp)
    if(APPLE)
        list(APPEND _aloha_desktop_sources src/NotificationService_linux.cpp
            src/NowPlayingService_linux.cpp src/PortalAutostart.cpp
            src/PortalGlobalShortcut.cpp src/PortalRequest.cpp src/PortalCredentialStore.cpp)
    endif()
    aloha_test(tst_AlohaLinuxDesktop
        SOURCES ${_aloha_desktop_sources}
        LINK AlohaPlatform Qt6::DBus OpenSSL::Crypto)
    if(TARGET tst_AlohaLinuxDesktop)
        target_include_directories(tst_AlohaLinuxDesktop PRIVATE src)
    endif()
    # The same for the buttons on a notification.
    set(_aloha_action_sources tests/tst_NotificationActions.cpp)
    if(APPLE)
        list(APPEND _aloha_action_sources src/NotificationService_linux.cpp src/PortalRequest.cpp)
    endif()
    aloha_test(tst_AlohaNotificationActions
        SOURCES ${_aloha_action_sources}
        LINK AlohaPlatform Qt6::DBus)
endif()
