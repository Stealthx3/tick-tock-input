# tick-tock-input

Input layer for Tick-Tock, the pie-driven shell for KDE Plasma. Release 1, component 2.

Part of the Tick-Tock release 1 candidate: install the [.deb from tick-tock-shell](https://github.com/Stealthx3/tick-tock-shell/releases/tag/v0.1.0-rc.20261212).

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

## Release 1 candidate, as it runs today

<img src="docs/readme/shot-home-pie-aimed.png" alt="The home pie open over Kate, in the Ember theme, with the Apps slice aimed and its name in the hub.">

<sub><b>Aiming the home pie.</b> Meta opened it at the pointer; a short move toward the top slice aims Apps, and the hub names it. Nothing is chosen until a click or a release. The pie engine draws the pie, and this layer turns each device's input into these steps. Captured from the release 1 candidate in a nested KWin (KDE Plasma 6, 1280 × 800, the Ember theme).</sub>

## On-screen keyboard with no keyboard connected

When no real keyboard is connected, Plasma Keyboard appears on every text field that gets focus, however the focus got there. That covers the Tick-Tock session, its lock screen and the login screen. With a keyboard connected, nothing changes. This project gives the rule for "a real keyboard is connected" (`keyboard-present`), the login screen's compositor wrapper (`greeter-compositor`) and the session's watcher (`keyboard-watcher`). How they work, by KWin release: [docs/onscreen-keyboard.md](docs/onscreen-keyboard.md).

## Roadmap

Tick-Tock grows one form factor at a time, on the same pie engine. Every release keeps the earlier ones working.

| Release | What it adds | First hardware |
|---|---|---|
| **Release 1** (release candidate now) | The desktop and laptop shell on KDE Plasma 6 (Wayland): the home pie and search, controls inside the pie, context pies, the Timepiece, notifications, the window overview, the Table and widgets, and themes. Mouse, touchpad, keyboard, pen and touch screen. Shipped as a `.deb` for Ubuntu 26.04. | A Linux desktop and a 2016 laptop as the low-end floor |
| **Release 1.5** | Gestures and game controllers on the desktop: shared hold timings, a gesture vocabulary in the input layer, and SDL3 controllers working alongside KWin. | The same machines, plus a desktop controller |
| **Release 2** | PC handhelds: a 10-foot-friendly layout driven by the controls and the touch screen. | Steam Deck |
| **Release 3** | The living room: TV and remote, with a game mode. | A home theater PC |
| **Release 4** | Tablets. | A Linux tablet |
| **Later** | Phones, watches and XR, on thin hosts around the same portable core. | |

Alongside the releases, **Tick-Tock OS** is planned: an Ubuntu 26.04 LTS based distribution with Tick-Tock as its default session, starting after the first package release.

License: GPL-2.0-or-later.

Visibility: public on GitHub (decided 29 Nov 2026) until the project owner says otherwise.
