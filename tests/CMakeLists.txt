# SPDX-License-Identifier: MIT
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
