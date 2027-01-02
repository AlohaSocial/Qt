# SPDX-License-Identifier: GPL-3.0-or-later
aloha_library(AlohaUI
    SOURCES
        src/TimelineModel.cpp
        src/MinuteClock.cpp
        src/SyncScheduler.cpp
        src/SampleData.cpp
        src/SessionController.cpp
        src/SessionSync.cpp
        src/IconProvider.cpp
        src/ComposerFlows.cpp
        src/PostJob.cpp
        src/ComposerAccounts.cpp
        src/PrivateMedia.cpp
        src/PostingAccounts.cpp
        src/FiltersController.cpp
        src/FilterEvaluator.cpp
        src/NotificationPolicyController.cpp
        src/ChatController.cpp
        src/MediaSession.cpp
        src/SleepTimer.cpp
        src/StoryAnswers.cpp
        src/StoriesController.cpp
        src/GettingStartedController.cpp
        src/ApiCall.cpp
        src/AccountMoving.cpp
        src/ForYou.cpp
        src/ServerPages.cpp
        src/VideoDetails.cpp
        src/DraftFile.cpp
        src/DraftSync.cpp
        src/NextcloudConnection.cpp
        src/RouteResolver.cpp
        src/AccountBackup.cpp
        src/EventCalendar.cpp
        src/RoundImageProvider.cpp
        src/ImageCache.cpp
        src/AboutInfo.cpp
        src/UpdateChecker.cpp
        src/PhotoFilters.cpp
        src/StylePalette.cpp
        src/ChromeBridge.cpp
        src/ThreadModel.cpp
        src/ComposerController.cpp
        src/AttachmentModel.cpp
        src/AvatarIdentity.cpp
        src/RelationshipStore.cpp
        src/AccountListModel.cpp
        src/ProfileController.cpp
        src/SearchController.cpp
        src/ModerationController.cpp
        src/SettingsController.cpp
        src/EndpointFeed.cpp
        src/ConversationsModel.cpp
        src/ListsModel.cpp
        src/NotificationModel.cpp
    src/CachedEntries.cpp
    src/FeedController.cpp
        src/MediaActions.cpp
        src/BreakReminderClock.cpp
        src/LinkRouter.cpp
        src/EditHistoryModel.cpp
        src/AnnouncementsModel.cpp
        src/DesktopNotifier.cpp
        src/NotificationResponder.cpp
        src/NotificationDelivery.cpp
        src/DesktopController.cpp
        src/BreakReminderPreference.cpp
        src/AccountsModel.cpp
        src/SafetyPledge.cpp
        src/SignInController.cpp
        src/ServerFinder.cpp
        src/ProfileEditor.cpp
    HEADERS
        include/aloha/ui/TimelineModel.h
        include/aloha/ui/MinuteClock.h
        include/aloha/ui/SyncScheduler.h
        include/aloha/ui/SampleData.h
        include/aloha/ui/SessionController.h
        include/aloha/ui/IconProvider.h
        include/aloha/ui/FiltersController.h
        include/aloha/ui/FilterEvaluator.h
        include/aloha/ui/NotificationPolicyController.h
        include/aloha/ui/ChatController.h
        include/aloha/ui/MediaSession.h
        include/aloha/ui/SleepTimer.h
        include/aloha/ui/StoryAnswers.h
        include/aloha/ui/StoriesController.h
        include/aloha/ui/GettingStartedController.h
        include/aloha/ui/ApiCall.h
        include/aloha/ui/AccountMoving.h
        include/aloha/ui/ForYou.h
        include/aloha/ui/ServerPages.h
        include/aloha/ui/VideoDetails.h
        include/aloha/ui/DraftFile.h
        include/aloha/ui/DraftSync.h
        include/aloha/ui/NextcloudConnection.h
        include/aloha/ui/RouteResolver.h
        include/aloha/ui/AccountBackup.h
        include/aloha/ui/EventCalendar.h
        include/aloha/ui/RoundImageProvider.h
        include/aloha/ui/ImageCache.h
        include/aloha/ui/AboutInfo.h
        include/aloha/ui/UpdateChecker.h
        include/aloha/ui/PhotoFilters.h
        include/aloha/ui/StylePalette.h
        include/aloha/ui/ChromeBridge.h
        include/aloha/ui/ThreadModel.h
        include/aloha/ui/ComposerController.h
        include/aloha/ui/PostJob.h
        include/aloha/ui/PrivateMedia.h
        include/aloha/ui/PostingAccounts.h
        include/aloha/ui/AttachmentModel.h
        include/aloha/ui/AvatarIdentity.h
        include/aloha/ui/RelationshipStore.h
        include/aloha/ui/AccountListModel.h
        include/aloha/ui/ProfileController.h
        include/aloha/ui/SearchController.h
        include/aloha/ui/ModerationController.h
        include/aloha/ui/SettingsController.h
        include/aloha/ui/EndpointFeed.h
        include/aloha/ui/ConversationsModel.h
        include/aloha/ui/ListsModel.h
        include/aloha/ui/NotificationModel.h
        include/aloha/ui/FeedController.h
        include/aloha/ui/MediaActions.h
        include/aloha/ui/BreakReminderClock.h
        include/aloha/ui/LinkRouter.h
        include/aloha/ui/EditHistoryModel.h
        include/aloha/ui/AnnouncementsModel.h
        include/aloha/ui/DesktopNotifier.h
        include/aloha/ui/NotificationResponder.h
        include/aloha/ui/NotificationDelivery.h
        include/aloha/ui/DesktopController.h
        include/aloha/ui/BreakReminderPreference.h
        include/aloha/ui/AccountsModel.h
        include/aloha/ui/SafetyPledge.h
        include/aloha/ui/SignInController.h
        include/aloha/ui/ServerFinder.h
        include/aloha/ui/ProfileEditor.h
    LINK AlohaModels AlohaHTML AlohaNetwork AlohaStore AlohaPlatform AlohaDesign AlohaIntelligence Qt6::Quick Qt6::Gui Qt6::Sql Qt6::Widgets)

