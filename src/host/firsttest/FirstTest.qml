// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The first test's pie surface: the engine's placeholder renderer driven by
// the input layer. Transparent outside the pie.

import QtQuick
import org.ticktock.pieengine
import org.ticktock.input

Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false

    property alias controller: pie
    property alias input: area

    function summonMenu(json, x, y, mode, held) {
        return pie.summonJson(json, x, y, mode, true, held)
    }

    PieController {
        id: pie
        screen: Qt.rect(0, 0, win.width, win.height)
    }
    PieView {
        anchors.fill: parent
        controller: pie
    }
    PieInputArea {
        id: area
        anchors.fill: parent
        controller: pie
        focus: true
    }
}
