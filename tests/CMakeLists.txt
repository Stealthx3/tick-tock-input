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
    LINK_LIBRARIES KF6::ConfigCore TickTock::InputCore Qt6::Test)
target_compile_definitions(tick-tock-input.core.router PRIVATE MATRIX_FILE="${PROJECT_SOURCE_DIR}/data/desktop-release1.json"
    CONTROLLER_DRAFT_FILE="${PROJECT_SOURCE_DIR}/data/controller-release2-draft.json")

# The rule "a real keyboard is connected" against recorded udev property sets.
ecm_add_test(keyboardrule_test.cpp
    TEST_NAME tick-tock-input.core.keyboard-rule
    LINK_LIBRARIES TickTock::InputCore Qt6::Test)

# The keyboard watcher (src/host/keyboard) against stand-ins for KWin and
# AT-SPI on a private session bus; the greeter's compositor wrapper.
if(TICKTOCK_BUILD_HOST)
    find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session)
    if(DBUS_RUN_SESSION_EXECUTABLE)
        add_executable(input_keyboardwatcher_test host/keyboardwatcher_test.cpp)
        target_link_libraries(input_keyboardwatcher_test PRIVATE tick_tock_keyboard_watcher Qt6::Test)
        add_test(NAME tick-tock-input.host.keyboard-watcher
            COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:input_keyboardwatcher_test>)
    else()
        message(STATUS "tick-tock-input: dbus-run-session not found; the keyboard watcher test is skipped")
    endif()
    add_test(NAME tick-tock-input.host.greeter-compositor
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/host/test-greeter-compositor.sh"
            "${PROJECT_BINARY_DIR}/src/host/keyboard/greeter-compositor" $<TARGET_FILE:keyboard-present>)
endif()

# The renderer applies intents to a controller by name (matrix format 3):
# PieInputArea from the built QML module, with mock controllers.
if(TICKTOCK_BUILD_RENDERER)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Qml Quick)
    ecm_add_test(pieinputarea_test.cpp
        TEST_NAME tick-tock-input.renderer.pieinputarea
        LINK_LIBRARIES KF6::ConfigCore Qt6::Qml Qt6::Quick Qt6::Test)
    target_compile_definitions(tick-tock-input.renderer.pieinputarea PRIVATE MATRIX_FILE="${PROJECT_SOURCE_DIR}/data/desktop-release1.json"
        CONTROLLER_DRAFT_FILE="${PROJECT_SOURCE_DIR}/data/controller-release2-draft.json")
    add_dependencies(tick-tock-input.renderer.pieinputarea TickTockInputQml)
    set_tests_properties(tick-tock-input.renderer.pieinputarea PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}/bin")
endif()

