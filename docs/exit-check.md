<!--
SPDX-FileCopyrightText: Tick-Tock contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Exit check pre-run (release plan 7.6)

"Done when" (plan 5.2): every row in scope summons, aims, selects, goes back and goes home with no other device; and a change to the matrix is an edit to data, not code. Run on 2026-12-04, and re-run on 2026-12-06 (phase 7.6), on the Dell with `scripts/dell-test.sh input` (nested KWin and offscreen): 7/7 tests on main (4990bf0, matrix format 10). No row failed; nothing needed fixing.

**Second pass, 2026-12-11** (phase 7 after the audit), on main 07e5e3e (matrix format 12) and the Dell rebuilt from every main: clean build with 0 warnings, 7/7 tests passed (`--no-tests=error`, nested headless KWin under `flock -o`), e2e 3 passed and 0 skipped (first-test, overlay-gesture, menubar-alt). Every row below was re-read against today's tests; rows the audit changed are in "Since 7 December". No row failed.

Tests: `router` = `core.router`, `area` = `renderer.pieinputarea`.

## Rows

"Pass" is the routing, in tests with synthetic events. The same row on real hardware is the hand check named.

| Row | Summon | Aim | Select | Back | Home with that device alone | Real hardware |
| --- | --- | --- | --- | --- | --- | --- |
| Mouse | pass: router `table`, area `mouseHeldSummonAndClick`, e2e.first-test (Meta) | pass: router `table`, e2e.first-test | pass: area `mouseHeldSummonAndClick`, e2e.first-test | pass: router `itemContext`, area `itemContextOrBack` | clock click, context hub (see Home) | M1, H1 |
| Touchpad | pass: router `table` | pass: router `everyRowCoversTheDoneCheck` | pass: same | pass: router `table` | as the mouse | checklist 1 to 6, H1 |
| Keyboard | pass: router `table` (Meta, Menu, Shift+F10), router and area `metaAltTOpensTheStatusPie` (Meta+Alt+T), area `altTapOpensTheMenuBar` and e2e.menubar-alt (Alt) | pass: router `table`, area `plainPieController` | pass: router `activateOnRelease` | pass: router `table` (Esc) | pass: Meta, router `everyRowGoesHomeWithMeta` | checklist 14 to 17 |
| Pen | pass: router `table` (barrel) | pass: router `everyRowCoversTheDoneCheck` | pass: same (lift) | pass: router `table` | tap the clock, context hub | hand only for Qt tablet events: checklist 18 to 22, H1 |
| Touch screen | pass: router `table`, area `touchHoldSummonsAndChoosesOnRelease`, `touchHoldByTheEventsTimes` | pass: router `table` | pass: area `touchHoldSummonsAndChoosesOnRelease` | pass: area `touchHoldOnAnOpenPie` (also in an Arch Qt 6.12 container) | tap the clock, context hub | checklist 23 to 27, H1, H2 |

## Home

| Check | Result |
| --- | --- |
| Meta's tap gives home on every row, pie open or not | pass: router `everyRowGoesHomeWithMeta` |
| A context pie's hub leads home | pass in the engine: tick-tock-pie-engine `hubToHomeTable` (not re-run here) |
| A click on the clock opens home | pass in tick-tock-timepiece's e2e `show` (not re-run here) |
| Touchpad, pen and finger tap on the clock; press the clock and slide | hand check H1, H2: no automated test found in tick-tock-timepiece |

## Matrix as data

| Check | Result |
| --- | --- |
| A changed or added binding works with no code change | pass: router `changingTheMatrixIsADataEdit` |
| Every row keeps summon, aim, select and back | pass: router `everyRowCoversTheDoneCheck` reads the data |
| Exceptions | fail in part: the four-finger pinch (`overlaygesture`) and the Alt tap (`menubaralt`) are bound in KWin scripts, so moving them means editing the script too; the touchpad's 12% pinch step is a constant in `PieInputArea`. Known open points. |

## Check first

| Check | Result |
| --- | --- |
| Three-finger click (middle click) on a title bar (window pie) | pass for a middle click: on the Dell, nested KWin with the hook, context-pies' `titlebar` e2e with a middle click opens the window pie when kwinrc has the Operations menu there, and not without (a one-off run). The session sets it (tick-tock-shell#49). Three fingers on a real touchpad: step 13. The session now sets clickfinger on every touchpad (tick-tock-shell `session/xdg/kcminputrc`, checked by its `test-session-touchpad`; the maintainer's decision of 7 December), so a three-finger click is a middle click |
| KWin's own touchpad gestures | hand check: checklist 13. Nothing is reassigned. |

## Since 4 December

