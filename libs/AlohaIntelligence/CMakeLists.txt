# SPDX-License-Identifier: GPL-3.0-or-later
aloha_library(AlohaIntelligence
    SOURCES
        src/TranslationService.cpp
        src/ServerTranslationService.cpp
    HEADERS
        include/aloha/intelligence/TranslationService.h
        include/aloha/intelligence/ServerTranslationService.h
    LINK AlohaModels AlohaNetwork Qt6::Core)

aloha_test(tst_AlohaIntelligence
    SOURCES tests/tst_Intelligence.cpp
    LINK AlohaIntelligence)
