# The device and input matrix as data

**Shared interface, owned by tick-tock-input.** The device and input matrix (design document: `tick-tock-shell/docs/design/device-input-matrix.md`, revision 95) says, for every device and input, which pie mode it uses and how it summons, aims, selects and goes back. This project keeps the matrix's rows as data, so a change to the matrix is an edit to a data file, not to code (README, "Done when"). Changes to the format go through a pull request reviewed by tick-tock-shell. Changes to the *rows* follow the design document: the data never settles a design question on its own.

Format version: **7** (`when: list` and `scroll-list`: each input's scroll gesture over a list). Version 1 to 6 documents are still read. Code: `src/core/input.h` (`readMatrix`, `InputRouter`). Data: `data/desktop-release1.json`, the five desktop rows of release 1 (mouse, touchpad, keyboard only, pen, touch screen; plan section 2). The controller row is release 2: release 1 leaves room for it in the format (version 3) without building it (plan sections 4 and 9). A **release 2 draft** of it, `data/controller-release2-draft.json`, holds what an open control needs (the left stick, the right trigger, the D-pad, B) and, on an open pie, the D-pad, A, B and the triggers (zoom, or the right trigger's pull on an aimed pull slice). No release 1 host loads it; tests and tick-tock-controls add it explicitly (`Matrix::addRows`, `PieInputArea.extraMatrixPaths`). Its summons and stick on a pie are still to come.

| Version | Adds | Read by |
|---|---|---|
| 1 | The five desktop rows of release 1 | every reader |
| 2 | `when: control`; the `rotate` event; `turn`, `twist`, `jump` | readers of 2 and later |
| 3 | The `stick`, `trigger` and `gesture` events; `aim` from a stick, `pull`, `step2`, `overlay` (the controller row itself is a release 2 draft in its own file) | readers of 3 and later |
| 4 | A row's `hold` timing; `when: pull-slice`; `zoom` from a trigger | readers of 4 and later |
| 5 | `when: timepiece`: zoom on the bare Timepiece with no pie open | readers of 5 and later |
| 6 | `summon-menu-bar`: Alt tapped alone opens the focused app's menu bar as a pie | readers of 6 and later |
| 7 | `when: list`, `scroll-list` with `unit`, the `drag` event: scrolling a list | readers of 7 and later |

A reader refuses a newer version than its own, so an older build fails with "unsupported matrix version" instead of misreading new names.

## How it is used

The host turns each device event into a raw event (`RawEvent`: the input it came from, an event and a control), and the `InputRouter` looks it up in the row for that input. The first binding that matches gives the intent the engine receives (summon, aim, press, release, step, select, back, zoom, quick-select), or the control open in the pie's place (turn, twist, jump, aim, pull, step2), or the shell (overlay; the menu-bar pie, version 6), or, with no pie open, the bare Timepiece (zoom; version 5). Input no binding matches is dropped while a pie is open (rule 1.11).

**Active input and mode.** A binding marked `"activates": true` makes its row the active input. When the active row changes, the router first emits a mode change, so the pie switches between node chain and child ring the moment the input changes (rule 1.9; artbook p. 19). Keys such as Esc, Enter or a quick-select do not activate the keyboard row, so pressing Esc while using the mouse keeps the node chain; stepping with the arrow keys does. A pointer report at the position the pointer already had is not motion and is dropped: Qt Quick re-sends hover events at a still pointer whenever the scene changes under it (every aimed slice redraws), and the pie opens where the pointer is, so otherwise the keyboard's aim and mode would be lost after every arrow key.

**Held summons.** A summon made by a press (right button, barrel, press and hold) remembers that press; its release goes to the engine as a pointer release, so a one-stroke choice works and a release in the hub leaves the pie open. A later right-click is Back.

## The document

```json
{
  "format": "org.ticktock.input-matrix",
  "version": 7,
  "device": "desktop",
  "release": 1,
  "source": "where the rows come from",
  "rows": [
    {
      "input": "mouse",
      "mode": "node-chain",
      "modeIsGuess": false,
      "source": "Desktop · Mouse",
      "bindings": [
        { "event": "press", "control": "right", "when": "closed", "intent": "summon-context", "activates": true, "note": "Right-click" }
      ]
    }
  ]
}
```

