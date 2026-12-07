// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The summon-menu-bar intent of the input matrix (format 6, keyboard row:
// key-tap Alt): Alt tapped alone opens the active app's menu bar as a pie at
// the pointer, for apps that export it (artbook rule 2.36). A modifier-only
// global shortcut fires only when Alt is pressed and released with no other
// key, so Alt+Tab, Alt+F3 and the pie's Alt quick-selects stay as they are.
// The app sees the Alt press and release too (KWin knows it was a tap only at
// the release; open point 18 in docs/status.md).
//
// The receiver is tick-tock-context-pies' host:
// org.ticktock.ContextPies.ShowMenuBar(s window, i x, i y) -> b, with KWin's
// internalId of the window and the pointer in global logical coordinates.
// A window that exports no menu bar keeps Alt as its own: no call.
// With a Tick-Tock pie open (its process owns org.ticktock.ActivePie, the
// engine's one-pie rule) Alt opens nothing over it (IN-6): KWin may still call
// the app under a layer-shell pie the active window.

function exportsMenuBar(w) {
    return w.hasApplicationMenu;
}

registerShortcut("tick-tock-menubar-pie", "Tick-Tock: open the menu bar pie", "Alt", function () {
    const w = workspace.activeWindow;
    if (!w || !exportsMenuBar(w)) {
        return;
    }
    const p = workspace.cursorPos;
    const window = w.internalId.toString();
    callDBus("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", "org.ticktock.ActivePie",
             function (pieOpen) {
                 if (pieOpen === true) {
                     return;
                 }
                 callDBus("org.ticktock.ContextPies", "/ContextPies", "org.ticktock.ContextPies", "ShowMenuBar",
                          window, Math.round(p.x), Math.round(p.y));
             });
});
