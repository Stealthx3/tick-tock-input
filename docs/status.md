# Status

Per-PR entries are in docs/status/, newest first by file name.

## Milestone M1 (first test): done, merged (#2)

 Exit check, *a pie opens at the cursor on Meta and switches windows in the nested kwin_wayland session, with no KWin plugin*: **passed** in the lab, on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04), as `tick-tock-input.e2e.first-test` in tick-tock-shell's integration build. The test opens two windows, moves the pointer to (500, 400) and taps Meta through KWin's fake-input protocol; the pie opens at exactly (500, 400); a loose flick toward one window's slice, far past the drawn pie, and a click activate that window.

The pie engine's check-first question (the pointer position when Meta is pressed) is answered in tick-tock-pie-engine's `docs/status.md`: a KWin script reads `workspace.cursorPos` and passes it with Meta.

What this project adds:

- **Intents and the matrix as data** (`src/core/input.h`; `data/desktop-release1.json`; documented in `docs/matrix-data.md`, a shared interface owned here): the five desktop rows of release 1 (mouse, touchpad, keyboard only, pen, touch screen), each binding citing the matrix or marked as a guess.
- **The router**: the first matching binding of the event's row gives the intent; unbound input is held while a pie is open (rule 1.11); a held summon's release belongs to the stroke; the active input switches the pie mode the moment it changes (rule 1.9), while keys such as Esc do not.
- **`PieInputArea`** (QML module `org.ticktock.input`): mouse, touchpad, pen, touch (with press and hold), keys, Ctrl and the wheel, and pinches, turned into raw events and applied to a `PieController`.
- **`tick-tock-first-test`** (host): Meta through a KWin script with the pointer position; a full-screen layer-shell overlay with exclusive keyboard; the open windows from libtaskmanager as a pie; activation of the chosen one. A prototype for M1 only: the window pie belongs to tick-tock-windows and Meta's home pie to tick-tock-home-search.
- **Tests**: the rows as a table, mode switching, held summons, a matrix change made as a data edit; and the end-to-end exit check with a fake-input driver and test windows.

## Matrix format version 2: intents for controls (proposed by tick-tock-controls): merged (#3)

 `when: control` matches only while a control is open in the pie's place (rule 2.7); the `rotate` event (a two-finger twist); the `turn`, `twist` and `jump` intents. Rows: the wheel and a touchpad's two-finger scroll turn an open control, two fingers twist it on a touchpad or a touch screen, Up and Down raise and lower it, Page Up and Page Down jump (guesses, `docs/matrix-data.md`). `PieInputArea` reads the controller's `controlActive`, sends turn, twist and jump only to a controller that has them (tick-tock-controls' `ControlHost`), routes `RotateNativeGesture` and two touch points as twists, and two touch points' pinch as zoom (the touch screen row already bound it). The fake-input driver gains `scroll` and touch commands. Tests: `core.router` (`controlsTurn`); tick-tock-controls' end-to-end test drives the wheel, keys and touch twist through it.

Open points it adds: keys on a control (Up raises, Page Up jumps up; guesses); a two-finger scroll turns like the wheel (interpretation); two fingers on a touch screen drop the stroke the first one began (interpretation); the touchpad twist's sign and units need a real touchpad.

## Fix: zoom from a scroll counts whole notches: merged (#13)

