# The device and input matrix as data

**Shared interface, owned by tick-tock-input.** The device and input matrix (design document: `tick-tock-shell/docs/design/device-input-matrix.md`, revision 95) says, for every device and input, which pie mode it uses and how it summons, aims, selects and goes back. This project keeps the matrix's rows as data, so a change to the matrix is an edit to a data file, not to code (README, "Done when"). Changes to the format go through a pull request reviewed by tick-tock-shell. Changes to the *rows* follow the design document: the data never settles a design question on its own.

Format version: **16** (the gesture vocabulary: shared timings, gesture names, and a PC handheld beside the desktop). Version 1 to 15 documents are still read. Code: `src/core/input.h` (`readMatrix`, `InputRouter`), `src/core/gesturevalues.h`, `src/core/installedmatrix.h` and `src/core/handheld.h`. Data: `data/desktop-release1.json`, the five desktop rows of release 1 (mouse, touchpad, keyboard only, pen, touch screen; plan section 2). The controller row is release 2: release 1 leaves room for it in the format (version 3) without building it (plan sections 4 and 9). A **release 2 draft** of it, `data/controller-release2-draft.json`, holds what an open control needs (the left stick, the right trigger, the D-pad, B) and, on an open pie, the D-pad, A, B and the triggers (zoom, or the right trigger's pull on an aimed pull slice). No release 1 host loads it; tests and tick-tock-controls add it explicitly (`Matrix::addRows`, `PieInputArea.extraMatrixPaths`). Its summons and stick on a pie are still to come.

| Version | Adds | Read by |
|---|---|---|
| 1 | The five desktop rows of release 1 | every reader |
| 2 | `when: control`; the `rotate` event; `turn`, `twist`, `jump` | readers of 2 and later |
| 3 | The `stick`, `trigger` and `gesture` events; `aim` from a stick, `pull`, `step2`, `overlay` (the controller row itself is a release 2 draft in its own file) | readers of 3 and later |
| 4 | A row's `hold` timing; `when: pull-slice`; `zoom` from a trigger | readers of 4 and later |
| 5 | `when: timepiece`: zoom on the bare Timepiece with no pie open | readers of 5 and later |
| 6 | `summon-menu-bar`: Alt tapped alone opens the focused app's menu bar as a pie | readers of 6 and later |
| 7 | `when: list`, `scroll-list` with `unit`, the `drag` event: scrolling a list | readers of 7 and later |
| 8 | the `key-release` event; a `select` on a release counts only for a press made with the pie open | readers of 8 and later |
| 9 | the `item-context` intent | readers of 9 and later |
| 10 | `zoom` with `when: list` | readers of 10 and later |
| 11 | the `dismiss` intent | readers of 11 and later |
| 12 | the `summon-status` intent | readers of 12 and later |
| 13 | the `step-stop` intent | readers of 13 and later |
| 14 | the `primary` intent | readers of 14 and later |
| 15 | the `secondary` intent | readers of 15 and later |
| 16 | `timings`, `gestures` and `devices`; a row's `hold` may name a shared `timing` | readers of 16 and later |

A reader refuses a newer version than its own, so an older build fails with "unsupported matrix version" instead of misreading new names.

## How it is used

The host turns each device event into a raw event (`RawEvent`: the input it came from, an event and a control), and the `InputRouter` looks it up in the row for that input. The first binding that matches gives the intent the engine receives (summon, aim, press, release, step, select, back, zoom, quick-select), or the control open in the pie's place (turn, twist, jump, aim, pull, step2), or the shell (overlay; the menu-bar pie, version 6), or, with no pie open, the bare Timepiece (zoom; version 5). Input no binding matches is dropped while a pie is open (rule 1.11).

**Active input and mode.** A binding marked `"activates": true` makes its row the active input. When the active row changes, the router first emits a mode change, so the pie switches between node chain and child ring the moment the input changes (rule 1.9; artbook p. 19). Keys such as Esc, Enter or a quick-select do not activate the keyboard row, so pressing Esc while using the mouse keeps the node chain; stepping with the arrow keys does. A pointer report at the position the pointer already had is not motion and is dropped: Qt Quick re-sends hover events at a still pointer whenever the scene changes under it (every aimed slice redraws), and the pie opens where the pointer is, so otherwise the keyboard's aim and mode would be lost after every arrow key.

**Held summons.** A summon made by a press (right button, barrel, press and hold) remembers that press; its release goes to the engine as a pointer release, so a one-stroke choice works and a release in the hub leaves the pie open. A later right-click is Back.

## Shared timings

The gesture vocabulary (design document: `tick-tock-shell/docs/design/gesture-vocabulary.md`, approved 30 December 2026) has one table of timings and distances for the whole shell. The matrix file's `timings` section is their home. No component keeps a copy of its own: it reads them by name, with no `PieInputArea` and no open pie.

| `timings` entry | Value | Name in C++ and QML | Meaning | Guess |
|---|---|---|---|---|
| `press-hold` | 500 ms, 12 px | `pressHoldMs`, `pressHoldDistance` | Press and hold, for every pointer, pen and finger; past the distance a press is a stroke | yes |
| `timepiece-move-hold` | 600 ms | `timepieceMoveHoldMs` | Hold to move The Timepiece | |
| `list-hold` | 500 ms | `listHoldMs` | Hold a slice for its list (Wi-Fi, Bluetooth, Night light) | yes |
| `overlay-hold` | 500 ms | `overlayHoldMs` | Meta+Space held: the overlay on every screen | yes |
| `controller-hold` | 2000 ms | `controllerHoldMs` | Hold Guide, Menu, or View with Menu | |
| `overlay-spread-hold` | 2000 ms | `overlaySpreadHoldMs` | This much longer: the overlay to every screen, where its summon is already a hold | |
| `flick` | 600 px/s | `flickSpeed` | A stroke let go at least this fast is a flick | yes |
| `pinch-notch` | 12% | `pinchNotch` (0.12) | One zoom notch | |
| `twist-or-zoom` | 8° or 6% | `twistLock`, `zoomLock` (0.06) | Over a control, two fingers are a twist or a zoom, whichever comes first | yes |
| `stick-center` | 15% | `stickCenter` (0.15) | A stick tilted less counts as centered | yes |
| `trigger-press` | 50% | `triggerPress` (0.5) | A trigger counts as pressed past this much | yes |

"Guess" is the vocabulary's own *guess* mark: no design document gives the value. The maintainer's approval settled the hold times; the others stay placeholders until a real device checks them. Distances are logical pixels.

**In QML**, the `GestureValues` singleton of `org.ticktock.input`:

```qml
import QtQuick
import org.ticktock.input

MouseArea {
    pressAndHoldInterval: GestureValues.pressHoldMs
    onPressAndHold: openContext()
}
```

**In C++**, `gestureValues()` of `TickTock::InputCore` (Qt Core only):

```cpp
#include <gesturevalues.h>

m_timer.setInterval(ticktock::input::gestureValues().pressHoldMs);
```

`isGuess("press-hold")` answers in both. The values come from the installed matrix, or from the file `TICKTOCK_INPUT_MATRIX` names, read once per process. With no readable matrix they are the same numbers, built in (`GestureValues` in `gesturevalues.h`); a test keeps the two equal. An entry left out of `timings` keeps its built-in value and guess mark. A `PieInputArea` uses the values of the matrix it loaded (`matrixPath`).

A document before version 16 has no `timings`: it gets the built-in values, with its touch screen row's `hold` as `press-hold`.

A hold is judged by the events' own times, not by when a timer fires (the vocabulary's rule 5). A component that times a hold itself compares the timestamps of its press and its release, and lets a timer only act while the press is still down.

