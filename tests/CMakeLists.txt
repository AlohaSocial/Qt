# SPDX-License-Identifier: GPL-3.0-or-later
# 12 §2 — the shared contract corpus. It lives outside any one library's
# tests because it is not about one library: it is the statement of what the
# server sends, which both this client and the Apple one have to agree with.

aloha_test(tst_AlohaContract
    SOURCES tst_Contract.cpp
    LINK AlohaModels)

if(TARGET tst_AlohaContract)
    # Read from the source tree rather than copied into the build: a fixture
    # is edited and re-run, and a stale copy would pass a test the corpus no
    # longer agrees with.
    target_compile_definitions(tst_AlohaContract PRIVATE
        ALOHA_CONTRACT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/contract")
endif()

# 12 §4 — the English catalog's plural forms, read from the .qm the app
# embeds. Built first, so the test never reads a stale or missing catalog.
aloha_test(tst_AlohaCatalog
    SOURCES tst_Catalog.cpp
    LINK Qt6::Core)

if(TARGET tst_AlohaCatalog)
    target_compile_definitions(tst_AlohaCatalog PRIVATE
        ALOHA_EN_QM="${CMAKE_BINARY_DIR}/app/alohasocial_en.qm"
        ALOHA_DE_QM="${CMAKE_BINARY_DIR}/app/alohasocial_de.qm"
        ALOHA_DE_TS="${CMAKE_SOURCE_DIR}/app/i18n/alohasocial_de.ts")
    add_dependencies(tst_AlohaCatalog release_translations)
endif()

# 11 §7 — the version in the binary and in the AppStream metadata.
aloha_test(tst_AlohaRelease
    SOURCES tst_Release.cpp
    LINK AlohaPlatform)

if(TARGET tst_AlohaRelease)
    target_compile_definitions(tst_AlohaRelease PRIVATE
        ALOHA_PROJECT_VERSION="${PROJECT_VERSION}"
        ALOHA_METAINFO="${CMAKE_SOURCE_DIR}/app/packaging/linux/com.nextcloud.AlohaSocial.metainfo.xml")
endif()

# Screenshot tooling must wait for a real exposed framebuffer, report a
# failed write, and stop if a window never becomes exposed.
aloha_test(tst_AlohaScreenshotCapture
    SOURCES tst_ScreenshotCapture.cpp
    LINK Qt6::Quick)
if(TARGET tst_AlohaScreenshotCapture)
    set_tests_properties(tst_AlohaScreenshotCapture PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()

# The pages themselves, without a screen, against the mock server.
aloha_test(tst_AlohaPages
    SOURCES tst_Pages.cpp
    LINK AlohaUI AlohaPlatform AlohaStore AlohaNetwork AlohaMedia AlohaDesign alohastyleplugin
         Qt6::Quick Qt6::QuickControls2 Qt6::Widgets)

if(TARGET tst_AlohaPages)
    qt_add_resources(tst_AlohaPages "pages_icons" PREFIX "/icons"
        BASE ${CMAKE_SOURCE_DIR}/app/packaging/icons
        FILES ${CMAKE_SOURCE_DIR}/app/packaging/icons/window-256.png)
    # Read from the source tree, so a page is edited and run again.
    target_compile_definitions(tst_AlohaPages PRIVATE
        ALOHA_QML_DIR="${CMAKE_SOURCE_DIR}/app/qml")
    set_tests_properties(tst_AlohaPages PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# 05 — the main window, from the QML of the source tree, on an offscreen
# screen. Once per look that this machine can draw: GNOME's (header bars and
# a main menu) and KDE's (a menu bar), both the app's own style.
aloha_test(tst_AlohaWindow
    SOURCES window/tst_Window.cpp window/WindowFixture.h
    LINK AlohaUI AlohaPlatform AlohaStore AlohaNetwork AlohaMedia AlohaDesign
         Qt6::Quick Qt6::QuickControls2 Qt6::Widgets)
if(TARGET tst_AlohaWindow)
    # QFINDTESTDATA depends on source filenames which distro reproducibility flags
    # can remap. Embed the canonical signed vectors; rcc tracks fixture changes.
    qt_add_resources(tst_AlohaWindow "directory_test_vectors" PREFIX "/test-data"
        BASE ${CMAKE_SOURCE_DIR}/libs/AlohaNetwork/tests/data
        FILES ${CMAKE_SOURCE_DIR}/libs/AlohaNetwork/tests/data/directory-vectors.json)
    if(Qt6_VERSION VERSION_LESS 6.10)
        target_link_libraries(tst_AlohaWindow PRIVATE Qt6::GuiPrivate)
    endif()
    target_compile_definitions(tst_AlohaWindow PRIVATE ALOHA_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    set_tests_properties(tst_AlohaWindow PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;ALOHA_LOOK=adwaita")
    add_test(NAME tst_AlohaWindowBreeze COMMAND tst_AlohaWindow)
    set_tests_properties(tst_AlohaWindowBreeze PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;ALOHA_LOOK=breeze")
endif()

# 05 §5 — no text from elsewhere is drawn as markup. A reading of the QML,
# so it needs no window; skipped where there is no Python.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(ALOHA_BUILD_TESTS AND Python3_Interpreter_FOUND)
    add_test(NAME check_text_format
        COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/check-text-format.py --self-test
                ${CMAKE_SOURCE_DIR}/app/qml ${CMAKE_SOURCE_DIR}/app/style)
    # 12 §3 — nothing works with a pointer alone.
    add_test(NAME check_keyboard
        COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/check-keyboard.py)
    add_test(NAME check_keyboard_self_test
        COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/check-keyboard.py --self-test)
endif()
