// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The overlay intent of the input matrix (format 3, touchpad row: gesture
// pinch-out-4): a four-finger pinch out on a touchpad opens or closes the
// widget overlay on the screen in use (artbook rule 5.7). KWin recognises the
// gesture (PinchGestureHandler, Plasma 6.4 and later), so this is a
// declarative KWin script, not a compiled plugin. It calls the Table's overlay
// router in plasmashell (tick-tock-table, docs/status.md, Interfaces):
// Summon("") is a tap on the screen in use, and a second one closes it.
// PLACEHOLDER: a held pinch (rule 5.7: held, it opens on every screen) is not
// told apart from a tap; KWin reports a pinch only once it completes.

import QtQuick
import org.kde.kwin

Item {
    id: root

    /// Open or close the overlay on the screen in use.
    function summon() {
        summonCall.call();
    }

    DBusCall {
        id: summonCall
        service: "org.kde.plasmashell"
        path: "/org/ticktock/Table/Overlay"
        dbusInterface: "org.ticktock.Table.Overlay"
        method: "Summon"
        arguments: [""]
        onFailed: console.warn("tick-tock-overlay-gesture: the Table's overlay router did not answer")
    }

    PinchGestureHandler {
        direction: PinchGestureHandler.Direction.Expanding
        fingerCount: 4
        onActivated: root.summon()
    }
}
