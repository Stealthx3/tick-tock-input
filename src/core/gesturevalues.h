// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The gesture vocabulary's shared timings and distances (tick-tock-shell
// docs/design/gesture-vocabulary.md, approved 30 December 2026). Their home is
// the matrix file's `timings` (format 16, docs/matrix-data.md); the values
// written here are the same ones, for when no matrix can be read. Any
// component reads them, with or without a pie:
//
//     #include <gesturevalues.h>   // links TickTock::InputCore
//     timer.setInterval(ticktock::input::gestureValues().pressHoldMs);
//
// In QML the GestureValues singleton of org.ticktock.input has the same names.
// This header is standard C++ only.

#pragma once

#include <set>
#include <string>

namespace ticktock::input
{

struct GestureValues {
    int pressHoldMs = 500; ///< `press-hold`: one press and hold for every pointer, pen and finger.
    double pressHoldDistance = 12; ///< `press-hold`: how far it may move meanwhile, in logical pixels; past it a press is a stroke.
    int timepieceMoveHoldMs = 600; ///< `timepiece-move-hold`: hold to move The Timepiece (artbook plate p. 92).
    int listHoldMs = 500; ///< `list-hold`: hold Wi-Fi, Bluetooth or Night light for its list.
    int overlayHoldMs = 500; ///< `overlay-hold`: a held Meta+Space opens the overlay on every screen.
    int controllerHoldMs = 2000; ///< `controller-hold`: Guide, Menu, or View with Menu.
    int overlaySpreadHoldMs = 2000; ///< `overlay-spread-hold`: this much longer spreads the overlay to every screen, where the summon is already a hold (rule 5.7).
    double flickSpeed = 600; ///< `flick`: a stroke let go at least this fast, in logical pixels a second.
    double pinchNotch = 0.12; ///< `pinch-notch`: the change in scale that is one zoom notch.
    double twistLock = 8; ///< `twist-or-zoom`: over a control, two fingers are a twist once turned this many degrees...
    double zoomLock = 0.06; ///< ...or a zoom once scaled by this much, whichever comes first.
    double stickCenter = 0.15; ///< `stick-center`: a stick tilted less counts as centered.
    double triggerPress = 0.5; ///< `trigger-press`: a trigger counts as pressed past this much of its travel.

    /// The `timings` names whose value has no source in the design documents
    /// (*guess* there). The approved answers settle the hold times; the others
    /// stay placeholders until a real device checks them.
    std::set<std::string> guesses = {"press-hold", "list-hold", "overlay-hold", "flick", "twist-or-zoom", "stick-center", "trigger-press"};
    bool isGuess(const std::string &timing) const
    {
        return guesses.count(timing) > 0;
    }
};

/// The installed matrix's values (installedmatrix.h says which file that is),
/// read once, or the ones above when there is none.
const GestureValues &gestureValues();

}
