// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A KWin script (not a compiled plugin): Meta, tapped alone, asks the
// first-test app to open the pie where the pointer is at that moment. KWin
// knows the position before the pie surface exists, which answers the pie
// engine's check-first question (docs/status.md).
//
// PLACEHOLDER: in a full Tick-Tock session plasmashell also wants Meta for its
// launcher; who owns Meta there is settled with the home pie (M3).
registerShortcut("tick-tock-first-test-pie", "Tick-Tock: open the pie at the pointer", "Meta", function () {
    const p = workspace.cursorPos;
    callDBus("org.ticktock.FirstTest", "/Pie", "org.ticktock.FirstTest", "SummonAt", p.x, p.y);
});