A high-resolution wheel (or Ctrl and a touchpad's two-finger scroll) reports fractions of a notch, and each report zoomed a whole notch, so one physical notch could zoom eight. The router now adds them up per input and zooms by whole notches; a change of direction starts over; several notches in one report zoom several. Pinches already come in notches. Test: `core.router` (`scrollZoomCountsWholeNotches`); passes in the lab (Plasma-free).

## Matrix format version 5: zoom on the bare Timepiece: merged (#12)

The maintainer's decision of 1 December 2026, asked by the integration session for the Timepiece; additive, and versions 1 to 4 still read:

- **`when: timepiece`**: with no pie open and the input over the bare Timepiece, the zoom rows apply: Ctrl and the wheel (mouse), a pinch (touchpad and touch screen), Ctrl with plus, = or minus (keyboard, while the Timepiece has the focus). The pen has no zoom in rule 1.15 or the matrix, so none here (open point 16). With a pie open, the pie zooms as before.
- **No conflicts**: the rows match only when the host says the input is over the Timepiece (`PieState::onTimepiece` in core, `PieInputArea.onTimepiece` in QML); over any other surface Ctrl and the wheel stay that surface's.
- **`PieInputArea`** gives such a zoom as `timepieceZoomRequested(delta)` (±1 a notch), not to the pie's controller; it works with no controller set.
- **Tests**: `core.router` (`timepieceZoom`, versions); `renderer.pieinputarea` (`timepieceZoom`). Passes in the lab: Plasma-free 3/3, Plasma 6.8 (Arch) 6/6 and 6.6 LTS (Ubuntu) 5/5, e2e included.

## Matrix format version 4: hold timing; the trigger on a pie: merged (#11)

Asked by the integration session; additive, and versions 1 to 3 still read (`docs/matrix-data.md`, version table):

- **Hold timing per row** (`hold: {ms, tolerance, isGuess, note}`), read in core (`Matrix::holdTiming`) and QML (`PieInputArea.holdTiming(input)`), so hosts stop hard-coding a hold. The touch screen: 500 ms within 12 px, marked guesses (the design documents give none); `PieInputArea` now times its touch hold from it. The release 2 draft's controller: 2 s (given by the matrix).
- **The trigger on an open pie** (release 2 draft; tick-tock-controls' open point 22): `when: pull-slice` (the controller's `pullAimed` property); the right trigger pulls an aimed pull slice and otherwise zooms in; the left trigger zooms out; a trigger zooms once each time it passes half its travel (placeholder). Marked as an interpretation for the artbook.
- **Tests**: `core.router` (`holdTiming`, `triggerPullsOrZooms`, versions); `renderer.pieinputarea` (`triggerOnAPie`, `holdTimingFromTheMatrix`). Passes in the lab: Plasma-free, Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04), e2e included.

## Matrix format version 3: controls' stick, trigger and second axis; the overlay intent: merged (#8)

 As tick-tock-controls proposed (its `docs/status.md`, Interface needs), all additive; version 1 and 2 documents still read (`docs/matrix-data.md` has the version table):

- **Core**: the `stick`, `trigger` and `gesture` events; `aim` from a stick gives a direction (0 to 360° clockwise from 12) and a tilt (0 to 1); `pull` (0 to 1); `step2` (±1); a global `overlay`.
- **Rows**: Right and Left on an open control now send `step2`; the touchpad's four-finger pinch out is `overlay` (documenting the KWin script's binding, merged in #9).
- **Release 2 draft of the controller row** (`data/controller-release2-draft.json`, as the integration session asked: release 1 leaves room for later rows without building them): on an open control the left stick aims, the right trigger pulls, the D-pad steps (left and right on the second axis), B goes back; on an open pie the D-pad steps, A selects, B goes back. No release 1 host loads it; `Matrix::addRows` and `PieInputArea.extraMatrixPaths` add it for tests and tick-tock-controls.
- **`PieInputArea`**: `gamepadButton`, `gamepadStick` (with a placeholder 15% dead zone; only changes are input) and `gamepadTrigger` for a gamepad source, and `gesture`; it calls `aim(angle, tilt)`, `pull(amount)` and `step2(delta)` on a controller that has them (a controller without `step2` gets `step`, so the dial and reel work before ControlHost has it), and emits `overlayRequested()`.
- **Tests**: `core.router` (`controlsVersion3`, `overlayIsGlobal`, `versions`); new `renderer.pieinputarea`, which loads `PieInputArea` from the built module and drives mock controllers (ControlHost-like and a plain pie). Passes in the lab: Plasma-free, Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04), e2e included.
- **No fake gamepad end to end**: `/dev/uinput` is root-only in the lab guest and missing in the containers (and in CI). Qt has no gamepad input, and no gamepad source reads real devices yet: it is release 2's (open point 12).

## The four-finger pinch out opens the widget overlay (rule 5.7): merged (#9)

 The matrix's `overlay` intent (format 3, touchpad row, `gesture pinch-out-4`) as a declarative KWin script, `src/host/overlaygesture` (installed as `tick-tock-overlay-gesture`, off by default): KWin's `PinchGestureHandler` (Plasma 6.4 and later), four fingers expanding, calls the Table's overlay router in plasmashell, `org.kde.plasmashell` `/org/ticktock/Table/Overlay` `org.ticktock.Table.Overlay.Summon("")` (a tap on the screen in use; tick-tock-table's `docs/status.md`, Interfaces). No compiled plugin.

