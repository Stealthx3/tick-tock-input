# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# tick-tock-first-test: milestone M1's prototype (see main.cpp). It loads the
# QML modules org.ticktock.pieengine and org.ticktock.input at run time.
add_executable(tick-tock-first-test main.cpp)
qt_add_resources(tick-tock-first-test firsttest_qml
    PREFIX "/qt/qml/org/ticktock/firsttest"
    FILES FirstTest.qml)
target_link_libraries(tick-tock-first-test PRIVATE
    Qt6::Gui Qt6::Quick Qt6::Qml Qt6::DBus
    PW::LibTaskManager LayerShellQt::Interface)
install(TARGETS tick-tock-first-test ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
# KWin hands privileged Wayland interfaces only to programs whose desktop file
# lists them (here, the window-management protocol libtaskmanager uses).
configure_file(org.ticktock.FirstTest.desktop.in org.ticktock.FirstTest.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.ticktock.FirstTest.desktop DESTINATION ${KDE_INSTALL_APPDIR})
# The KWin script that gives Meta and the pointer position (see main.cpp).
install(DIRECTORY kwinscript/ DESTINATION ${KDE_INSTALL_DATADIR}/kwin/scripts/tick-tock-first-test)