# Milestone M1's exit check, end to end (tests/e2e/test-first-test.sh). Needs
# the host layer, KWin, and the engine's QML module in the same build (the
# tick-tock-shell integration build) or at TICKTOCK_PIEENGINE_QML_DIR.
set(TICKTOCK_PIEENGINE_QML_DIR "" CACHE PATH "Folder holding the org.ticktock.pieengine QML module, for the end-to-end test")
find_program(KWIN_WAYLAND_EXECUTABLE kwin_wayland)
if(TICKTOCK_BUILD_HOST AND KWIN_WAYLAND_EXECUTABLE AND (TARGET TickTockPieEngineQml OR TICKTOCK_PIEENGINE_QML_DIR))
    enable_language(C)
    find_package(PlasmaWaylandProtocols REQUIRED)
    find_package(Wayland REQUIRED COMPONENTS Client)
    find_package(WaylandScanner REQUIRED)

    set(_fake_sources e2e/fakeinput.c)
    ecm_add_wayland_client_protocol(_fake_sources
        PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/fake-input.xml
        BASENAME fake-input)
    add_executable(ticktock-fake-input ${_fake_sources})
    set_target_properties(ticktock-fake-input PROPERTIES AUTOMOC OFF LINKER_LANGUAGE C)
    target_link_libraries(ticktock-fake-input PRIVATE Wayland::Client m)

    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Gui)
    add_executable(ticktock-test-window e2e/testwindow.cpp)
    target_link_libraries(ticktock-test-window PRIVATE Qt6::Gui)

    set(_qml_path "${CMAKE_BINARY_DIR}/bin")
    if(TICKTOCK_PIEENGINE_QML_DIR)
        set(_qml_path "${_qml_path}:${TICKTOCK_PIEENGINE_QML_DIR}")
    endif()
    add_test(NAME tick-tock-input.e2e.first-test
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-first-test.sh"
            $<TARGET_FILE:tick-tock-first-test> "${_qml_path}"
            "${PROJECT_SOURCE_DIR}/data/desktop-release1.json"
            $<TARGET_FILE:ticktock-fake-input> $<TARGET_FILE:ticktock-test-window>
            "${PROJECT_SOURCE_DIR}/src/host/firsttest/kwinscript")
    set_tests_properties(tick-tock-input.e2e.first-test PROPERTIES LABELS e2e TIMEOUT 180)

    # Tab, Shift+Tab, Space and Ctrl+Enter on an open control, with real keys
    # (formats 13 to 15).
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Quick)
    find_package(LayerShellQt REQUIRED)
    add_executable(ticktock-control-standin e2e/controlstandin.cpp)
    target_link_libraries(ticktock-control-standin PRIVATE Qt6::Quick LayerShellQt::Interface)
    add_dependencies(ticktock-control-standin TickTockInputQml)
    add_test(NAME tick-tock-input.e2e.control-keys
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-control-keys.sh"
            $<TARGET_FILE:ticktock-control-standin> "${_qml_path}"
            "${PROJECT_SOURCE_DIR}/data/desktop-release1.json"
            $<TARGET_FILE:ticktock-fake-input> $<TARGET_FILE:ticktock-test-window>)
    set_tests_properties(tick-tock-input.e2e.control-keys PROPERTIES LABELS e2e TIMEOUT 180)

    # A window that opens mid-click and mid-touch takes the activation from
    # the pie's surface: the pie still gets each stroke's release.
    add_test(NAME tick-tock-input.e2e.new-window
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-new-window.sh"
            $<TARGET_FILE:ticktock-control-standin> "${_qml_path}"
            "${PROJECT_SOURCE_DIR}/data/desktop-release1.json"
            $<TARGET_FILE:ticktock-fake-input> $<TARGET_FILE:ticktock-test-window>)
    set_tests_properties(tick-tock-input.e2e.new-window PROPERTIES LABELS e2e TIMEOUT 120)

    # The overlay gesture's KWin script with a stand-in for plasmashell (the
    # fake-input protocol has no touchpad gestures).
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS DBus)
    add_executable(ticktock-overlay-standin e2e/overlaystandin.cpp)
    target_link_libraries(ticktock-overlay-standin PRIVATE Qt6::DBus)
    add_test(NAME tick-tock-input.e2e.overlay-gesture
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-overlay-gesture.sh"
            "${PROJECT_SOURCE_DIR}/src/host/overlaygesture"
            $<TARGET_FILE:ticktock-fake-input> $<TARGET_FILE:ticktock-overlay-standin>)
    set_tests_properties(tick-tock-input.e2e.overlay-gesture PROPERTIES LABELS e2e TIMEOUT 120)

    # Alt tapped alone: the menu-bar pie's KWin script with a stand-in for
    # tick-tock-context-pies' host (format 6, rule 2.36).
    add_executable(ticktock-contextpies-standin e2e/contextpiesstandin.cpp)
    target_link_libraries(ticktock-contextpies-standin PRIVATE Qt6::DBus)
    # A Qt Widgets app that keeps its menu bar in the window (LW-72).
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Widgets)
    add_executable(ticktock-test-menu-window e2e/testmenuwindow.cpp)
    target_link_libraries(ticktock-test-menu-window PRIVATE Qt6::Widgets)
    add_test(NAME tick-tock-input.e2e.menubar-alt
        COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/e2e/test-menubar-alt.sh"
            "${PROJECT_SOURCE_DIR}/src/host/menubaralt"
            $<TARGET_FILE:ticktock-fake-input> $<TARGET_FILE:ticktock-test-menu-window> $<TARGET_FILE:ticktock-contextpies-standin>)
    set_tests_properties(tick-tock-input.e2e.menubar-alt PROPERTIES LABELS e2e TIMEOUT 200 SKIP_RETURN_CODE 77)
else()
    message(STATUS "tick-tock-input: the end-to-end test needs the host layer, kwin_wayland and the org.ticktock.pieengine QML module; skipped")
endif()
