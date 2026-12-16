# 2026-12-16: a pointer back at its old pixel has moved (fix/pointer-went-elsewhere)

## Done

- **The fault** (tick-tock-timepiece#173): after a click on the clock opened a pie, one move to the very pixel where the pointer was when a pie was last open aimed nothing, until the next move. `PieInputArea` remembers where it last saw the pointer, so that a still one is no input (rule 1.9); hidden with no pie open, it did not notice that the pointer had gone elsewhere.
- **Now** it notes from the window's mouse events, only while it is hidden or disabled, that the pointer has been somewhere else. Coming back to the old pixel then counts as a move.
- **Not simply forgotten when the pie closes:** a pie opened again by a key, the pointer left alone, would take that still pointer for a move, and the mouse would take the aim from the keys. A Meta tap on an open pie also uses the remembered place; it is kept.
- **Tests:** area `aPointerBackAtItsOldPixelHasMoved` (fails without the fix) and `aStillPointerIsNoInputWhenAKeyOpensThePie` (fails when the place is forgotten on close).
- **Run** in the local Ubuntu 26.04 image: this project 3/3 on its own; in the shell's combined build with the newest main of every project, this project's, the Timepiece's and the home pie's tests, end to end included: 79 of 80. The other one, tick-tock-timepiece's `homemusic`, ran into its 150 s limit on the busy machine with every check passed; alone it passes twice in 53 s. Not run on the Dell.

## Next

Nothing of input's is open.

## Open points

Unchanged (`docs/status.md`, Open points). A pointer that left the window and came back to the same pixel without crossing the window in between still counts as still: the window is told nothing.

## Interface needs

- None.
