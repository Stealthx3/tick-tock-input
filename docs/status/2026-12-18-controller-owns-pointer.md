# 2026-12-18: a press that owns the pointer (round 37)

The maintainer, 2026-12-18, about sliding round the A to Z reel's letters: the motion must not interfere with anything else until the release.

## Done
- `PieInputArea` reads the controller's `ownsPointer` (tick-tock-controls' `ControlHost`, true from a press on the reel's letters to its release). While it is true, only that press's pointer and the keyboard's ways out (Esc, Meta) get through (`docs/matrix-data.md`, "A press that owns the pointer").
- What the control could not tell apart from its own input, and reacted to before:
  - a right-click or a two-finger tap on an open control arrives as `back` and closed the reel;
  - a second finger ended the first one's stroke with a release, then twisted or zoomed;
  - a finger held still for 500 ms and lifted opened the item's context, so a long tap on a letter was no tap;
  - Menu and Shift+F10 opened the item's context;
  - any other device's move took over the active input.
- The finger is followed by its touch point, so a second one lifting or staying on does not matter. Fingers still down after the slide do nothing until they lift.
- No matrix or format change. A controller without `ownsPointer`, and a press on any other control, behave as before.

## Tests
- `renderer.pieinputarea`: `anOwnedMousePressHoldsEverythingElse`, `anOwnedFingerHoldsTheOthers`.
- End to end in tick-tock-controls' `e2e.reel-scrub`.

## Interface needs
- A host that wraps the controls passes `ownsPointer` on (tick-tock-home-search's `pieInput`).
