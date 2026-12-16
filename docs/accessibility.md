<!--
SPDX-FileCopyrightText: Tick-Tock contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Accessibility (release plan 7.1) and crash safety (7.2)

tick-tock-input has no interface of its own: no window, item or text to give an accessible role. What it owes accessibility is that every pie can be driven **without a pointer**, so a screen-reader user, who works from the keyboard, reaches every function. Checked on 2026-12-06 against `data/desktop-release1.json` (format 10), and again on 2026-12-11 (phase 7, second pass) against format 12.

## Keyboard only (the keyboard row)

| Need | Binding | Where it is tested |
| --- | --- | --- |
| Summon home | tap Meta (at the pointer) | router `everyRowGoesHomeWithMeta` |
| Summon the context pie of the focus or caret | Menu key, Shift+F10 | router `table` |
| Summon the focused app's menu bar | Alt tapped alone, in any normal window with a menu bar, exported or in the window (KWin script `menubaralt`, LW-72) | router `table`, area `altTapOpensTheMenuBar`, e2e.menubar-alt; hand checks 14 and 45 |
| Summon the status pie | Meta+Alt+T, no pie open (format 12) | router and area `metaAltTOpensTheStatusPie`; hand check 43 |
| Aim | Right and Down step clockwise, Left and Up counterclockwise, around the ring; no pointer needed | router `table`, area `plainPieController` |
| Select | Enter or keypad Enter, as it is let go (a tap, or hold, step and let go) | router `activateOnRelease` |
| Item context | Menu or Shift+F10 on an open pie | router `itemContext` |
| Back, then close | Esc | router `table` |
| Close the whole pie | tap Meta with a pie open (version 11) | router `everyRowGoesHomeWithMeta`, area `metaClosesAnOpenPie` |
| Quick-select | Ctrl, Alt or Meta with a key | router `table` |
| Zoom | Ctrl with plus, = or minus | router `table` |
| Open control (dial, reel) | Up and Down step, Page Up and Page Down jump, Left and Right the second axis | router `table` |
| An open control's stops (the music control's player pills) | Tab and Shift+Tab (format 13) | router and area `tabStepsAControlsStops`, e2e.control-keys |
| An open control's main action (the music control's play or pause) | Space (format 14) | router and area `spaceRunsAControlsMainAction`, e2e.control-keys |
| An open control's second action (the music control's player window) | Ctrl+Enter, main block or keypad (format 15) | router and area `ctrlEnterRunsAControlsSecondAction`, e2e.control-keys |

`everyRowCoversTheDoneCheck` reads the matrix data and fails if the keyboard row loses summon, aim, select or back. While a pie is open `PieInputArea` takes every key, so no other application receives them (rule 1.11), and with no pie open a key with no binding goes on to the focused application.

What the pie announces (the aimed slice's name) is the engine's: see tick-tock-pie-engine's `docs/accessibility.md`. This repository sends the keys; the engine and the hosts expose what they select.

Not covered here: the window overview's pie runs inside KWin's overview effect, which is not on the accessibility bus (a known upstream gap, recorded in tick-tock-windows).

## Crash safety of the code that runs inside KWin

Input runs code in the compositor in two places, both **declarative KWin scripts, with no compiled plugin** (project rule), in `src/host/`:

- `menubaralt` (a JavaScript script; one `registerShortcut` handler for Alt, which calls tick-tock-context-pies over D-Bus);
- `overlaygesture` (a QML script; a `PinchGestureHandler` that calls the Table over D-Bus).

Both run in KWin's script engine. An exception or a failed D-Bus call is caught and logged by the engine (the QML script handles `onFailed` with a warning; the JavaScript handler returns for a window that is not a normal window, and while a pie is open), and a D-Bus call to a process that is not running only fails the call. Neither script holds state, loops or allocates native resources, so a failure of the receiving process (a crashed context-pies or Table) or a script error cannot take KWin down. To switch either off, set `[Plugins] tick-tock-menubar-altEnabled=false` or `tick-tock-overlay-gestureEnabled=false` in kwinrc; KWin's own shortcuts (Alt+Tab, Meta+Tab) are not touched by them. The one compiled KWin component of Tick-Tock, the title bar hook, belongs to tick-tock-context-pies, not to this repository.

tick-tock-first-test, the host in `src/host/firsttest`, is a separate application process; the renderer and core code run inside the other components' processes, which carry their own crash recovery.