| Field | Meaning |
|---|---|
| `input` | The row: `mouse`, `touchpad`, `keyboard`, `pen`, `touch-screen`; `controller` in the release 2 draft. Raw events name the row they come from. |
| `mode` | `node-chain` or `child-ring`. `modeIsGuess` marks a mode the matrix itself calls a guess (the desktop touch screen). |
| `hold` | Version 4, on rows with a press and hold: `{ "ms": 500, "tolerance": 12, "isGuess": true, "note": "..." }`, how long a press must stay put and how far (logical pixels; 0 for buttons) it may move meanwhile. `isGuess` marks values the design documents do not give. Hosts read it (`Matrix::holdTiming`, `PieInputArea.holdTiming(input)`) instead of hard-coding a hold; `PieInputArea` times the touch screen's press and hold with it. |
| `bindings[].event` | `move`, `press`, `release`, `key` (a key or combination), `key-tap` (a modifier tapped alone, such as Meta, which KWin delivers), `scroll`, `pinch`, `rotate` (a two-finger twist: `amount` in degrees, clockwise positive; version 2), `hold` (press and hold). Version 3: `stick` (a gamepad stick: `x` from -1 left to 1 right, `y` from -1 up to 1 down, inside the dead zone 0 and 0), `trigger` (an analog trigger: `amount` from 0, let go, to 1), `gesture` (a gesture the compositor recognises, such as `pinch-out-4`). Version 7: `drag` (a press moved past the hold tolerance, `amount` the pixels down the screen; no host routes it yet: lists keep their own drag handling, and the rows document it). |
| `bindings[].control` | The button (`left`, `right`, `tip`, `barrel`; on a controller `A`, `B`, `X`, `Y`, `DpadUp`, `DpadDown`, `DpadLeft`, `DpadRight`, ...), the stick or trigger (`left`, `right`), the gesture (`pinch-out-4`), key or combination as Qt writes it (`Esc`, `Shift+F10`, `Ctrl+X`), or a modifier held while scrolling (`Ctrl`). Empty matches any. `Ctrl+*`, `Alt+*` and `Meta+*` match any combination with that modifier. |
| `bindings[].when` | `open`, `closed` or `any` (default): whether a pie must be open. `control` (version 2): only while a control is open in the pie's place (rule 2.7), such as the dial or the reel; `open` matches then too, so put `control` bindings first. `pull-slice` (version 4): only while a pie is open and its aimed slice is a pull slice (rule 2.14; the controller says so through a `pullAimed` property, tick-tock-controls' `ControlHost`); `open` matches then too. `list` (version 7): only while no pie is open and the input is over a scrollable list (the host says so: `PieState::overList`, `PieInputArea.overList`); `closed` matches then too. `timepiece` (version 5): only while no pie is open and the input is over the bare Timepiece (the host says so: `PieState::onTimepiece`, `PieInputArea.onTimepiece`); `closed` matches then too, so put `timepiece` bindings before `closed` ones for the same input. Over any other surface such input stays that surface's. `PieInputArea` gives a zoom here as `timepieceZoomRequested(delta)`, not to the pie. |
| `bindings[].intent` | `summon-home`, `summon-context`, `aim`, `press`, `release`, `step`, `select`, `back`, `zoom`, `quick-select`, `turn` (turn an open control by the event's scroll notches), `twist` (by its degrees), `jump` (a large step of an open control, `delta` +1 or -1), or `ignore` (hold it without acting). Version 3: `aim` from a `stick` event gives a direction instead of a point (`angle` 0 to 360 degrees clockwise from 12, and a tilt 0 to 1; the color wheel's hue and saturation); `pull` (an analog trigger's `amount`, 0 to 1: pull past the rim); `step2` (a step on an open control's second axis, `delta` +1 or -1: the hub pad; a control with one axis takes it as a step); `overlay` (open or close the widget overlay on the screen in use, rule 5.7, whether a pie is open or not). Version 7: `scroll-list` (scroll the list under the input; needs `unit`: `rows`, `pixels`, `pages` or `ends`, and takes `delta` for a fixed amount; `PieInputArea` gives it as `listScrollRequested(amount, unit)`). Version 6: `summon-menu-bar` (open the focused app's menu bar as a pie at the pointer, rule 2.36; `PieInputArea` gives it as `menuBarRequested(x, y)`). Turn, twist, jump, aim from a stick, pull and step2 reach only a controller that has them (tick-tock-controls' `ControlHost`), except that a controller without `step2` gets a step. |
| `bindings[].delta` | For `step`, `zoom`, `jump` and `step2`: a fixed amount. Without it, zoom from a scroll counts whole wheel notches (fractions from a high-resolution wheel or a touchpad add up; a change of direction starts over), and zoom from a pinch takes its sign. |
| `bindings[].activates` | Using this binding makes its row the active input. |
| `bindings[].note` | What the matrix says, or `GUESS:`, `PLACEHOLDER:` or `interpretation` when the data fills a gap. |

