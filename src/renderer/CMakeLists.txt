# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Renderer layer: QML module org.ticktock.input. Depends on Qt and the core,
# never on Plasma.
ecm_add_qml_module(TickTockInputQml URI "org.ticktock.input" VERSION 0.1 GENERATE_PLUGIN_SOURCE)
target_sources(TickTockInputQml PRIVATE
    gesturevaluesqml.cpp gesturevaluesqml.h
    matrixfile.cpp matrixfile.h
    moduleinfo.cpp moduleinfo.h
    pieinputarea.cpp pieinputarea.h
)
# The input layer's settings (ticktockrc [Input]): InputSettings, KConfigXT.
kconfig_add_kcfg_files(TickTockInputQml ticktock-input.kcfgc)
install(FILES ticktock-input.kcfg DESTINATION ${KDE_INSTALL_KCFGDIR})
target_link_libraries(TickTockInputQml PRIVATE Qt6::Qml Qt6::Quick TickTock::InputCore KF6::ConfigCore)
ecm_finalize_qml_module(TickTockInputQml DESTINATION ${KDE_INSTALL_QMLDIR})
