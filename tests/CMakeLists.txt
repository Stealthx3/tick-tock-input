# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Milestone M0 placeholder test: the core reports the project version.
add_executable(input_core_version_test core_version_test.cpp)
target_link_libraries(input_core_version_test PRIVATE TickTock::InputCore)
target_compile_definitions(input_core_version_test PRIVATE EXPECTED_VERSION="${PROJECT_VERSION}")
add_test(NAME tick-tock-input.core.version COMMAND input_core_version_test)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
include(ECMAddTests)
ecm_add_test(router_test.cpp
    TEST_NAME tick-tock-input.core.router
    LINK_LIBRARIES TickTock::InputCore Qt6::Test)
target_compile_definitions(tick-tock-input.core.router PRIVATE MATRIX_FILE="${PROJECT_SOURCE_DIR}/data/desktop-release1.json")
