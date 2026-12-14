# SPDX-License-Identifier: MIT
aloha_library(AlohaStore
    SOURCES
        src/Database.cpp
        src/TimelineRepository.cpp
        src/AccountRepository.cpp
    HEADERS
        include/aloha/store/Database.h
        include/aloha/store/TimelineRepository.h
        include/aloha/store/AccountRepository.h
    LINK AlohaModels AlohaHTML AlohaNetwork Qt6::Sql)

aloha_test(tst_AlohaStore
    SOURCES tests/tst_Store.cpp
    LINK AlohaStore)
