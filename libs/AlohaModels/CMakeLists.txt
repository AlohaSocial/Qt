# SPDX-License-Identifier: GPL-3.0-or-later
aloha_library(AlohaModels
    SOURCES
        src/Json.cpp
        src/SafeText.cpp
        src/Enums.cpp
        src/Account.cpp
        src/MediaAttachment.cpp
        src/Status.cpp
        src/Notification.cpp
        src/Instance.cpp
        src/ServerCapabilities.cpp
        src/ContentClassifier.cpp
        src/Relationship.cpp
        src/Filter.cpp
        src/Nextcloud.cpp
        src/ComposerText.cpp
        src/FeedSource.cpp
        src/Announcement.cpp
        src/Preferences.cpp
        src/DirectoryServer.cpp
    HEADERS
        include/aloha/models/Json.h
        include/aloha/models/SafeText.h
        include/aloha/models/Enums.h
        include/aloha/models/Account.h
        include/aloha/models/MediaAttachment.h
        include/aloha/models/Status.h
        include/aloha/models/Notification.h
        include/aloha/models/Instance.h
        include/aloha/models/ServerCapabilities.h
        include/aloha/models/ContentClassifier.h
        include/aloha/models/Relationship.h
        include/aloha/models/Filter.h
        include/aloha/models/Nextcloud.h
        include/aloha/models/ComposerText.h
        include/aloha/models/FeedSource.h
        include/aloha/models/Announcement.h
        include/aloha/models/Preferences.h
        include/aloha/models/DirectoryServer.h
    LINK Qt6::Core)

aloha_test(tst_AlohaModels
    SOURCES tests/tst_Decoding.cpp
    LINK AlohaModels)

aloha_test(tst_AlohaFeedSource
    SOURCES tests/tst_FeedSource.cpp
    LINK AlohaModels)

aloha_test(tst_AlohaComposer
    SOURCES tests/tst_Composer.cpp
    LINK AlohaModels)
