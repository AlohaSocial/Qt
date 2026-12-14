# SPDX-License-Identifier: GPL-3.0-or-later
aloha_library(AlohaDesign
    SOURCES
        src/Tokens.cpp
        src/DesignTokens.cpp
    HEADERS
        include/aloha/design/Tokens.h
        include/aloha/design/DesignTokens.h
    LINK Qt6::Gui Qt6::Core)

aloha_test(tst_AlohaDesign
    SOURCES tests/tst_Design.cpp
    LINK AlohaDesign)
