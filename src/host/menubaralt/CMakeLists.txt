# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Alt tapped alone opens the menu-bar pie (matrix format 6, summon-menu-bar;
# rule 2.36): a KWin script, off by default; the Tick-Tock session enables it.
install(DIRECTORY ./ DESTINATION ${KDE_INSTALL_DATADIR}/kwin/scripts/tick-tock-menubar-alt
    PATTERN CMakeLists.txt EXCLUDE)
