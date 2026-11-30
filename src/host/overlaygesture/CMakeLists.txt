# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# The four-finger pinch out (matrix format 3, the overlay intent; rule 5.7): a
# declarative KWin script, off by default; the Tick-Tock session enables it.
install(DIRECTORY ./ DESTINATION ${KDE_INSTALL_DATADIR}/kwin/scripts/tick-tock-overlay-gesture
    PATTERN CMakeLists.txt EXCLUDE)
