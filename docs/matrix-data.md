# The device and input matrix as data

**Shared interface, owned by tick-tock-input.** The device and input matrix (design document: `tick-tock-shell/docs/design/device-input-matrix.md`, revision 95) says, for every device and input, which pie mode it uses and how it summons, aims, selects and goes back. This project keeps the matrix's rows as data, so a change to the matrix is an edit to a data file, not to code (README, "Done when"). Changes to the format go through a pull request reviewed by tick-tock-shell. Changes to the *rows* follow the design document: the data never settles a design question on its own.

Format version: **2** (milestone M3: controls). Version 1 documents are still read. Code: `src/core/input.h` (`readMatrix`, `InputRouter`). Data: `data/desktop-release1.json`, the five desktop rows of release 1 (mouse, touchpad, keyboard only, pen, touch screen; plan section 2). The controller row is release 2.

## How it is used

The host turns each device event into a raw event (`RawEvent`: the input it came from, an event and a control), and the `InputRouter` looks it up in the row for that input. The first binding that matches gives the intent the engine receives (summon, aim, press, release, step, select, back, zoom, quick-select). Input no binding matches is dropped while a pie is open (rule 1.11).

**Active input and mode.** A binding marked `"activates": true` makes its row the active input. When the active row changes, the router first emits a mode change, so the pie switches between node chain and child ring the moment the input changes (rule 1.9; artbook p. 19). Keys such as Esc, Enter or a quick-select do not activate the keyboard row, so pressing Esc while using the mouse keeps the node chain; stepping with the arrow keys does. A pointer report at the position the pointer already had is not motion and is dropped: Qt Quick re-sends hover events at a still pointer whenever the scene changes under it (every aimed slice redraws), and the pie opens where the pointer is, so otherwise the keyboard's aim and mode would be lost after every arrow key.

**Held summons.** A summon made by a press (right button, barrel, press and hold) remembers that press; its release goes to the engine as a pointer release, so a one-stroke choice works and a release in the hub leaves the pie open. A later right-click is Back.

## The document

```json
{
  "format": "org.ticktock.input-matrix",
  "version": 2,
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
| `input` | The row: `mouse`, `touchpad`, `keyboard`, `pen`, `touch-screen` (later `controller`, ...). Raw events name the row they come from. |
| `mode` | `node-chain` or `child-ring`. `modeIsGuess` marks a mode the matrix itself calls a guess (the desktop touch screen). |
| `bindings[].event` | `move`, `press`, `release`, `key` (a key or combination), `key-tap` (a modifier tapped alone, such as Meta, which KWin delivers), `scroll`, `pinch`, `rotate` (a two-finger twist: `amount` in degrees, clockwise positive; version 2), `hold` (press and hold). |
| `bindings[].control` | The button (`left`, `right`, `tip`, `barrel`), key or combination as Qt writes it (`Esc`, `Shift+F10`, `Ctrl+X`), or a modifier held while scrolling (`Ctrl`). Empty matches any. `Ctrl+*`, `Alt+*` and `Meta+*` match any combination with that modifier. |
| `bindings[].when` | `open`, `closed` or `any` (default): whether a pie must be open. `control` (version 2): only while a control is open in the pie's place (rule 2.7), such as the dial or the reel; `open` matches then too, so put `control` bindings first. |
| `bindings[].intent` | `summon-home`, `summon-context`, `aim`, `press`, `release`, `step`, `select`, `back`, `zoom`, `quick-select`, `turn` (turn an open control by the event's scroll notches), `twist` (by its degrees), `jump` (a large step of an open control, `delta` +1 or -1), or `ignore` (hold it without acting). Turn, twist and jump reach only a controller that has them (tick-tock-controls' `ControlHost`). |
| `bindings[].delta` | For `step`, `zoom` and `jump`: a fixed amount. Without it, zoom takes the sign of the scroll or pinch. |
| `bindings[].activates` | Using this binding makes its row the active input. |
| `bindings[].note` | What the matrix says, or `GUESS:`, `PLACEHOLDER:` or `interpretation` when the data fills a gap. |

Versions: a newer `version` is refused. Within a version, unknown keys are ignored.

## Gaps filled in the data (open points)

These are marked in `desktop-release1.json` and listed in `docs/status.md`:

- **Arrow keys:** Right and Down step clockwise, Left and Up counterclockwise (guess; the matrix says only "arrow keys step around the ring").
- **Keys on an open control:** Up raises and Down lowers the value, Right and Left as on the pie (clockwise raises); Page Up raises by a jump, Page Down lowers (guesses; the plate says only "arrow keys step; Page Up and Page Down jump").
- **Two-finger scroll on a touchpad** turns an open control like the wheel (interpretation; the plates name the wheel, one finger and a twist).
- **Two fingers on a touch screen**: the stroke the first finger began is dropped, not released, so it chooses nothing; an open control's own drag ends (interpretation).
- **Meta at the focused item** (keyboard row): the pie opens at the pointer until the focus position is known (placeholder).
- **Pen barrel button** "cancels": read as rule 1.12's right-click action, back a level and then close (interpretation, as the case study notes).
- **Quick-selects:** any Ctrl, Alt or Meta combination is offered to the open pie's slices; which modifier carries what is an open point of the matrix.
- **Ctrl and =** zooms in like Ctrl and plus (interpretation: plus needs Shift on many layouts).
- **Mouse and touchpad** cannot be told apart by a Wayland client (both arrive as the same pointer); the host reports pointer input as `mouse` unless the event carries a touchpad gesture. Both rows use node chains, so the pie behaves the same.

## Changes

| Version | Date | Change |
|---|---|---|
| 1 | 2026-11-29 | First version (milestone M1): the five desktop rows of release 1. |
| 2 | 2026-11-29 | Controls (milestone M3, proposed by tick-tock-controls): `when: control`; the `rotate` event; the `turn`, `twist` and `jump` intents. Rows: the wheel and a touchpad's two-finger scroll turn an open control; two fingers twist it on a touchpad or touch screen; Up and Down raise and lower it, Page Up and Page Down jump (guesses). A version 1 reader refuses version 2 instead of failing on the new names. |