- **Test** (`tick-tock-input.e2e.overlay-gesture`): KWin's fake-input protocol has no touchpad gestures, so a stand-in. In a headless nested KWin, the script's own `main.qml` loads as a component under a test `main.qml` that adds a Meta+F12 `ShortcutHandler` calling the same `summon()`; `ticktock-overlay-standin` owns `org.kde.plasmashell` and logs the call, which must be exactly `Summon("")`. Passes in the lab on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04).
- **Linux machine checklist**: a real four-finger pinch out on a touchpad opens the overlay on the screen in use, and a second one closes it; KWin's own four-finger gestures still work; a four-finger pinch in does nothing.

## Fake input: keydown and keyup: merged (#7)

 `ticktock-fake-input` gains `keydown K` and `keyup K`, so end-to-end tests can hold a chord such as Meta+Space (asked for by the Timepiece and the Table, which carry TEMPORARY copies of the driver until this merges; tick-tock-shell's Follow-ups). The first test now taps Meta as `keydown 125`, a pause, `keyup 125`. Passes in the lab on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04).

## Test: every release 1 row covers the done check: merged (#14)

Branch `done-check-test`. `core.router` (`everyRowCoversTheDoneCheck`) reads the data and checks that each of the five release 1 rows can summon, aim, select and go back on its own device, then drives each step through the router, so a matrix edit that drops one fails. Home from a pointer alone is clicking or tapping the clock, which the Timepiece handles, not the router (decided, see below). Passes in the lab (Plasma-free).

## The pie mode for an input in QML: merged (#15)

Branch `mode-for-qml`, asked by the Table through the integration session: a pie opened outside the input surface (the widget pie's right-button catcher) still unfolds as its input's row says (rule 1.9). `modeFor(input)` gives the row's mode as `PieController.Mode` (0 node chain, 1 child ring; -1 for no such row) on `PieInputArea`, beside `holdTiming`, and on the `ModuleInfo` singleton from the installed matrix, with `holdTiming` there too. Test: `renderer.pieinputarea` (`modeFor`); passes in the lab (Plasma-free).

## The maintainer's decisions of 1 December 2026 (this branch)

Recorded from the integration session's list (Tick-Tock planning, decisions answered 2026-12-01):

- **Home from the clock** (was open point 17): the Timepiece owns the clock's click and tap. The pointer rows' `key-tap Meta` notes now say so; no binding changes.
- **Dwell and switch access**: release 2. Out of release 1 scope in the README.
- **Pen zoom** (was part of open point 16): none in release 1, on a pie or on the clock.
- **Haptic feedback**: release 2, with controllers.
- **Meta+Tab opens the window overview**: tick-tock-windows' global shortcut "Tick-Tock Window Overview" carries the key; the matrix documents it and routes nothing (`docs/matrix-data.md`). Agreed with tick-tock-windows, whose effect sets Meta+Tab as the default key (tick-tock-windows#22). Stock Plasma also binds Meta+Tab to KWin's "Walk Through Windows" and plasmashell's "Walk through activities"; tick-tock-shell's session frees both in kglobalshortcutsrc. Nothing in input clashes: the Meta tap is modifier-only.
- **Alt tapped alone opens the menu-bar pie** (rule 2.36): tick-tock-input builds the Alt-tap signal, a KWin script like the overlay gesture's; agreed with tick-tock-context-pies: `org.ticktock.ContextPies.ShowMenuBar(s window, i x, i y)` at the pointer, called only for a window that exports a menu bar. Built on the branch below.
- **Settings**: KConfigXT-generated classes, all in `~/.config/ticktockrc`, one group per component. tick-tock-input has no user settings in release 1 (its timings are matrix data); the first ones (dwell, in release 2) go in the group `[Input]`.

## Matrix format version 6: Alt tapped alone opens the menu-bar pie: merged (#17)

Branch `menubar-alt`, for tick-tock-context-pies (rule 2.36; the maintainer's decision 38).

- **The KWin script** `src/host/menubaralt` (`tick-tock-menubar-alt`, JavaScript, off by default; the session enables it with `[Plugins] tick-tock-menubar-altEnabled=true` in kwinrc): a modifier-only global shortcut on Alt. On a tap over a normal window (or one that exports a menu bar, `hasApplicationMenu`), it calls `org.ticktock.ContextPies /ContextPies ShowMenuBar(internalId, x, y)` with the pointer. Since LW-72 (option c) Qt apps keep their menu bars in the window and export none, so the host, which reads them there, answers false for a window with no menu bar and Alt stays the app's; panels, docks and the desktop are not asked. Alt+Tab, Alt+F3 and Alt quick-selects are chords, not taps.
- **The matrix**: `summon-menu-bar` (format 6) on the keyboard row, `key-tap Alt`, `when: closed`. Inside a focused `PieInputArea` it is `menuBarRequested(x, y)`.
- **Tests**: `core.router` (`altTapOpensTheMenuBar`), `renderer.pieinputarea` (`altTapOpensTheMenuBar`), and `e2e.menubar-alt` in a headless nested KWin with a stand-in host: Alt over a window with no menu bar calls nothing; with the check answering yes, Alt tapped at (300, 200) calls `ShowMenuBar(window, 300, 200)` once, and Alt+Tab and Alt+F call nothing.

## Matrix format version 7: scrolling a list: merged (#19)

Branch `scroll-list`, for tick-tock-notifications' recall (notifications#16; the maintainer's decision "use the scroll gesture available to each input"), agreed with notifications.

- **Data**: `when: list` and `scroll-list` with a `unit` (`rows`, `pixels`, `pages`, `ends`) on every desktop row: the wheel (a row per notch), a two-finger scroll (pixels), Up and Down, Page Up and Page Down, Home and End, and the drags (documentation: the list's own drag handler keeps them). Draft controller: the D-pad. Ctrl and the wheel over a list: ignored.
- **Signs**: the rows are screen-natural; the host's `listOlderUp` flips rows, pixels and pages so positive always goes toward older entries; `ends` is -1 newest, +1 oldest.
- **PieInputArea**: `overList`, `listOlderUp`, `listScrollRequested(amount, unit)`. Over a list it takes no presses, touches or hover. With no pie open, keys and scrolls with no binding are no longer accepted, so they reach what lies below (Esc to recall's own handler).
- **Tests**: `core.router` (`listScroll`), `renderer.pieinputarea` (`listScroll`).

## Test fix: e2e.menubar-alt on the shell's Arch CI: no render node: merged (#20, #21)

On tick-tock-shell#35's Arch job KWin quit during Alt+Tab in both sessions (exit 139), with no call from the script on the chords. With KWin's own log on stderr (`QT_FORCE_STDERR_LOGGING=1`; it logs to the journal otherwise) the cause shows: "Found no render device", "The used windowing system requires compositing", "We are going to quit KWin now". That container has no `/dev/dri` render node, and KWin 6.8's virtual backend cannot composite without one (`KWIN_COMPOSE=Q` is refused: the virtual backend has no QPainter compositor). The Alt tap itself works there; the switcher's window is what needs compositing. tick-tock-windows' tests skip without a render node (exit 77), so they do not cover this either.

Branch `menubar-alt-no-switcher-ui`: without a render node the test is skipped (exit 77, `SKIP_RETURN_CODE`), as tick-tock-windows' tests are: on shell#35's Arch job KWin quit even with `[TabBox] ShowTabBox=false`, so nothing short of compositing makes these sessions usable there. With a render node (the lab, the Dell, CI jobs that have one) the full check runs: a switcher of the test's own (a caption in a Qt Quick window, no thumbnails), Alt held past its show delay, Alt+Tab must show it, and the tap and chord checks. KWin runs with `QT_QUICK_BACKEND=software`, `QT_FORCE_STDERR_LOGGING=1` and its tabbox and QML logs. A real session has a GPU and is not affected. Open: the shell's Arch CI job does not run this test (nor windows' Alt+Tab tests) until its container gets a render node (tick-tock-shell's CI).

## Matrix format version 8: the pie navigation rule: merged (#22)

Branch `activate-on-release`. The maintainer's rule of 1 December 2026: summon → aim → activate, or summon → hold activate → aim → let go; movement alone never chooses, pull slices excepted. Audit of every row, agreed with tick-tock-pie-engine (which removes its one movement commit, the node chain's submenu at rim + commit distance): no input row selects on movement or distance. Changes: Enter and the draft controller's A choose as they are let go (`key-release`, `release`), only for a press made with the pie open, so holding them while stepping and letting go chooses; on a touch screen a hold on an open pie cancels only when lifted without moving, and a hold that moves on is a stroke. Held summons keep handing their release to the engine (one-stroke choice). Tests: `core.router` (`activateOnRelease`, the table, the done check), `renderer.pieinputarea` (the controller's A; `touchHoldOnAnOpenPie`, added after the merge: held still and lifted cancels with no release, a hold that moves on is released where it lifts; `touchHoldSummonsAndChoosesOnRelease`: a touch hold with no pie open asks for the context pie held, and its lift over a slice reaches the engine as a release; `mouseHeldSummonAndClick`: a right press summons held and its release over a slice is a release, a left click on an open pie a press and a release).

## Matrix format version 9: the aimed item's context (in review)

Branch `item-context`, for tick-tock-home-search's app-icon pie (the maintainer's decision of 2 December 2026), agreed with home-search. On an open pie every row's context trigger gives `item-context` instead of `back`: right-click and a two-finger tap (on the right button's release, its press held as before), the pen's barrel, a touch hold lifted without moving, the Menu key and Shift+F10 (new on an open pie), the draft controller's Menu held 2 s. `PieInputArea` calls the controller's `itemContext(x, y)` when it has one (-1, -1 from keys and the controller), which opens the aimed app's app-icon pie or goes back itself; a controller without it goes back as before. Esc and B stay back. Tests: `core.router` (`itemContext`, the table, the done check), `renderer.pieinputarea` (`itemContextOrBack`).

