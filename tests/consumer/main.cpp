// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <gesturevalues.h>
#include <handheld.h>
#include <installedmatrix.h>
#include <keyboardrule.h>
#include <ticktock_input.h>

#include <cstdio>

int main()
{
    const auto v = ticktock::input::version();
    std::printf("found tick-tock-input %.*s\n", int(v.size()), v.data());
    // The shared values need no pie and no QML (docs/matrix-data.md).
    const auto &values = ticktock::input::gestureValues();
    std::printf("press and hold %d ms, %g px; handheld %d\n", values.pressHoldMs, values.pressHoldDistance, ticktock::input::isHandheld());
    return v.empty() || values.pressHoldMs <= 0 ? 1 : 0;
}
