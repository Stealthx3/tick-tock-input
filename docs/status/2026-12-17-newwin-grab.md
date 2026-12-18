# 2026-12-17: a click outlasts a window that opens under the pie (fix/newwin-grab)

## Done

- **The fault** (round 34, found while fixing tick-tock-windows' titlebar flake, tick-tock-windows#69): a window that opens while a pie is up took the release of a click in progress. KWin activates a new window (its focus stealing prevention, Low by default, lets it), though the pie's layer-shell surface asks for the keyboard exclusively: KWin does not keep it. The pie's window is deactivated, and Qt Quick drops every pointer grab of a deactivated window (`QQuickDeliveryAgentPrivate::handleWindowDeactivate`). `PieInputArea` took the lost grab for a stroke that is over and cancelled it in the engine (IN-2); the release came to the surface anyway (it is an overlay over the whole screen, so it keeps the pointer) but no item had a grab for it.
- **Now** a grab that the window's deactivation takes from an open pie (the window is inactive, the area visible and enabled, the pie open) does not end the stroke: at the stroke's next event the area takes the grab back, and Qt Quick delivers the moves and the release to it as before. The same for the touch screen's fingers. A move with no button down, or a new press, says the release went elsewhere: the stroke is cancelled then, as before. A pie that closes or hides meanwhile cancels as before.
- **The keyboard** is the hosts' part: home-search and context-pies ask for it back (their fix/newwin-keys).
- **Tests:**
  - area `strokesOutlastADeactivation` (offscreen, a second window activated mid-press: a click released while inactive, one released after the pie's window is active again, a finger; and a pie hidden while inactive still cancels). Fails without the fix.
  - `e2e.new-window` (headless nested KWin): a stand-in pie surface (`ticktock-control-standin pointer`) as the hosts make it; a test window opens while a click is held, and another while a finger is held. Both releases reach the pie, nothing is cancelled, and the test checks that the new windows did take the activation. Fails without the fix (`pointerCancelled` for both). It runs where the e2e tests run: tick-tock-shell's integration build.
- **Runs** in the local development images, in tick-tock-shell's combined build with this branch and the two other round 34 branches (home-search and context-pies `fix/newwin-keys`), every other project at its pin, the render node passed in as in CI: the tests of input, home-search and context-pies, end to end included, all 57 pass on Ubuntu (Plasma 6.6.7, Qt 6.10.2) and on Arch (Plasma 6.8.4, Qt 6.12.1); Debian 13 (Plasma 6.3, Qt 6.8.2) builds and passes without the end-to-end tests, as its CI leg runs it. On Arch, run beside a second full run, home-search's `outputs` and `new-window` and context-pies' `titlebar` failed once (a pie's first frame came after 20 s); alone they passed twice, and the three new end-to-end tests passed 27 of 27 with three runs at once. Not run on the Dell.

## Next

Nothing of input's is open.

## Open points

- KWin does not give a layer surface with exclusive keyboard interactivity precedence over a window that opens; an upstream change (not activating a new window while such an overlay is mapped) would remove the moment of deactivation for every client. Not filed.

## Interface needs

- None.
