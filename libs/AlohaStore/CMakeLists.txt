# SPDX-License-Identifier: GPL-3.0-or-later
aloha_library(AlohaStore
    SOURCES
        src/Database.cpp
        src/TimelineRepository.cpp
        src/AccountRepository.cpp
        src/DraftRepository.cpp
        src/Maintenance.cpp
    HEADERS
        include/aloha/store/Database.h
        include/aloha/store/TimelineRepository.h
        include/aloha/store/AccountRepository.h
        include/aloha/store/DraftRepository.h
        include/aloha/store/Maintenance.h
    LINK AlohaModels AlohaHTML AlohaNetwork Qt6::Sql)

aloha_test(tst_AlohaStore
    SOURCES tests/tst_Store.cpp
    LINK AlohaStore)