## Gestures

The `gestures` section lists the vocabulary's 17 names, the row events that carry each and the timings it uses. It describes the rows; the router does not read it. Use these names in code, data and documents.

| Name | Row events | Name | Row events |
|---|---|---|---|
| `press` | `press`, `key` | `pinch` | `pinch` |
| `release` | `release`, `key-release` | `twist` | `rotate` |
| `move` | `move` | `point` | `stick` |
| `tap` | none: a press and its release | `pull` | `trigger` |
| `hold` | `hold` | `modifier-tap` | `key-tap` |
| `stroke` | none: a press, moves and a release | `chord` | `key` |
| `flick` | none: movement alone never chooses | `dwell` | reserved |
| `drag` | `drag` | `switch` | reserved |
| `scroll` | `scroll` | | |

`dwell` and `switch` are reserved: they have no events, and a binding that names one is refused. The `gesture` row event is a gesture KWin recognises itself (the vocabulary's rule 6), not a name of its own. Nothing recognises a flick yet: only its speed is shared.

## Devices

`rows` belongs to the document's `device`, the desktop. `devices` holds the other devices' rows, each written as its differences from the desktop:

- An input listed there replaces the desktop's row for that input. Left out, its `bindings` and `hold` stay the desktop's.
- An input not listed keeps the desktop's row.

There is one, `pc-handheld`. The device matrix gives a handheld child rings by touch and on its trackpads, and on its controller (in the controller draft). A mouse, a keyboard or a pen connected to it behaves as on a desktop.

**What decides the device** (`rowsDevice()`, `src/core/installedmatrix.h`): the environment variable `TICKTOCK_INPUT_DEVICE`.

| `TICKTOCK_INPUT_DEVICE` | Rows |
|---|---|
| unset | as `auto` (`DefaultRowsDevice`) |
| `desktop` | the desktop's |
| `pc-handheld` | the handheld's |
| `auto` | the handheld's on a PC handheld, the desktop's elsewhere |

Whether the machine is a PC handheld is a separate question, `isHandheld()` in `src/core/handheld.h`. It looks up the machine's DMI names in a small table: Valve Jupiter and Galileo, the Steam Deck LCD and OLED. The keyboard rule uses the same table (`docs/onscreen-keyboard.md`). For tests, `TICKTOCK_HANDHELD=1` or `0` forces the answer and `TICKTOCK_DMI_DIR` reads the names from another folder. In QML, `ModuleInfo.handheld` is that answer and `ModuleInfo.device` is the device whose rows are in use.

**On a PC handheld the handheld's rows are on by default**, since 2026-12-31; `TICKTOCK_INPUT_DEVICE=desktop` turns them off. Everywhere else the desktop's apply, as before.

**The mode follows the input, pie by pie.** A surface opens its pie in the mode of `modeFor(input)` for the input that asked. Where it does not know the input, it opens a node chain, and the first finger, mouse, pen or touchpad that touches the pie says its own mode, before its first submenu. When another input takes over an open pie, the change shows at the next submenu or zoom. On a desktop all four rows have the same mode, so nothing is said.

**Open points**

- **Trackpads.** A Wayland client sees a handheld's trackpad as a mouse, whose row stays a node chain. The handheld's `touchpad` row applies only to what Qt reports as a touchpad.
- **The controller's summons** (hold Guide or Menu, or View with Menu) are still not rows: nothing reads a controller yet.

## The document

```json
{
  "format": "org.ticktock.input-matrix",
  "version": 16,
  "device": "desktop",
  "release": 1,
  "source": "where the rows come from",
  "timings": {
    "press-hold": { "ms": 500, "px": 12, "isGuess": true, "note": "..." }
  },
  "gestures": [
    { "name": "hold", "events": ["hold"], "timings": ["press-hold"], "note": "..." }
  ],
  "devices": [
    { "device": "pc-handheld", "rows": [{ "input": "touch-screen", "mode": "child-ring" }] }
  ],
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
| `timings` | Version 16. The shared timings, by the names under "Shared timings". Each has the fields its entry needs (`ms`, `px`, `pxPerSecond`, `percent`, `degrees`), and may have `isGuess` and a `note`. An unknown name, a missing field or a value out of range is refused. |
| `gestures[]` | Version 16. `name`, `events`, `timings`, `reserved`, `note` (see "Gestures"). |
| `devices[]` | Version 16. `device` and its `rows` (see "Devices"). |
| `input` | The row: `mouse`, `touchpad`, `keyboard`, `pen`, `touch-screen`; `controller` in the release 2 draft. Raw events name the row they come from. |
| `mode` | `node-chain` or `child-ring`. `modeIsGuess` marks a mode the matrix itself calls a guess (the desktop touch screen). |
| `hold` | Version 4, on rows with a press and hold: `{ "ms": 500, "tolerance": 12, "isGuess": true, "note": "..." }`, how long a press must stay put and how far (logical pixels; 0 for buttons) it may move meanwhile. `isGuess` marks values the design documents do not give. Hosts read it (`Matrix::holdTiming`, `PieInputArea.holdTiming(input)`) instead of hard-coding a hold; `PieInputArea` times the touch screen's press and hold with it. Version 16: `"timing": "press-hold"` or `"controller-hold"` names a shared timing, and then that value counts. The `ms` and `tolerance` beside it are copies for a program that reads the JSON itself; a test keeps them equal. |
| `bindings[].event` | `move`, `press`, `release`, `key` (a key or combination), `key-tap` (a modifier tapped alone, such as Meta, which KWin delivers), `scroll`, `pinch`, `rotate` (a two-finger twist: `amount` in degrees, clockwise positive; version 2), `hold` (press and hold). Version 3: `stick` (a gamepad stick: `x` from -1 left to 1 right, `y` from -1 up to 1 down, inside the dead zone 0 and 0), `trigger` (an analog trigger: `amount` from 0, let go, to 1), `gesture` (a gesture the compositor recognises, such as `pinch-out-4`). Version 8: `key-release` (a key let go; `PieInputArea` sends it for every key but auto-repeats). Version 7: `drag` (a press moved past the hold tolerance, `amount` the pixels down the screen; no host routes it yet: lists keep their own drag handling, and the rows document it). |
| `bindings[].control` | The button (`left`, `right`, `tip`, `barrel`; on a controller `A`, `B`, `X`, `Y`, `DpadUp`, `DpadDown`, `DpadLeft`, `DpadRight`, ...), the stick or trigger (`left`, `right`), the gesture (`pinch-out-4`), key or combination as Qt writes it (`Esc`, `Shift+F10`, `Ctrl+X`; `PieInputArea` drops the keypad modifier, so keypad Enter is `Enter`, keypad Up `Up` and keypad plus `+`, and drops Shift from a symbol that takes it to type, so Ctrl with Shift+= on a US layout is `Ctrl++`; letters, digits and named keys keep Shift), or a modifier held while scrolling (`Ctrl`). Empty matches any. `Ctrl+*`, `Alt+*` and `Meta+*` match any combination with that modifier. |
| `bindings[].when` | `open`, `closed` or `any` (default): whether a pie must be open. `control` (version 2): only while a control is open in the pie's place (rule 2.7), such as the dial or the reel; `open` matches then too, so put `control` bindings first. `pull-slice` (version 4): only while a pie is open and its aimed slice is a pull slice (rule 2.14; the controller says so through a `pullAimed` property, tick-tock-controls' `ControlHost`); `open` matches then too. `list` (version 7): only while no pie is open and the input is over a scrollable list (the host says so: `PieState::overList`, `PieInputArea.overList`); `closed` matches then too. `timepiece` (version 5): only while no pie is open and the input is over the bare Timepiece (the host says so: `PieState::onTimepiece`, `PieInputArea.onTimepiece`); `closed` matches then too, so put `timepiece` bindings before `closed` ones for the same input. Over any other surface such input stays that surface's. `PieInputArea` gives a zoom here as `timepieceZoomRequested(delta)`, not to the pie. |
| `bindings[].intent` | `summon-home`, `summon-context`, `aim`, `press`, `release`, `step`, `select`, `back`, `zoom`, `quick-select`, `turn` (turn an open control by the event's scroll notches), `twist` (by its degrees), `jump` (a large step of an open control, `delta` +1 or -1), or `ignore` (hold it without acting). Version 3: `aim` from a `stick` event gives a direction instead of a point (`angle` 0 to 360 degrees clockwise from 12, and a tilt 0 to 1; the color wheel's hue and saturation); `pull` (an analog trigger's `amount`, 0 to 1: pull past the rim); `step2` (a step on an open control's second axis, `delta` +1 or -1: the hub pad; a control with one axis takes it as a step); `overlay` (open or close the widget overlay on the screen in use, rule 5.7, whether a pie is open or not). Version 9: `item-context` (the context trigger on an open pie: the aimed item's context at the pointer, -1, -1 from keys and the controller; `PieInputArea` calls the controller's `itemContext(x, y)` when it has one, which opens the item's context or goes back itself, and otherwise `back()`). Version 11: `dismiss` (close the open pie whole, from any level; `PieInputArea` calls the controller's `dismiss()`, else `back()` until it is closed). Version 12: `summon-status` (open the Timepiece's status pie; `PieInputArea` gives it as `summonRequested("status", x, y, false, mode)`). Version 13: `step-stop` (go to an open control's next or previous stop, `delta` +1 or -1; `PieInputArea` calls the controller's `stepStop(delta)` when it has one, and otherwise does nothing). Version 14: `primary` (run an open control's own main action; `PieInputArea` calls the controller's `primaryAction()` when it has one, and otherwise does nothing). Version 15: `secondary` (run an open control's second action; `secondaryAction()`, in the same way). Version 7: `scroll-list` (scroll the list under the input; needs `unit`: `rows`, `pixels`, `pages` or `ends`, and takes `delta` for a fixed amount; `PieInputArea` gives it as `listScrollRequested(amount, unit)`). Version 6: `summon-menu-bar` (open the focused app's menu bar as a pie at the pointer, rule 2.36; `PieInputArea` gives it as `menuBarRequested(x, y)`). Turn, twist, jump, aim from a stick, pull and step2 reach only a controller that has them (tick-tock-controls' `ControlHost`), except that a controller without `step2` gets a step. |
| `bindings[].delta` | For `step`, `zoom`, `jump` and `step2`: a fixed amount. Without it, zoom from a scroll counts whole wheel notches (fractions from a high-resolution wheel or a touchpad add up; a change of direction starts over), and zoom from a pinch takes its sign. |
| `bindings[].activates` | Using this binding makes its row the active input. |
| `bindings[].note` | What the matrix says, or `GUESS:`, `PLACEHOLDER:` or `interpretation` when the data fills a gap. |

Versions: a newer `version` is refused, and so is a name newer than the document's own version (an event, intent or `when`, a row's `hold`, a `zoom` over a list, `timings`, `gestures` or `devices`), since a reader of that version would refuse it. Within a version, unknown keys are ignored (such as the draft's `draft` note).

## Gaps filled in the data (open points)

These are marked in `desktop-release1.json` and listed in `docs/status.md`:

- **Arrow keys:** Right and Down step clockwise, Left and Up counterclockwise (guess; the matrix says only "arrow keys step around the ring").
- **Keys on an open control:** Up raises and Down lowers the value; Right raises and Left lowers the second axis (`step2`, version 3; a one-axis control steps); Page Up raises by a jump, Page Down lowers (guesses; the plate says only "arrow keys step; Page Up and Page Down jump").
- **Tab on an open control** (version 13; asked by tick-tock-controls for the music control's player pills): Tab goes to the control's next stop and Shift+Tab to the previous one (`step-stop`). A stop is whatever a control lets the keyboard visit in turn; other controls may have some later. A control without stops ignores both, and it is never a step, so no value moves. Either way the pie holds the key and nothing reaches the app below. One stop per press: a held Tab does not repeat. Enter then chooses the stop, through the control's `select()`. Space does not choose it (next point). With a pie and no control open, Tab still does nothing and is held. Qt reports Shift+Tab as a key of its own, Backtab; `PieInputArea` names it `Shift+Tab`. Controller buttons come with release 2.
- **Space on an open control** (version 14; for the music control): Space runs the control's own main action (`primary`), such as play or pause, whatever is aimed; Enter chooses what is aimed. They are two intents because Space as Enter would close a dial and pick on the reel. A control without a main action ignores Space. Either way the pie holds the key, and a held Space acts once. With a pie and no control open, Space stays what it was.
- **Ctrl+Enter on an open control** (version 15; for the music control): Ctrl with Enter, on the main block (`Ctrl+Return`) or the keypad (`Ctrl+Enter`), runs the control's second action (`secondary`), such as opening the player's window. It never counts as Enter's `select` too, whichever key is let go first. A control without a second action ignores it, the pie holds the key, and held it acts once. With a pie and no control open it stays a quick-select (`Ctrl+*`); put the control rows first.
- **Hold timing** (version 4): the touch screen's press and hold is 500 ms within 12 px (the shared `press-hold`; guesses, approved with the gesture vocabulary). `PieInputArea` judges a touch hold by the touch events' own timestamps, not by when its timer fires (SH-C3: on a busy machine a quick tap's lift can be handled after the timer, or a hold's before it); the timer only lets a hold with no pie open summon while the finger is still down, after whatever input was already waiting (so a late timer does not turn a tap into a hold), and a lift that shows a hold the timer missed summons then. A lift outside the 12 px is no hold, also when no move was reported before it. The controller's hold is 2 s (given: hold Guide or Menu for 2 s). The pen row has no press and hold in the matrix (its context trigger is the barrel button), so it has no timing; a host that times a pen hold anyway (tick-tock-context-pies' title bar hook) is outside the matrix (open point).
- **The trigger on an open pie** (release 2 draft, version 4): with a pull slice aimed, the right trigger pulls it past the rim; otherwise the triggers zoom, the right one in and the left one out, a notch each time one passes half its travel (INTERPRETATION for the artbook: rule 1.15 gives the triggers zoom, the motion studies' gamepad row gives the trigger the pull; asked by tick-tock-controls, its open point 22; the half-travel threshold is the shared `trigger-press`, a guess). The left trigger zooms over an open control too, as Ctrl and the wheel do.
- **Controller on an open control** (release 2 draft): the left stick aims, the right trigger pulls, D-pad up and down step (up raises), left and right step the second axis (right raises), B goes back (D-pad directions are guesses; rule 2.10 says left and right step one tick). On an open pie the D-pad steps as the arrow keys do (guess), A selects, B goes back. Over a control the right trigger pulls instead of zooming (interpretation of rule 1.15). The stick's dead zone (15%) is the shared `stick-center`, a guess.
- **The four-finger pinch out** (version 3) is recognised by KWin, not by the router: the KWin script `src/host/overlaygesture` binds it, and the touchpad row's `gesture` line documents that binding. Changing it is a data edit and a script edit, an exception to "a matrix change is a data edit" (open point).
- **Two-finger scroll on a touchpad** turns an open control like the wheel (interpretation; the plates name the wheel, one finger and a twist).
- **Two fingers on a touch screen**: the stroke the first finger began is dropped, not released, so it chooses nothing; an open control's own drag is cancelled too, so it picks nothing (the vocabulary's rule 4).
- **A lost touch** (the vocabulary's rule 4): when the compositor cancels the touch, as KWin does when it takes the fingers for a swipe of its own, the press ends with no gesture and chooses nothing, on a pie, on a control and after a hold that summoned. The controller gets `pointerCancelled()`.
- **Pinch and twist together** (IN-7): over an open control a two-finger gesture (touchpad or touch screen) locks to a twist once it has turned 8 degrees, or to a zoom once it has scaled 6%, whichever comes first, and gives only that until the fingers lift (the shared `twist-or-zoom`, guesses). With no control open, a pinch zooms from the start. Pinch notches count in log scale, 12% each (the shared `pinch-notch`), so growing to twice the size and shrinking to half are as many notches on every path; a new gesture, or a host pinch after a 300 ms pause, starts with no leftover, and half a wheel notch toward one zoom target (pie, clock, list) does not count toward another.
- **The status pie from the keyboard** (version 12; the maintainer's decision of 8 December 2026, TP-15 of the audit): the keyboard row's Meta+Alt+T with no pie open opens the Timepiece's status pie; with a pie open it stays the pie's Meta quick-select. Chosen because it is free: not Meta+Alt+S (Orca, the screen reader), not one of KWin's or Plasma's Meta+Alt defaults (the arrows, K, L, P, S), and not one of home's Meta quick-selects (A, C, F, M, P, S, T, W). In a session the key is a global shortcut that tick-tock-timepiece registers and handles itself, as the Alt tap goes through its KWin script; a changed key there is a data edit and a Timepiece edit.
- **Meta from the keyboard** (the maintainer's decision of 4 December 2026): in release 1 the home pie opens at the pointer, not at the focused item. Tapped with a pie open (home, a search or the widget overlay over it), Meta closes it whole, as Esc pressed until it closes (version 11, `dismiss`; the maintainer's decision of 7 December 2026, HS-18). While a pie is open the session blocks KWin's Meta shortcut, so the pie's surface gets the key itself: `PieInputArea` takes Meta pressed and let go with no other key between as the tap.
- **Pen barrel button** "cancels": read as rule 1.12's right-click action, back a level and then close (interpretation, as the case study notes).
- **Home from the clock:** clicking or tapping the clock opens home, but no row binds it: the Timepiece handles that click itself (the maintainer's decision of 1 December 2026). The `key-tap Meta` lines of the pointer rows say so in their notes; Meta itself comes from the keyboard.
- **Alt tapped alone** (version 6, rule 2.36): the keyboard row's `key-tap Alt` with no pie open opens the menu-bar pie at the pointer; it switches no mode. In a Tick-Tock session KWin sees the tap first: the KWin script `src/host/menubaralt` (`tick-tock-menubar-alt`, off by default) calls tick-tock-context-pies' `org.ticktock.ContextPies.ShowMenuBar(window, x, y)` for any normal window (LW-72: Qt apps keep their menu bars in the window, so KWin's `hasApplicationMenu` is false for them); the host answers false when the window has no menu bar, and Alt stays the app's. With a Tick-Tock pie open (its process owns `org.ticktock.ActivePie`, the engine's one-pie rule) the script calls nothing, so no menu-bar pie opens over it. As with the four-finger pinch, changing it is a data edit and a script edit. The app sees the Alt tap as well (open point).
- **The context trigger on an open pie** (version 9; the maintainer's decision of 2 December 2026, agreed with tick-tock-home-search): over an aimed app slice it opens that app's app-icon pie; everywhere else it goes back a level, then closes (rule 1.12). Esc and the controller's B are always back. The router does not know what is aimed: every row's context trigger on an open pie gives `item-context` (right-click and a two-finger tap as the right button is let go, the pen's barrel, a touch hold lifted without moving, the Menu key and Shift+F10, the draft controller's Menu held 2 s), and the controller decides; one without `itemContext()` goes back, exactly as before. A held summon's own release is unchanged.
- **Right-click on an open control goes back** (the maintainer's decision of 13 December 2026, for tick-tock-controls' A-Z reel): with a control open in the pie's place, the mouse's right-click and the touchpad's two-finger tap, as the right button is let go, give `back`, not `item-context`. The rows sit just ahead of the open-pie rows (first match wins). On a control, the item's context is reached instead through controls' "more" corner orbit (controls#76), and from the keyboard, the pen and touch: the Menu key, Shift+F10, the pen's barrel and a touch hold keep `item-context`. On an open pie with no control, right-click still gives the item's context. This is a data edit with names format 2 already has (`when: control`, `back`), so the format version stays 12. Test: router `rightClickOnAControlGoesBack`.
- **The pie navigation rule** (version 8; the maintainer's rule of 1 December 2026, which overrides anything conflicting): a pie is navigated by summon → aim → activate, or summon → hold the activate input → aim → let go; movement alone never chooses a slice, pull slices excepted. In the input layer movement only ever aims (no row selects on movement, distance, a flick or a direction). Activate per row: mouse left click; touchpad click or tap; pen tip tap; touch tap; keyboard Enter; the draft controller's A. Each row's hold path: mouse left held and let go; touchpad click-drag or tap-and-drag; pen tip down and lifted; touch press, drag and lift; Enter held while the arrows step, then let go; A held while the D-pad steps, then let go. Enter and A therefore choose as they are let go, and only for a press made while the pie was open (`select` on a `release` or `key-release`), so a key or button already down when a pie opens never chooses. A summon made by a held press (right button, barrel, touch hold) still hands its release to the engine's stroke: holding the summoning button is the held activate (the maintainer, 1 December 2026), so released over a slice it chooses, and released over the hub without ever aiming at a slice it leaves the pie open for activate-to-select (the engine's state machine; the router passes the release on either way). On a touch screen, press and hold on an open pie cancels only once lifted without moving (`PieInputArea` sends the `hold` at that lift and not the release); a hold that moves on is a stroke and chooses where it is lifted.
- **A press that owns the pointer** (no format change; the maintainer, 2026-12-18, for the A to Z reel's letters): while a press is down and the controller's `ownsPointer` property is true (tick-tock-controls' `ControlHost`), `PieInputArea` gives the controller that pointer's moves and its release, and the keyboard's ways out (the `back` and `dismiss` bindings: Esc, Meta), and nothing else. Other buttons, the wheel, a pinch or a twist, a second finger, other keys, a controller and any other device do nothing and do not become the active input; a button or key that went down meanwhile does nothing as it is let go either. A finger held still and lifted is a release, not a `hold`. A controller without the property is unchanged.
- **The held activate input** (no format change): `InputRouter::activateHeld()`, `PieInputArea.activateHeld` (with `activateHeldChanged`) are true from the activate input going down on an open pie until it comes up: a binding with the `press` or `select` intent names it (left button, tap, pen tip, finger, Enter, the draft controller's A). A controller with `activationHeld(bool)` is called on each change (true on the press, false on release or cancel). It only reports the press, for drawing; choosing is unchanged, and it is already false when the select arrives. A held summon (right button, barrel, touch hold) is not counted. A dropped stroke (a second finger), a hidden surface and a new controller end it.
- **Scrolling a list** (version 7; the maintainer's decision of 1 December 2026, "use the scroll gesture available to each input"; asked by tick-tock-notifications for recall): with no pie open, over a list, the wheel moves a row per notch (fractions add up), a two-finger scroll moves by its pixels, Up and Down a row, Page Up and Page Down a page, Home and End to the newest and the oldest, and dragging (mouse, touchpad, pen tip, one finger) by its pixels. Release 2 draft: the D-pad a row. The rows are screen-natural (Up and a wheel turned up go toward the top of the screen: negative). The host says which way the list's older entries lie (`PieState::listOlderUp`, `PieInputArea.listOlderUp`); the router flips the sign so that positive always goes toward older entries, except for `ends` (-1 the newest, +1 the oldest). A scroll that carries pixels scrolls by them whichever row it came in on, since a Wayland client cannot tell a touchpad from a mouse. Zoom over a list (version 10; the maintainer's request, for recall) takes the gestures that zoom a pie: Ctrl and the wheel, a touchpad or touch pinch, Ctrl with plus, = or minus, and the draft controller's triggers; `PieInputArea` gives it as `listZoomRequested(delta)`. There is no reset (a pie has none); the host keeps the range, as the pies' (0.5 to 3). The pen has none (decision 3: no pen zoom in release 1), plain scrolls and one-finger drags still scroll, and quick-selects need an open pie, so they do not collide. Since an area over a list takes no touches, its host reports the touch pinch with `PieInputArea.touchPinch(change)`, from a `PinchHandler` on the list. Drags are the list's own drag handler, so taps reach its rows; `PieInputArea` over a list takes no presses, touches or hover, and keys and scrolls it has no binding for go on to the list (Esc closes recall there). Open: the controller's stick needs a repeat rate (release 2).
- **Three-finger click on a title bar** (the maintainer's decision of 4 December 2026, replacing the three-finger press): a three-finger click or tap is a middle click, and a title bar's middle click runs KWin's "Operations menu", which tick-tock-context-pies' title bar hook turns into the window pie. The Tick-Tock session sets it (tick-tock-shell); no row routes it. A mouse's middle click does the same (accepted).
- **Global shortcuts outside the matrix:** Meta+Tab opens the window overview (rule 5.15; the maintainer's decision of 1 December 2026). It is tick-tock-windows' global shortcut "Tick-Tock Window Overview", not pie input, so no row routes it, and KWin takes it before an open pie sees it as a quick-select. Stock Plasma also gives Meta+Tab to KWin's "Walk Through Windows" (registered first, so it would open the Alt+Tab deck) and to plasmashell's "Walk through activities"; the Tick-Tock session frees both in the user's kglobalshortcutsrc (tick-tock-shell).
- **Quick-selects:** any Ctrl, Alt or Meta combination is offered to the open pie's slices; which modifier carries what is an open point of the matrix.
- **Ctrl and =** zooms in like Ctrl and plus (interpretation: plus needs Shift on many layouts).
- **Zoom on the bare Timepiece** (version 5; the maintainer's decision of 1 December 2026, which extends rule 1.15 beyond an open pie): Ctrl and the wheel (mouse), a pinch (touchpad, touch screen), and Ctrl with plus, = or minus while the Timepiece has the keyboard focus. The pen has no zoom in release 1, neither on a pie nor on the clock (the maintainer's decision of 1 December 2026). How far one notch grows the clock, and its limits, are the Timepiece's.
- **Mouse and touchpad** cannot be told apart by a Wayland client (both arrive as the same pointer); the host reports pointer input as `mouse` unless the event carries a touchpad gesture. Both rows use node chains, so the pie behaves the same. Qt Quick makes hover from its own mouse, so once the touchpad is the active input `PieInputArea` keeps hover on the touchpad's row until a press, a wheel or a key from the mouse. Ctrl and a two-finger scroll zoom an open pie and the bare Timepiece as Ctrl and the wheel do (interpretation; it also covers a pointer the compositor reports as a touchpad, such as a virtual or remote one).
- **The pen** arrives as tablet events, which Qt Quick gives only to pointer handlers: `PieInputArea` takes those over it from its window (the tip as `tip`, QtWayland's barrel buttons, middle and right, as `barrel`). A pen hovering a surface with no pie open is not held.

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
| 8 | 2026-12-01 | The pie navigation rule (the maintainer's, audited with tick-tock-pie-engine): the `key-release` event; a `select` on a release counts only for a press made with the pie open. Rows: Enter (Return, keypad Enter) chooses on `key-release`; the draft controller's A on `release`; the touch screen's hold on an open pie cancels only when lifted without moving (`PieInputArea`). A version 7 reader refuses version 8. |
| 9 | 2026-12-02 | The aimed item's context (the maintainer's decision, for tick-tock-home-search's app-icon pie): the `item-context` intent on every row's context trigger with a pie open (it was `back`), and on the Menu key and Shift+F10 with a pie open (they did nothing). `IntentKind::ItemContext`; `PieInputArea` calls the controller's `itemContext(x, y)`, else `back()`. A version 8 reader refuses version 9. |
| 10 | 2026-12-04 | Zoom a list (the maintainer's request, to zoom the recall list): `zoom` bindings with `when: list`, replacing the rows that ignored Ctrl and the wheel over a list (a design note, not a maintainer decision). `PieInputArea.listZoomRequested(delta)` and `touchPinch(change)`. |
| 11 | 2026-12-07 | Meta closes an open pie (the maintainer's decision of 7 December 2026, HS-18 of the audit): the `dismiss` intent. Rows: Meta tapped with a pie open, on every row. `IntentKind::Dismiss`; `PieInputArea` calls `dismiss()`, else `back()` until closed, and takes a bare Meta tap from its own key events while a pie is open. Also: a document is held to its own version's names (IN-16). A version 10 reader refuses version 11. |
| 12 | 2026-12-08 | The status pie from the keyboard (the maintainer's decision of 8 December 2026, TP-15 of the audit): the `summon-status` intent. Rows: the keyboard's Meta+Alt+T with no pie open. `IntentKind::SummonStatus`; `PieInputArea` emits `summonRequested("status", ...)`. A version 11 reader refuses version 12. |
| 13 | 2026-12-16 | Stops on an open control (asked by tick-tock-controls for the music control's player pills): the `step-stop` intent. Rows: the keyboard's Tab and Shift+Tab with a control open. `IntentKind::StepStop`; `PieInputArea` calls the controller's `stepStop(delta)` if it has one. A version 12 reader refuses version 13. |
| 14 | 2026-12-16 | An open control's main action (for the music control's play or pause; decided by the integration session): the `primary` intent. Rows: the keyboard's Space with a control open. `IntentKind::Primary`; `PieInputArea` calls the controller's `primaryAction()` if it has one. A version 13 reader refuses version 14. |
| 15 | 2026-12-16 | An open control's second action (for the music control's player window; decided by the integration session): the `secondary` intent. Rows: the keyboard's Ctrl+Return and Ctrl+Enter with a control open (they were quick-selects, which an open control ignores). `IntentKind::Secondary`; `PieInputArea` calls the controller's `secondaryAction()` if it has one. A version 14 reader refuses version 15. |
| 16 | 2026-12-31 | The gesture vocabulary (approved by the maintainer on 30 December 2026; for the touch work): `timings`, the shared timings and distances; `gestures`, the vocabulary's names, with `dwell` and `switch` reserved; `devices`, with a PC handheld's rows, off by default; a row's `hold` may name a shared `timing`. `gestureValues()`, `isHandheld()`, `rowsDevice()`; in QML `GestureValues`, `ModuleInfo.handheld` and `ModuleInfo.device`. No row of the desktop changed. A version 15 reader refuses version 16. |
