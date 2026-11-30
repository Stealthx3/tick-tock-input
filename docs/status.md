# Status

## Milestone M1 (first test): built, in review

Branch `m1-first-test`. Exit check, *a pie opens at the cursor on Meta and switches windows in the nested kwin_wayland session, with no KWin plugin*: **passed** in the lab, on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04), as `tick-tock-input.e2e.first-test` in tick-tock-shell's integration build. The test opens two windows, moves the pointer to (500, 400) and taps Meta through KWin's fake-input protocol; the pie opens at exactly (500, 400); a loose flick toward one window's slice, far past the drawn pie, and a click activate that window.

The pie engine's check-first question (the pointer position when Meta is pressed) is answered in tick-tock-pie-engine's `docs/status.md`: a KWin script reads `workspace.cursorPos` and passes it with Meta.

What this project adds:

- **Intents and the matrix as data** (`src/core/input.h`; `data/desktop-release1.json`; documented in `docs/matrix-data.md`, a shared interface owned here): the five desktop rows of release 1 (mouse, touchpad, keyboard only, pen, touch screen), each binding citing the matrix or marked as a guess.
- **The router**: the first matching binding of the event's row gives the intent; unbound input is held while a pie is open (rule 1.11); a held summon's release belongs to the stroke; the active input switches the pie mode the moment it changes (rule 1.9), while keys such as Esc do not.
- **`PieInputArea`** (QML module `org.ticktock.input`): mouse, touchpad, pen, touch (with press and hold), keys, Ctrl and the wheel, and pinches, turned into raw events and applied to a `PieController`.
- **`tick-tock-first-test`** (host): Meta through a KWin script with the pointer position; a full-screen layer-shell overlay with exclusive keyboard; the open windows from libtaskmanager as a pie; activation of the chosen one. A prototype for M1 only: the window pie belongs to tick-tock-windows and Meta's home pie to tick-tock-home-search.
- **Tests**: the rows as a table, mode switching, held summons, a matrix change made as a data edit; and the end-to-end exit check with a fake-input driver and test windows.

## Matrix format version 2: intents for controls (proposed by tick-tock-controls, in review)

Branch `control-intents`. `when: control` matches only while a control is open in the pie's place (rule 2.7); the `rotate` event (a two-finger twist); the `turn`, `twist` and `jump` intents. Rows: the wheel and a touchpad's two-finger scroll turn an open control, two fingers twist it on a touchpad or a touch screen, Up and Down raise and lower it, Page Up and Page Down jump (guesses, `docs/matrix-data.md`). `PieInputArea` reads the controller's `controlActive`, sends turn, twist and jump only to a controller that has them (tick-tock-controls' `ControlHost`), routes `RotateNativeGesture` and two touch points as twists, and two touch points' pinch as zoom (the touch screen row already bound it). The fake-input driver gains `scroll` and touch commands. Tests: `core.router` (`controlsTurn`); tick-tock-controls' end-to-end test drives the wheel, keys and touch twist through it.

Open points it adds: keys on a control (Up raises, Page Up jumps up; guesses); a two-finger scroll turns like the wheel (interpretation); two fingers on a touch screen drop the stroke the first one began (interpretation); the touchpad twist's sign and units need a real touchpad.

## The four-finger pinch out opens the widget overlay (rule 5.7; in review)

Branch `overlay-pinch` (on top of `fake-input-keydown`). The matrix's `overlay` intent (format 3, touchpad row, `gesture pinch-out-4`) as a declarative KWin script, `src/host/overlaygesture` (installed as `tick-tock-overlay-gesture`, off by default): KWin's `PinchGestureHandler` (Plasma 6.4 and later), four fingers expanding, calls the Table's overlay router in plasmashell, `org.kde.plasmashell` `/org/ticktock/Table/Overlay` `org.ticktock.Table.Overlay.Summon("")` (a tap on the screen in use; tick-tock-table's `docs/status.md`, Interfaces). No compiled plugin.

- **Test** (`tick-tock-input.e2e.overlay-gesture`): KWin's fake-input protocol has no touchpad gestures, so a stand-in. In a headless nested KWin, the script's own `main.qml` loads as a component under a test `main.qml` that adds a Meta+F12 `ShortcutHandler` calling the same `summon()`; `ticktock-overlay-standin` owns `org.kde.plasmashell` and logs the call, which must be exactly `Summon("")`. Passes in the lab on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04).
- **Linux machine checklist**: a real four-finger pinch out on a touchpad opens the overlay on the screen in use, and a second one closes it; KWin's own four-finger gestures still work; a four-finger pinch in does nothing.

## Fake input: keydown and keyup (in review)

Branch `fake-input-keydown`. `ticktock-fake-input` gains `keydown K` and `keyup K`, so end-to-end tests can hold a chord such as Meta+Space (asked for by the Timepiece and the Table, which carry TEMPORARY copies of the driver until this merges; tick-tock-shell's Follow-ups). The first test now taps Meta as `keydown 125`, a pause, `keyup 125`. Passes in the lab on Plasma 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04).

## Next

- Merge the M1 pull requests here and in tick-tock-pie-engine; tick-tock-shell moves the pins.
- M3: the remaining work on the five rows (pen and touch screen on real hardware, the three-finger press, KWin's touchpad gestures).

## Open points

1. **Arrow keys**: Right and Down step clockwise, Left and Up counterclockwise (guess; the matrix says only "step around the ring").
2. **Meta at the focused item** (keyboard row): opens at the pointer for now (placeholder).
3. **Pen barrel button "cancels"**: read as back a level, then close (interpretation, as the case study notes).
4. **Quick-select modifiers**: every Ctrl, Alt and Meta combination is offered to the open pie (which modifier carries what is a matrix open point).
5. **Press and hold** on a touch screen: 500 ms and 12 px (placeholder; no document sets them). **Pinch**: 12% of pinch per zoom notch (placeholder, after the motion studies' 12% notch).
6. **Mouse and touchpad** cannot be told apart by a Wayland client: Qt reports some pointers as touchpads (KWin's fake pointer among them). Both rows use node chains with the same bindings here, so the pie behaves the same, but per-device tuning (case study p. 31) will need another source, such as KWin's input device list.
7. **Who owns Meta in a full Tick-Tock session** (see tick-tock-pie-engine, open point 9).
8. **The first-test app's window order** is most recently used first (placeholder; the window pie's order belongs to tick-tock-windows).
9. **Check first** items from the README (a global three-finger press; reassigning KWin's touchpad gestures) are not started; they need real hardware.

13. **A held pinch** (rule 5.7: held, the overlay opens on every screen) is not told apart from a tap: KWin reports a pinch once it completes. Press and Release on the router could carry it if a hold is defined for a pinch (design question).

## Interface needs

- The matrix data is now a shared interface (format version 1). Changes to its format come here as pull requests, reviewed by tick-tock-shell; changes to rows follow the matrix document.
- For tick-tock-shell: the Tick-Tock session enables the KWin script `tick-tock-overlay-gesture` (`[Plugins] tick-tock-overlay-gestureEnabled=true` in kwinrc, or KWin's scripting D-Bus); it is off by default so installing it does not change a plain Plasma session.
- From tick-tock-table: `org.ticktock.Table.Overlay.Summon(output)` on plasmashell's connection, as documented there.
- From tick-tock-pie-engine: `PieController`'s invokable methods (`pointerMoved`, `pointerPressed`, `pointerReleased`, `step`, `select`, `back`, `zoomBy`, `quickSelect`) and its `mode` and `open` properties, used by name.
