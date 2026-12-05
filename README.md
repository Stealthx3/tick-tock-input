# tick-tock-input

Input layer for Tick-Tock, the pie-driven shell for KDE Plasma. Release 1, component 2.

Intents (summon, aim, step, select, back, home, feedback) from mouse, touchpad, keyboard, pen and touch screen; the device and input matrix as data; hot-plugging and hand-off; holding all input while a pie is open. Controllers, dwell and switch access, and haptic feedback join in release 2 (the maintainer's decisions of 1 December 2026).

**Owns:** The matrix data (shared interface).

| | |
|---|---|
| Depends on | tick-tock-pie-engine. |
| Builds on | libinput through KWin, KWin script gesture handlers, layer-shell exclusive keyboard focus. |
| First prototype | The release 1 desktop rows of the matrix on one pie, switching mode the moment the active input changes. |
| Done when | Every release 1 row summons, aims, selects, goes back and goes home with no other device, and a matrix change is a data edit, not code. |
| Check first | A three-finger click on a title bar (decided 4 December 2026, in place of a global three-finger press); reassigning KWin's own touchpad gestures. |
| Design sources | Artbook rules 1.8 to 1.12, pp. 19 to 23 and 147; device and input matrix (desktop rows); case study pp. 30 to 35. |

License: GPL-2.0-or-later.

Visibility: public on GitHub (decided 29 Nov 2026) until the project owner says otherwise.