aloha_test(tst_AlohaUI
    SOURCES tests/tst_Ui.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaBreakReminder
    SOURCES tests/tst_BreakReminder.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaSession
    SOURCES tests/tst_Session.cpp
    LINK AlohaUI)
if(TARGET tst_AlohaSession)
    # Offscreen, so the suite never reaches the person's clipboard or screen.
    set_tests_properties(tst_AlohaSession PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

aloha_test(tst_AlohaDesktop
    SOURCES tests/tst_Desktop.cpp
    LINK AlohaUI)
if(TARGET tst_AlohaDesktop)
    # Offscreen, and every platform service is a fake: no tray icon, no
    # notification and no login item ever reaches the person's system.
    set_tests_properties(tst_AlohaDesktop PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

aloha_test(tst_AlohaTimeline
    SOURCES tests/tst_Timeline.cpp
    LINK AlohaUI)
if(TARGET tst_AlohaTimeline)
    set_tests_properties(tst_AlohaTimeline PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

aloha_test(tst_AlohaSync
    SOURCES tests/tst_Sync.cpp
    LINK AlohaUI Qt6::WebSockets)
if(TARGET tst_AlohaSync)
    set_tests_properties(tst_AlohaSync PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

aloha_test(tst_AlohaBreakReminderPreference
    SOURCES tests/tst_BreakReminderPreference.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaAccounts
    SOURCES tests/tst_Accounts.cpp
    LINK AlohaUI)
if(TARGET tst_AlohaAccounts)
    # Offscreen, an in-memory credential store and a URL handler for http(s):
    # no keychain entry, clipboard or browser tab of the person is reached.
    set_tests_properties(tst_AlohaAccounts PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

aloha_test(tst_AlohaSignIn
    SOURCES tests/tst_SignIn.cpp
    LINK AlohaUI AlohaPlatform AlohaStore AlohaNetwork)
if(TARGET tst_AlohaSignIn)
    # QFINDTESTDATA depends on source filenames which distro reproducibility flags
    # can remap. Embed the canonical signed vectors; rcc tracks fixture changes.
    qt_add_resources(tst_AlohaSignIn "directory_test_vectors" PREFIX "/test-data"
        BASE ${CMAKE_SOURCE_DIR}/libs/AlohaNetwork/tests/data
        FILES ${CMAKE_SOURCE_DIR}/libs/AlohaNetwork/tests/data/directory-vectors.json)
    set_tests_properties(tst_AlohaSignIn PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

aloha_test(tst_AlohaGettingStarted
    SOURCES tests/tst_GettingStarted.cpp
    LINK AlohaUI AlohaPlatform AlohaStore AlohaNetwork)
if(TARGET tst_AlohaGettingStarted)
    set_tests_properties(tst_AlohaGettingStarted PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

aloha_test(tst_AlohaStoryAnswers
    SOURCES tests/tst_StoryAnswers.cpp
    LINK AlohaUI AlohaNetwork)
if(TARGET tst_AlohaStoryAnswers)
    set_tests_properties(tst_AlohaStoryAnswers PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

aloha_test(tst_AlohaListening
    SOURCES tests/tst_Listening.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaStylePalette
    SOURCES tests/tst_StylePalette.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaRouteResolver
    SOURCES tests/tst_RouteResolver.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaPhotoFilters
    SOURCES tests/tst_PhotoFilters.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaServerPages
    SOURCES tests/tst_ServerPages.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaDraftSync
    SOURCES tests/tst_DraftSync.cpp
    LINK AlohaUI AlohaStore AlohaNetwork)

aloha_test(tst_AlohaAccountBackup
    SOURCES tests/tst_AccountBackup.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaFeatures
    SOURCES tests/tst_Features.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaRoundImage
    SOURCES tests/tst_RoundImage.cpp
    LINK AlohaUI)

aloha_test(tst_AlohaUpdateChecker
    SOURCES tests/tst_UpdateChecker.cpp
    LINK AlohaUI)
aloha_test(tst_AlohaPosting
    SOURCES tests/tst_Posting.cpp
    LINK AlohaUI)
if(TARGET tst_AlohaPosting)
    set_tests_properties(tst_AlohaPosting PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
aloha_test(tst_AlohaSyncPerformance
    SOURCES tests/tst_SyncPerformance.cpp
    LINK AlohaUI)
if(TARGET tst_AlohaSyncPerformance)
    set_tests_properties(tst_AlohaSyncPerformance PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
