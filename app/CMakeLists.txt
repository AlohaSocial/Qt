# SPDX-License-Identifier: GPL-3.0-or-later
# Packaging — the app's icon, identity and integration on each platform:
# a bundle icon, URL scheme and document types on macOS; an icon and a
# version resource on Windows; a desktop entry, AppStream metadata and
# hicolor icons on Linux.
set(ALOHA_PLATFORM_FILES)
if(APPLE)
    set(ALOHA_ICNS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/AlohaSocial.icns)
    set_source_files_properties(${ALOHA_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    list(APPEND ALOHA_PLATFORM_FILES ${ALOHA_ICNS})
elseif(WIN32)
    set(ALOHA_ICO ${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/alohasocial.ico)
    configure_file(packaging/windows/alohasocial.rc.in ${CMAKE_CURRENT_BINARY_DIR}/alohasocial.rc @ONLY)
    list(APPEND ALOHA_PLATFORM_FILES ${CMAKE_CURRENT_BINARY_DIR}/alohasocial.rc)
endif()
qt_add_executable(alohasocial MACOSX_BUNDLE WIN32 main.cpp ${ALOHA_PLATFORM_FILES})
qt_add_resources(alohasocial "alohasocial_icons"
    PREFIX "/icons"
    BASE packaging/icons
    FILES packaging/icons/window-256.png packaging/icons/com.nextcloud.AlohaSocial.svg)
if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    install(FILES packaging/linux/com.nextcloud.AlohaSocial.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/linux/com.nextcloud.AlohaSocial.metainfo.xml
            DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
    install(FILES packaging/icons/com.nextcloud.AlohaSocial.svg
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    install(FILES packaging/icons/com.nextcloud.AlohaSocial-symbolic.svg
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/symbolic/apps)
    foreach(size 16 24 32 48 64 128 256 512)
        install(FILES packaging/icons/hicolor/${size}x${size}/com.nextcloud.AlohaSocial.png
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps)
    endforeach()
endif()
install(TARGETS alohasocial BUNDLE DESTINATION . RUNTIME DESTINATION bin)
if(UNIX AND NOT APPLE)
    # Flatpak's /app prefix uses the application ID for license discovery.
    # Native distribution packages retain their conventional package-name path.
    set(ALOHA_LICENSE_INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/licenses/alohasocial")
    if(CMAKE_INSTALL_PREFIX STREQUAL "/app")
        set(ALOHA_LICENSE_INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/licenses/com.nextcloud.AlohaSocial")
    endif()
    install(DIRECTORY ${CMAKE_SOURCE_DIR}/LICENSES/ DESTINATION "${ALOHA_LICENSE_INSTALL_DIR}")
    install(FILES ${CMAKE_SOURCE_DIR}/ACKNOWLEDGEMENTS.md DESTINATION "${ALOHA_LICENSE_INSTALL_DIR}")
elseif(WIN32)
    install(DIRECTORY ${CMAKE_SOURCE_DIR}/LICENSES/ DESTINATION LICENSES)
endif()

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
    FeedFooter.qml
    FeedPaging.qml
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
    SettingsCheckBox.qml
    SettingsLabel.qml
    SettingsHint.qml
    SettingsSeparator.qml
    ReportSheet.qml
    ConversationsPane.qml
    ListState.qml
    ListsPane.qml
    SavedFeedPane.qml
    AttachmentTray.qml
    PollEditor.qml
    PollView.qml
    SidebarButton.qml
    KeyboardPress.qml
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
    NotificationDeliverySettings.qml
    PauseWhenHidden.qml
    NotificationEventDialog.qml
    FeaturedTagsWindow.qml
    FollowRequestsSection.qml
    AllowedSenders.qml
    ForYouBanner.qml
    ForYouUndo.qml
    InterestsWindow.qml
    MemoriesWindow.qml
    MovingWindow.qml
    DeleteAccountWindow.qml
    MovingHere.qml
    MovingAway.qml
    AccountAliases.qml
    PeopleElsewhere.qml
    BringThingsHere.qml
    PersonLine.qml
    PostExtras.qml
    PostLine.qml
    PopularMedia.qml
    ProfileCollections.qml
    StarterPacks.qml
    StarterPacksWindow.qml
    TagPeopleWindow.qml
    WatchDetails.qml
    TrayPopover.qml
    BreakReminderSetting.qml
    SignInView.qml
    CommunityRulesDialog.qml
    CommunityRulesLine.qml
    ChoiceButton.qml
    FindServer.qml
    GettingStarted.qml
    ProfileMenu.qml
    EditProfileDialog.qml
    WindowControls.qml
    HeaderBarArea.qml
    WindowFrame.qml
    PrimaryMenuButton.qml
    Icon.qml
    DateTimePicker.qml
    DraftsList.qml
    LinkRow.qml
    AboutServer.qml
    DragOut.qml
    EventCard.qml
    PostCard.qml
    ShareImage.qml
    PeekPopup.qml
    ReaderView.qml
    Burst.qml
    Sounds.qml
    ThreadWindow.qml
    FeedWindow.qml
    RewriteSheet.qml
    CatchUpWindow.qml
    CollectionsWindow.qml
    CollectionPicker.qml
    MediaEditor.qml
    PinnedFeedsEditor.qml
    BlueskyWindow.qml
    ServerPageWindow.qml
    ServerPagesHost.qml
    ServerSection.qml
    ServerSwitch.qml
    ServerSwitches.qml
    DeliverySettings.qml
    AuthorizedApps.qml
    VideoChannels.qml
    YourData.qml
    NextcloudNeeded.qml
    PageHeading.qml
    PasswordDialog.qml
    ModerationWindow.qml
    ActAsPopup.qml
    DiscoverPane.qml
    ListKeys.js
    MiniPlayer.qml
    ListeningOptions.qml
    VideoControls.qml
    PopOutPlayer.qml
    WatchPane.qml
    StoriesRail.qml
    StoryComposer.qml
    StoryPlayer.qml
    StoryAnswerBar.qml
    InlineLoop.qml
    StoryAnswersDialog.qml
    NextcloudSettings.qml
    ComposerAuthor.qml
    ConfirmDialog.qml
    ComposerNextcloud.qml
    BarChart.qml
    CountedRows.qml
    StatisticsWindow.qml
    YearWindow.qml
    DeliveryWindow.qml
    WeeklyRecap.qml
    LookingBack.qml)

foreach(f IN LISTS ALOHA_QML)
    set_source_files_properties(qml/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND ALOHA_QML_PATHS qml/${f})
endforeach()

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/Sounds.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(alohasocial
    URI Aloha
    VERSION 1.0
    QML_FILES ${ALOHA_QML_PATHS}
    # G42 — the app's own two sounds (synthesised for it, GPL-3.0-or-later).
    RESOURCES sounds/tick.wav sounds/sent.wav)

# 05 §2 — the app's own Qt Quick Controls style: libadwaita's look on GNOME,
# Breeze's where KDE's style is missing. A static QML plugin, so
# QQuickStyle::setStyle("AlohaStyle") finds it inside the binary.
set(ALOHA_STYLE_QML
    style/AlohaStyle/BusyIndicator.qml
    style/AlohaStyle/Button.qml
    style/AlohaStyle/CheckBox.qml
    style/AlohaStyle/CheckIndicator.qml
    style/AlohaStyle/ComboBox.qml
    style/AlohaStyle/Dialog.qml
    style/AlohaStyle/DialogButtonBox.qml
    style/AlohaStyle/FocusRing.qml
    style/AlohaStyle/Frame.qml
    style/AlohaStyle/ItemDelegate.qml
    style/AlohaStyle/Look.qml
    style/AlohaStyle/Menu.qml
    style/AlohaStyle/MenuBar.qml
    style/AlohaStyle/MenuBarItem.qml
    style/AlohaStyle/MenuItem.qml
    style/AlohaStyle/MenuSeparator.qml
    style/AlohaStyle/Pane.qml
    style/AlohaStyle/Popup.qml
    style/AlohaStyle/PopupFrame.qml
    style/AlohaStyle/ProgressBar.qml
    style/AlohaStyle/RadioButton.qml
    style/AlohaStyle/RoundButton.qml
    style/AlohaStyle/ScrollBar.qml
    style/AlohaStyle/ScrollIndicator.qml
    style/AlohaStyle/Slider.qml
    style/AlohaStyle/Switch.qml
    style/AlohaStyle/TabBar.qml
    style/AlohaStyle/TabButton.qml
    style/AlohaStyle/TextArea.qml
    style/AlohaStyle/TextField.qml
    style/AlohaStyle/ToolBar.qml
    style/AlohaStyle/ToolButton.qml
    style/AlohaStyle/ToolSeparator.qml
    style/AlohaStyle/ToolTip.qml)
set_source_files_properties(style/AlohaStyle/Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(f IN LISTS ALOHA_STYLE_QML)
    get_filename_component(name ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
qt_add_library(alohastyle STATIC)
qt_add_qml_module(alohastyle
    URI AlohaStyle
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/AlohaStyle
    QML_FILES ${ALOHA_STYLE_QML}
    IMPORTS QtQuick.Controls.Basic)
# G85, docs/11 §7 — the licence texts, shown in Settings → About and
# installed beside the app.
qt_add_resources(alohasocial "alohasocial_licenses"
    PREFIX "/licenses"
    BASE ${CMAKE_SOURCE_DIR}/LICENSES
    FILES ${CMAKE_SOURCE_DIR}/LICENSES/GPL-3.0-or-later.txt
          ${CMAKE_SOURCE_DIR}/LICENSES/LGPL-3.0-only.txt
          ${CMAKE_SOURCE_DIR}/LICENSES/LGPL-2.1-or-later.txt
          ${CMAKE_SOURCE_DIR}/LICENSES/Apache-2.0.txt)

target_link_libraries(alohasocial PRIVATE alohastyleplugin)

# 05 §2 — the rounded corners of a window that draws its own frame (GNOME).
find_package(Qt6 REQUIRED COMPONENTS ShaderTools Multimedia)
qt_add_shaders(alohasocial "alohasocial_shaders"
    PREFIX "/qt/qml/Aloha"
    BASE ${CMAKE_CURRENT_SOURCE_DIR}
    FILES ${CMAKE_CURRENT_SOURCE_DIR}/shaders/roundedcorners.frag)

# 12 §4, G108 — Qt Linguist catalogs, compiled to .qm and embedded. English
# carries just the plural forms Qt cannot derive from source; German is the
# first full translation. `ninja update_translations` re-reads every string
# of the app and its libraries into them.
qt_add_translations(alohasocial
    TS_FILES i18n/alohasocial_de.ts
    PLURALS_TS_FILE i18n/alohasocial_en.ts
    SOURCE_TARGETS alohasocial alohastyle AlohaUI AlohaPlatform AlohaModels AlohaHTML
                   AlohaMedia AlohaNetwork AlohaStore AlohaDesign AlohaIntelligence
    LUPDATE_OPTIONS -no-obsolete -locations none
    RESOURCE_PREFIX /i18n)

target_link_libraries(alohasocial PRIVATE
    AlohaUI AlohaModels AlohaHTML AlohaNetwork AlohaMedia AlohaPlatform
    AlohaDesign AlohaIntelligence
    Qt6::Quick Qt6::QuickControls2 Qt6::Widgets Qt6::Multimedia)

if(ALOHA_UPDATE_CHECK)
    target_compile_definitions(alohasocial PRIVATE ALOHA_UPDATE_CHECK=1)
endif()

aloha_set_warnings(alohasocial)

if(APPLE)
    # What Info.plist promises is what the compiler was told. Told nothing, it
    # builds for the system it runs on.
    set(ALOHA_MACOS_MINIMUM ${CMAKE_OSX_DEPLOYMENT_TARGET})
    if(NOT ALOHA_MACOS_MINIMUM)
        execute_process(COMMAND sw_vers -productVersion
            OUTPUT_VARIABLE ALOHA_MACOS_MINIMUM OUTPUT_STRIP_TRAILING_WHITESPACE)
    endif()
endif()

set_target_properties(alohasocial PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Aloha Social"
    MACOSX_BUNDLE_GUI_IDENTIFIER com.nextcloud.AlohaSocial
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Info.plist.in)