## Zoom input settings (in review)

Branch `zoom-input-settings`, check 6.4 "zoom inputs". Installed kcfg `ticktock-input.kcfg`, group `[Input]` of `ticktockrc`: `ZoomWheel`, `ZoomPinch`, `ZoomKeys`, `ZoomTriggers` (bool, default true). `PieInputArea` reads them and follows KConfig change notifications; a switched-off kind of zoom is held, not passed to a later binding. `InputRouter::setZoomInputs` for other hosts.

## Input in use, told to the pie (in review)

`PieInputArea` sets `PieController.input` (tick-tock-pie-engine#55) when the active input changes and when a controller is set: `mouse`, `touchpad`, `keyboard`, `pen`, `controller`, and `touch` for the touch screen.

## Exit check pre-run (plan 7.6, in review)

`docs/exit-check.md`: one row per check. New test `everyRowGoesHomeWithMeta`.

## Three-finger click (in review)

The maintainer chose a three-finger click (middle click) on a title bar for the window pie, in place of a press: KWin scripts and effects have no hold gesture, and a new compiled hook is not allowed. The session sets the title bar's middle click (tick-tock-shell#49). The design matrix still says "press" (tick-tock-shell owns it). Open point 9 and M3's list: the three-finger press is no longer pending.

## Audit fix pass (2026-12-07, in review)

The pre-checklist audit of 2026-12-06 (`input.md` in the audit folder): IN-1 to IN-20 and the routed items, one pull request per fix.

- #35 (merged): keypad keys and Shift+plus match the keyboard row (IN-4); kcfg wording (IN-14); hand check 13 names the click method (IN-10).
- #36: strokes end when the area hides, loses its grab or the pie closes (IN-3, IN-15).
- #37: the input in use reaches the pie through a ControlHost; no dynamic properties (IN-1, IN-12).
- #38: unbound presses with no pie go on; held input with no intent stays held (IN-5, IN-13).
- #39: the pen's tablet events reach the area; hover keeps the touchpad; Ctrl and a touchpad scroll zoom (IN-19, IN-20, LW-46).
- #40: matrix version 11, Meta tapped with a pie open closes it (HS-18, the maintainer's decision of 7 December 2026); versions hold their own features (IN-16).
- #41: pinch and twist lock to one over a control; log-scale notches; no leftovers (IN-7, IN-8, IN-9); the recogniser's log (CT-15).
- #42: nothing an e2e session starts outlives its test (IN-18).
- #43: Alt opens no menu-bar pie over an open Tick-Tock pie (IN-6).
- #44: the engine's press is cancelled when a touch stroke is dropped (IN-2); merges after tick-tock-pie-engine's `pointerCancelled()`.

Not here: IN-11 (controls), IN-17 (windows), IN-14's KCM wording (themes), IN-5's main fix (notifications), IN-10's click method (the session, tick-tock-shell). F-15 (context pies' touch tap): the touch row is not the cause (walk cells 88 and 90: a touch press and release on an open pie give press and release; the engine's press aims at the target). TP-15 (a key for the status pie): decided 8 December 2026, Meta+Alt+T (matrix format 12, `summon-status`); tick-tock-timepiece registers it.

## Next

- Formats 3 to 8 are merged (the last: scrolling a list for recall, the pie navigation rule), with the Alt tap's KWin script and its end-to-end test. tick-tock-controls wires `aim`, `pull` and `step2` into `ControlHost`; notifications' recall uses format 7.
- M3: the remaining work on the five rows (pen and touch screen on real hardware, the three-finger press, KWin's touchpad gestures): needs real hardware.

## Open points

1. **Arrow keys**: Right and Down step clockwise, Left and Up counterclockwise (guess; the matrix says only "step around the ring").
2. **Meta from the keyboard**: decided 4 December 2026, at the pointer in release 1.
3. **Pen barrel button "cancels"**: read as back a level, then close (interpretation, as the case study notes).
4. **Quick-select modifiers**: every Ctrl, Alt and Meta combination is offered to the open pie (which modifier carries what is a matrix open point).
5. **Press and hold**: 500 ms and 12 px, approved with the gesture vocabulary on 30 December 2026 (format 16, `timings`; no older document sets them). **Pinch**: 12% of pinch per zoom notch, counted in log scale (placeholder, after the motion studies' 12% notch). **Pinch or twist over a control**: the gesture locks after 8° of turn or 6% of scale (placeholders, IN-7; design question).
6. **Mouse and touchpad** cannot be told apart by a Wayland client: Qt reports some pointers as touchpads (KWin's fake pointer among them). Both rows use node chains with the same bindings here, so the pie behaves the same, but per-device tuning (case study p. 31) will need another source, such as KWin's input device list.
7. **Who owns Meta in a full Tick-Tock session** (see tick-tock-pie-engine, open point 9).
8. **The first-test app's window order** is most recently used first (placeholder; the window pie's order belongs to tick-tock-windows).
9. **Check first** items from the README (a global three-finger press; reassigning KWin's touchpad gestures) are not started; they need real hardware.
10. **Controller row, release 2 draft**: D-pad directions on an open control and on a pie are guesses; the right trigger pulls over a control instead of zooming (interpretation of rule 1.15); the stick's 15% dead zone is a placeholder (`stick-center`). The controller's summons and its stick on a pie (needs an angle aim in the pie engine) are release 2.
11. **The four-finger pinch is in a KWin script**, so changing it is a script edit as well as a data edit.
12. **Gamepad source**: nothing reads a real gamepad yet (Qt has none; evdev or SDL in release 2). A uinput fake gamepad for end-to-end tests needs `/dev/uinput` in the lab guest and containers (tick-tock-shell's provisioning).
13. **A held pinch** (rule 5.7: held, the overlay opens on every screen) is not told apart from a tap: KWin reports a pinch once it completes. Press and Release on the router could carry it if a hold is defined for a pinch (design question).
14. **Hold timing values**: settled by the gesture vocabulary (30 December 2026) and shared from format 16's `timings`; each component moves to them in its own pull request. The pen has no press and hold in the matrix (its context trigger is the barrel button), so no pen timing; the title bar hook's pen hold is outside the matrix (design question).
15. **The trigger on a pie** pulls an aimed pull slice, else zooms (interpretation for the artbook); a trigger counts as pressed past half its travel (placeholder).
16. **Zoom on the bare Timepiece**: rule 1.15 speaks of an open pie only; the maintainer's decision of 1 December 2026 extends zoom to the bare clock, to be carried into the artbook. The pen has no zoom in release 1 (decided the same day).
17. **Home from the clock**: decided 1 December 2026, the Timepiece owns the clock's click; the rows' `key-tap Meta` notes say so.
18. **Alt tapped alone** reaches the focused app too: KWin knows it was a tap only at the release, so an app that shows mnemonics or focuses its own menu bar on Alt does that as well as the menu-bar pie opening.
19. **The controller's stick on a list** (release 2 draft): only the D-pad scrolls; the stick needs a repeat rate while held (no document sets one).
20. **A key for the status pie** (TP-15): decided by the maintainer on 8 December 2026: Meta+Alt+T with no pie open (format 12, `summon-status`). Open until tick-tock-timepiece registers the global shortcut and opens its status pie on it; indicator and Timepiece pies still have no key.
21. **Meta closes an open pie** (version 11): decided 7 December 2026 (HS-18); the artbook's rule 1.11 does not say it yet.

## Interface needs

- For every surface that opens a pie: open it in `ModuleInfo.modeFor(input)`'s mode, or the one `summonRequested` carries, never a fixed node chain. Until they all do, a PC handheld keeps the desktop's rows (docs/matrix-data.md, "Devices").
- For tick-tock-notifications: `PieInputArea.listZoomRequested(int delta)` on an area with `overList` (store under zoom key `recall`); for a touch pinch call `touchPinch(change)` from a `PinchHandler` on the list.
- For tick-tock-controls: an invokable `activationHeld(bool)` on the controller (`ControlHost`, forwarded by wrappers) is called by `PieInputArea`, whose `activateHeld` property says the same: true while the activate input is down on an open pie, a gamepad's A included, for the hub highlight.
- For tick-tock-pie-engine (IN-2): `PieController.pointerCancelled()`, clearing a press without choosing; `ControlHost` and home's wrapper forward it.
- For tick-tock-home-search (HS-18, IN-1): the `pieInput` wrapper's `dismiss()` (or back until closed, which the area does without it) and an `input` property forwarded to the pie.
- The matrix data is a shared interface (format version 16). Changes to its format come here as pull requests, reviewed by tick-tock-shell; changes to rows follow the matrix document.
- From tick-tock-controls: `ControlHost.aim(angle, tilt)`, `pull(amount)` and `step2(delta)`, called by name; and (format 4) a `pullAimed` property, true while the open pie's aimed slice is an enabled pull slice, so the trigger can pull it.
- For hosts that open a pie outside a `PieInputArea` (the Table's widget pie): `ModuleInfo.modeFor(input)` for the `mode` to pass, and `ModuleInfo.holdTiming(input)`.
- For hosts that time a press and hold (tick-tock-context-pies' title bar hook, the Timepiece): read `GestureValues.pressHoldMs` and `pressHoldDistance` in QML, or `gestureValues()` in C++ (format 16, docs/matrix-data.md, "Shared timings").
- For tick-tock-shell: the Tick-Tock session enables the KWin script `tick-tock-overlay-gesture` (`[Plugins] tick-tock-overlay-gestureEnabled=true` in kwinrc, or KWin's scripting D-Bus); it is off by default so installing it does not change a plain Plasma session.
- For the Timepiece (format 5): a `PieInputArea` over the bare clock with `onTimepiece` true while the input is over it (or always, for an area that is only the clock), handling `timepieceZoomRequested(delta)`; keyboard zoom needs that area to have the focus.
- For tick-tock-notifications (format 7): a `PieInputArea` over recall's band with `overList: true` and `listOlderUp` set from its edge, handling `listScrollRequested(amount, unit)`; drags stay in its own handler.
- From tick-tock-context-pies: `org.ticktock.ContextPies /ContextPies ShowMenuBar(s window, i x, i y) -> b`, called by the KWin script `tick-tock-menubar-alt`; for tick-tock-shell, the session enables that script in kwinrc.
- From tick-tock-table: `org.ticktock.Table.Overlay.Summon(output)` on plasmashell's connection, as documented there.
- For controllers that know what is aimed (tick-tock-home-search's Home.qml, format 9): an invokable `itemContext(real x, real y)` that opens the aimed item's context or calls `back()`; x, y are -1, -1 from keys and the controller.
- From tick-tock-pie-engine: `PieController`'s invokable methods (`pointerMoved`, `pointerPressed`, `pointerReleased`, `step`, `select`, `back`, `zoomBy`, `quickSelect`) and its `mode` and `open` properties, used by name.