Versions: a newer `version` is refused. Within a version, unknown keys are ignored (such as the draft's `draft` note).

## Gaps filled in the data (open points)

These are marked in `desktop-release1.json` and listed in `docs/status.md`:

- **Arrow keys:** Right and Down step clockwise, Left and Up counterclockwise (guess; the matrix says only "arrow keys step around the ring").
- **Keys on an open control:** Up raises and Down lowers the value; Right raises and Left lowers the second axis (`step2`, version 3; a one-axis control steps); Page Up raises by a jump, Page Down lowers (guesses; the plate says only "arrow keys step; Page Up and Page Down jump").
- **Hold timing** (version 4): the touch screen's press and hold is 500 ms within 12 px (guesses: the matrix names press and hold but gives no time or movement). The controller's hold is 2 s (given: hold Guide or Menu for 2 s). The pen row has no press and hold in the matrix (its context trigger is the barrel button), so it has no timing; a host that times a pen hold anyway (tick-tock-context-pies' title bar hook) is outside the matrix (open point).
- **The trigger on an open pie** (release 2 draft, version 4): with a pull slice aimed, the right trigger pulls it past the rim; otherwise the triggers zoom, the right one in and the left one out, a notch each time one passes half its travel (INTERPRETATION for the artbook: rule 1.15 gives the triggers zoom, the motion studies' gamepad row gives the trigger the pull; asked by tick-tock-controls, its open point 22; the half-travel threshold is a placeholder). The left trigger zooms over an open control too, as Ctrl and the wheel do.
- **Controller on an open control** (release 2 draft): the left stick aims, the right trigger pulls, D-pad up and down step (up raises), left and right step the second axis (right raises), B goes back (D-pad directions are guesses; rule 2.10 says left and right step one tick). On an open pie the D-pad steps as the arrow keys do (guess), A selects, B goes back. Over a control the right trigger pulls instead of zooming (interpretation of rule 1.15). The stick's dead zone (15%) is a placeholder in `PieInputArea`.
- **The four-finger pinch out** (version 3) is recognised by KWin, not by the router: the KWin script `src/host/overlaygesture` binds it, and the touchpad row's `gesture` line documents that binding. Changing it is a data edit and a script edit, an exception to "a matrix change is a data edit" (open point).
- **Two-finger scroll on a touchpad** turns an open control like the wheel (interpretation; the plates name the wheel, one finger and a twist).
- **Two fingers on a touch screen**: the stroke the first finger began is dropped, not released, so it chooses nothing; an open control's own drag ends (interpretation).
- **Meta at the focused item** (keyboard row): the pie opens at the pointer until the focus position is known (placeholder).
- **Pen barrel button** "cancels": read as rule 1.12's right-click action, back a level and then close (interpretation, as the case study notes).
- **Home from the clock:** clicking or tapping the clock opens home, but no row binds it: the Timepiece handles that click itself (the maintainer's decision of 1 December 2026). The `key-tap Meta` lines of the pointer rows say so in their notes; Meta itself comes from the keyboard.
- **Alt tapped alone** (version 6, rule 2.36): the keyboard row's `key-tap Alt` with no pie open opens the menu-bar pie at the pointer; it switches no mode. In a Tick-Tock session KWin sees the tap first: the KWin script `src/host/menubaralt` (`tick-tock-menubar-alt`, off by default) calls tick-tock-context-pies' `org.ticktock.ContextPies.ShowMenuBar(window, x, y)`, only when the active window exports a menu bar (KWin's `hasApplicationMenu`); otherwise Alt stays the app's. As with the four-finger pinch, changing it is a data edit and a script edit. The app sees the Alt tap as well (open point).
- **Scrolling a list** (version 7; the maintainer's decision of 1 December 2026, "use the scroll gesture available to each input"; asked by tick-tock-notifications for recall): with no pie open, over a list, the wheel moves a row per notch (fractions add up), a two-finger scroll moves by its pixels, Up and Down a row, Page Up and Page Down a page, Home and End to the newest and the oldest, and dragging (mouse, touchpad, pen tip, one finger) by its pixels. Release 2 draft: the D-pad a row. The rows are screen-natural (Up and a wheel turned up go toward the top of the screen: negative). The host says which way the list's older entries lie (`PieState::listOlderUp`, `PieInputArea.listOlderUp`); the router flips the sign so that positive always goes toward older entries, except for `ends` (-1 the newest, +1 the oldest). A scroll that carries pixels scrolls by them whichever row it came in on, since a Wayland client cannot tell a touchpad from a mouse. Ctrl and the wheel over a list are ignored (no zoom there). Drags are the list's own drag handler, so taps reach its rows; `PieInputArea` over a list takes no presses, touches or hover, and keys and scrolls it has no binding for go on to the list (Esc closes recall there). Open: the controller's stick needs a repeat rate (release 2).
- **Global shortcuts outside the matrix:** Meta+Tab opens the window overview (rule 5.15; the maintainer's decision of 1 December 2026). It is tick-tock-windows' global shortcut "Tick-Tock Window Overview", not pie input, so no row routes it, and KWin takes it before an open pie sees it as a quick-select. Stock Plasma also gives Meta+Tab to KWin's "Walk Through Windows" (registered first, so it would open the Alt+Tab deck) and to plasmashell's "Walk through activities"; the Tick-Tock session frees both in the user's kglobalshortcutsrc (tick-tock-shell).
- **Quick-selects:** any Ctrl, Alt or Meta combination is offered to the open pie's slices; which modifier carries what is an open point of the matrix.
- **Ctrl and =** zooms in like Ctrl and plus (interpretation: plus needs Shift on many layouts).
- **Zoom on the bare Timepiece** (version 5; the maintainer's decision of 1 December 2026, which extends rule 1.15 beyond an open pie): Ctrl and the wheel (mouse), a pinch (touchpad, touch screen), and Ctrl with plus, = or minus while the Timepiece has the keyboard focus. The pen has no zoom in release 1, neither on a pie nor on the clock (the maintainer's decision of 1 December 2026). How far one notch grows the clock, and its limits, are the Timepiece's.
- **Mouse and touchpad** cannot be told apart by a Wayland client (both arrive as the same pointer); the host reports pointer input as `mouse` unless the event carries a touchpad gesture. Both rows use node chains, so the pie behaves the same.

## Changes

| Version | Date | Change |
|---|---|---|
| 1 | 2026-11-29 | First version (milestone M1): the five desktop rows of release 1. |
| 2 | 2026-11-29 | Controls (milestone M3, proposed by tick-tock-controls): `when: control`; the `rotate` event; the `turn`, `twist` and `jump` intents. Rows: the wheel and a touchpad's two-finger scroll turn an open control; two fingers twist it on a touchpad or touch screen; Up and Down raise and lower it, Page Up and Page Down jump (guesses). A version 1 reader refuses version 2 instead of failing on the new names. |
| 3 | 2026-11-30 | Controls' stick, trigger and second axis (proposed by tick-tock-controls) and the overlay gesture (rule 5.7, for tick-tock-table): the `stick`, `trigger` and `gesture` events; `aim` from a stick, `pull`, `step2` and `overlay`. Rows: Right and Left on an open control send `step2` instead of `step`; the touchpad's four-finger pinch out is `overlay`. A release 2 draft of the controller row in its own file, `controller-release2-draft.json` (the left stick aims and the right trigger pulls an open control, the D-pad steps, A selects, B goes back). |
| 4 | 2026-11-30 | Hold timing and the trigger on a pie (asked by the integration session for tick-tock-context-pies, the Timepiece and tick-tock-controls): a row's `hold` (`ms`, `tolerance`, `isGuess`, `note`); `when: pull-slice`; `zoom` from a trigger acts once per press. Rows: the touch screen's hold, 500 ms within 12 px (guesses). Release 2 draft: the controller's 2 s hold; on an open pie the right trigger pulls an aimed pull slice and otherwise zooms in, the left trigger zooms out (interpretation). A version 3 reader refuses version 4, since it would not know `pull-slice`. |
| 5 | 2026-12-01 | Zoom on the bare Timepiece (the maintainer's decision, for the Timepiece, asked by the integration session): `when: timepiece`. Rows: with no pie open and the input over the Timepiece, Ctrl and the wheel (mouse), a pinch (touchpad, touch screen) and Ctrl with plus, = or minus (keyboard) zoom the clock; the pen has none. `PieState::onTimepiece`, `PieInputArea.onTimepiece` and `timepieceZoomRequested(delta)`. |
| 6 | 2026-12-01 | The menu-bar pie (the maintainer's decision 38, for tick-tock-context-pies): the `summon-menu-bar` intent. Rows: the keyboard's Alt tapped alone with no pie open. `IntentKind::SummonMenuBar`, `PieInputArea.menuBarRequested(x, y)`; the KWin script `tick-tock-menubar-alt`. A version 5 reader refuses version 6, since it would not know the intent. |
| 7 | 2026-12-01 | Scrolling a list (the maintainer's decision on notifications' open point 26, asked by tick-tock-notifications for recall): `when: list`, the `scroll-list` intent with `unit`, the `drag` event. Rows: the wheel, two-finger scroll, Up, Down, Page Up, Page Down, Home, End and the drags of every desktop row; the draft controller's D-pad. `PieState::overList` and `listOlderUp`, `RawEvent::pixels`; `PieInputArea.overList`, `listOlderUp` and `listScrollRequested(amount, unit)`. With no pie open, `PieInputArea` lets keys and scrolls it has no binding for go on. A version 6 reader refuses version 7. |
