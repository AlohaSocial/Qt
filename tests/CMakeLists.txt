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
        ALOHA_DE_QM="${CMAKE_BINARY_DIR}/app/alohasocial_de.qm")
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
