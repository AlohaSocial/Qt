# SPDX-License-Identifier: GPL-3.0-or-later
aloha_library(AlohaHTML
    SOURCES
        src/RichText.cpp
        src/Entities.cpp
        src/Parser.cpp
    HEADERS
        include/aloha/html/RichText.h
        include/aloha/html/Parser.h
    LINK AlohaModels)

aloha_test(tst_AlohaHTML
    SOURCES tests/tst_Parser.cpp
    LINK AlohaHTML)
