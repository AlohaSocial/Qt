# SPDX-License-Identifier: MIT
qt_add_executable(alohasocial MACOSX_BUNDLE main.cpp)

# The QML files live in qml/ on disk but must be served at the module ROOT.
# A file inside a subdirectory of its own module implicitly imports that
# subdirectory, which exposes its siblings as plain composite types and
# bypasses the qmldir — so a `singleton` declaration there is ignored and
# Theme resolves as a type rather than an instance. QT_RESOURCE_ALIAS puts
# each file at the module root, where the qmldir applies.
set(ALOHA_QML
    Main.qml
    GateWindow.qml
    MpvGate.qml
    RemoteImage.qml
    ThreadPane.qml
    ComposerWindow.qml
    NotificationPane.qml
    PhotosMode.qml
    VideoMode.qml
    ShortsMode.qml
    ShortsRailButton.qml
    MediaViewer.qml
    ViewerButton.qml
    AudioMode.qml
    ModeToolbar.qml
    FeedEmptyState.qml
    Theme.qml
    Sidebar.qml
    StatusRow.qml
    Avatar.qml
    ActionButton.qml
    AccountRow.qml
    SearchPane.qml
    SearchSection.qml
    TagRow.qml
    ProfilePane.qml
    ProfileCount.qml
    SettingsWindow.qml
    SettingsPage.qml
    SettingsLabel.qml
    SettingsHint.qml
    SettingsSeparator.qml
    ReportSheet.qml
    ConversationsPane.qml
    ListsPane.qml
    SavedFeedPane.qml
    AttachmentTray.qml
    PollEditor.qml
    PollView.qml
    SidebarLink.qml
    BreakReminder.qml
    MediaGrid.qml
    LinkCard.qml
    QuoteCard.qml
    PostMenu.qml
    PostDetail.qml
    EditHistoryDialog.qml
    InteractionsDialog.qml
    SourceSwitcher.qml
    AnnouncementsCard.qml
    NewsMode.qml
    NotificationRow.qml
    FollowRequestsSection.qml
    TrayPopover.qml
    BreakReminderSetting.qml
    SignInView.qml
    SafetyPledgeDialog.qml
    ProfileMenu.qml
    EditProfileDialog.qml
    WindowControls.qml
    HeaderBarArea.qml
    WindowFrame.qml
    PrimaryMenuButton.qml)

foreach(f IN LISTS ALOHA_QML)
    set_source_files_properties(qml/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND ALOHA_QML_PATHS qml/${f})
endforeach()

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(alohasocial
    URI Aloha
    VERSION 1.0
    QML_FILES ${ALOHA_QML_PATHS})

# 05 §2 — the rounded corners of a window that draws its own frame (GNOME).
find_package(Qt6 REQUIRED COMPONENTS ShaderTools)
qt_add_shaders(alohasocial "alohasocial_shaders"
    PREFIX "/qt/qml/Aloha"
    BASE ${CMAKE_CURRENT_SOURCE_DIR}
    FILES ${CMAKE_CURRENT_SOURCE_DIR}/shaders/roundedcorners.frag)

# 12 §4 — Qt Linguist catalogs, compiled to .qm and embedded. English is the
# only one, and carries just the plural forms Qt cannot derive from source.
qt_add_translations(alohasocial
    TS_FILES i18n/alohasocial_en.ts
    RESOURCE_PREFIX /i18n)

target_link_libraries(alohasocial PRIVATE
    AlohaUI AlohaModels AlohaHTML AlohaNetwork AlohaMedia AlohaPlatform
    AlohaDesign AlohaIntelligence
    Qt6::Quick Qt6::QuickControls2 Qt6::Widgets)

aloha_set_warnings(alohasocial)

set_target_properties(alohasocial PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Aloha Social"
    MACOSX_BUNDLE_GUI_IDENTIFIER com.nextcloud.AlohaSocial
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