| Check | Result |
| --- | --- |
| The held activate input reaches the controller (`activationHeld(bool)`, `PieInputArea.activateHeld`) on every row | pass: area `activateHeld` (mouse, Enter, a gamepad's A, touch hold; a held summon is not counted) |
| Zoom a list: Ctrl+wheel, a pinch, Ctrl with plus or minus, the draft triggers; plain scroll and the pen never zoom | pass: router `listScroll`, area `listZoom`. Touch pinch needs the host's `touchPinch` call: hand check 28 |
| Keyboard alone reaches every pie | pass: see `docs/accessibility.md` |

## Since 7 December (rows the audit changed; second pass, 2026-12-11)

| Check | Result |
| --- | --- |
| Meta closes an open pie (LW-55, input#40) | pass: router `everyRowGoesHomeWithMeta`, area `metaClosesAnOpenPie`. Other pies' hosts (LW-74): home's KWin script guards on `org.ticktock.ActivePie` (tick-tock-home-search, not re-run here); hand check 44 |
| Meta+Alt+T opens the status pie (TP-15, input#49) | pass: router and area `metaAltTOpensTheStatusPie`; the Timepiece answers it (tick-tock-timepiece#130, not re-run here); hand check 43 |
| Alt opens the menu bar of any normal window (LW-72, input#50) | pass: e2e.menubar-alt (a Qt Widgets window that keeps its bar, on the Dell; CI skips it without a render node), area `altTapOpensTheMenuBar`; hand check 45 |
| Alt does nothing over an open pie (IN-6) | pass: e2e.menubar-alt; hand check 39 |
| A touch hold is judged by the events' times, not the handling delay (SH-C3, input#47) | pass: area `touchHoldByTheEventsTimes` |
| A dropped stroke (ungrab, hide, a second finger) cancels the engine's press (IN-2, input#44) | pass: area `droppedStrokesAreCancelled` |
| A lost `kwriteconfig6 --notify` cannot leave the zoom switches stale (input#51) | pass: area `zoomSettingsFromTicktockrc` |
| Three-finger click is a middle click (clickfinger, IN-10) | session default set (see Check first); real touchpad: hand check 46, then 13 |

## Hand checks for the test sheet

In the Tick-Tock session. "Pie" is any pie (home on Meta, a context pie on a two-finger tap). "checklist N" above is step N below; (open point N) is in `status.md`.

### Mouse and the clock

- **M1** (mouse): right-click for a context pie, move to a slice, click: chosen. Right-click again, right-click: back, then closed.
- **H1** (mouse, touchpad, pen, finger; keyboard untouched): click or tap the clock: home opens; choose a slice. Open a context pie and click or tap its hub: home.
- **H2** (touch screen): press the clock, slide to a slice, lift: chosen.

### Touchpad

1. Two-finger tap on the desktop or a window → a context pie opens at the pointer, as node chains (submenus open beside, not as rings).
2. With a pie open, move a finger without clicking → the aimed slice highlights; nothing is chosen, however far you move, and no submenu opens on its own (the pie navigation rule).
3. With a pie open, aim a slice and click (or tap) → it is chosen.
4. Hold path: two-finger tap to open, then press and hold the pad (or tap-and-drag), drag to a slice, let go → it is chosen where you let go.
5. Held summon over the hub: open a pie and let go without aiming at any slice → the pie stays open; then aim and click → chosen.
6. With a pie open, two-finger tap → back one level; at the top level the pie closes. Esc does the same.
7. Pinch out / in with a pie open → the pie grows / shrinks one notch per pinch step. Note how much pinch one notch takes (open point 5: 12% is a placeholder).
8. Pinch over the bare clock (no pie open) → the clock zooms; over any other surface nothing zooms.
9. On an open dial or other control: two-finger scroll → turns it the same way the wheel would; two-finger twist → turns it. Note whether clockwise twist turns it up (open point: the twist's sign and units need a real touchpad).
10. Four-finger pinch out, anywhere → the widget overlay opens; again → it closes (needs `tick-tock-overlay-gesture` enabled in the session).
11. Recall (notification list) open: two-finger scroll → the list moves smoothly by pixels, the same direction as the wheel; Up/Down keys move a row; Home/End go to newest/oldest; Esc closes recall.
12. Check whether Tick-Tock treats the pad as "touchpad" or "mouse" (open point 6): run a Tick-Tock app with `QT_LOGGING_RULES="org.ticktock.input.debug=true"` and look for `touchpad` or `mouse` on the routed-event lines. Either is fine today (both rows behave the same); note which.
13. Three-finger click (and three-finger tap, if tapping is on) on a window's title bar → the window pie opens. A mouse middle click on a title bar does the same. Three- and four-finger swipes still do what KWin did. First note the touchpad's click method (System Settings → Touchpad): libinput makes a three-finger *click* a middle click only with the "clickfinger" method, which the Tick-Tock session sets (the maintainer's decision of 7 December 2026, tick-tock-shell); with "button areas" a three-finger click is a left click and the step fails whatever the code does.

### Keyboard (with the touchpad session)

14. Alt tapped alone in an app with a menu bar (Dolphin, Kate) → its menu bar opens as a pie at the pointer. Note whether the app also shows its own mnemonics or focuses its menu bar (open point 18). In an app whose menu bar sits in its own window (most Qt apps in the Tick-Tock session) → the same pie (LW-72, step 45). In a window with no menu bar at all → nothing from Tick-Tock.
15. Alt+Tab, Alt+F, Alt+F3 → never open the menu-bar pie.
16. Meta+Tab → the window overview (needs the session's kglobalshortcutsrc to free Meta+Tab from Walk Through Windows and Walk through activities).
17. With a pie open from the keyboard (Menu key): hold Enter, step with the arrows, let go → chosen where you let go; a plain Enter tap also chooses. Enter already held when the pie opens → letting it go chooses nothing.

### Pen (if attached)

18. Barrel button → context pie at the pen tip.
19. Hover over an open pie → aims; nothing is chosen by hovering.
20. Tap a slice with the tip → chosen. Tip down, drag to a slice, lift → chosen there.
21. Barrel button with a pie open → back one level, then closes.
22. Note whether the pen reports as "pen" in the debug log (item 12's method).

### Touch screen (if attached)

23. Press and hold about half a second, still → context pie opens (note whether 500 ms / 12 px feels right: open point 5 and 14).
24. On an open pie: tap a slice → chosen. Press, drag to a slice, lift → chosen there.
25. On an open pie: press and hold still, then lift without moving → back one level (the hold cancels only at the lift). Press, hold, then drag to a slice and lift → chosen, not cancelled.
26. Two fingers on an open pie: pinch → zoom; twist on an open control → turns it. The one-finger stroke they interrupt chooses nothing.
27. Recall open: one-finger drag scrolls the list; a tap on a row still reaches that row.

### Added on 6 December

28. Recall open: Ctrl and the wheel, a touchpad pinch, Ctrl with plus or minus each zoom the list; a plain wheel, a two-finger scroll and a one-finger drag still only scroll. Touch screen: a two-finger pinch on the list zooms it (needs notifications' `PinchHandler` calling `touchPinch`). Pen: nothing zooms.
29. Pen: with a pie open, hover aims, a barrel press gives the aimed item's context (an app slice opens its app-icon pie), then back.
30. Touch screen: hold on an open pie's slice and lift without moving gives that item's context; hold, drag and lift chooses.
31. Held activate (pressed look): press and hold the mouse button, a finger, the pen tip, or Enter on the reel's hub: it lights while held and chooses on the release. (A gamepad's A is release 2: not on this sheet.)
32. Pinch, any row with a pie open: note again how much pinch one notch takes (open point 5).

### Added on 7 December (audit fix pass)

33. Keypad (IN-4): keypad Enter on an open pie chooses; Ctrl with plus (Shift+= on a US layout) and keypad plus and minus zoom, and run no quick-select.
34. Pen (IN-19), with the home app started with `QT_LOGGING_RULES=org.ticktock.input.debug=true`: a barrel press on the desktop opens the Table pie; on an open pie hover aims, a tip tap chooses, the barrel gives the item's context. The log shows `pen …` lines.
35. Touchpad hover (IN-20): with the debug log, click with the touchpad, then move: the moves stay `touchpad`.
36. A pie of switches opened from the keyboard reads "Press Enter to flip"; touched, "Tap to flip" (IN-1; needs controls' and home-search's parts).
37. Recall: reply to a row from recall and click in the reply field: the cursor lands and Send works (IN-5; needs notifications' part).
38. Two-finger pinch on an open pie with a pull slice, lift, then hover the pull slice with the mouse: the pull does not follow (IN-2; needs the engine's `pointerCancelled()`).
39. With a pie open over Kate, tap Alt: no menu-bar pie (IN-6).
40. Pinch on an open dial: it zooms and the dial does not turn; a twist turns it and does not zoom (IN-7).
41. Meta tapped with home, a search or the widget overlay open closes it (HS-18).
42. Ctrl and the wheel of a real mouse over the clock and an open pie zoom (LW-46: a virtual pointer was classed as a touchpad).

### Added on 11 December (phase 7, second pass)

43. Meta+Alt+T, no pie open → the status pie opens at the pointer (matrix format 12, TP-15). With a pie open it does nothing more than other Meta+Alt keys.
44. Meta tapped with a context pie or the Table pie open → that pie closes and home does **not** open (LW-74; home's KWin script asks `org.ticktock.ActivePie` first). With no pie open, Meta still opens home.
45. Alt tapped alone in a Qt Widgets app that keeps its menu bar in the window (KWrite, or any Qt app in the Tick-Tock session) → its menu bar opens as a pie (LW-72). In a window with no menu bar at all → nothing from Tick-Tock, and Alt stays the app's.
46. Before step 13: System Settings → Touchpad in the Tick-Tock session shows the clickfinger method ("Two fingers for right-click, three for middle"); it was set by the session, not by hand.

Controller, dwell and switch access, and haptics are release 2: not checked.
