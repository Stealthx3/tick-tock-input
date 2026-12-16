# 2026-12-16: Tab through an open control's stops (control-stops)

## Done

- **Matrix format 13, the `step-stop` intent** (asked by the integration session for tick-tock-controls' music control; name agreed on 2026-12-16): with a control open, Tab goes to its next stop and Shift+Tab to the previous one (`delta` +1 or -1). `IntentKind::StepStop`; `PieInputArea` calls the controller's `stepStop(int)` if it has one.
- **A control without stops ignores Tab.** It never becomes a step, so no value moves. The key is always held, so nothing reaches the app below. A held Tab moves one stop per press.
- **Shift+Tab has its name now:** Qt sends it as a key of its own, Backtab, so a `Shift+Tab` row could not have matched. `PieInputArea` names it `Shift+Tab`.
- **Enter after a Tab** reaches the control's `select()` as it is let go, as before.
- **Unchanged:** typing, Back, the arrows, and Tab with a pie and no control open (held, does nothing). No controller buttons (release 2).
- **Tests:** router and area `tabStepsAControlsStops`; the version tests; `e2e.control-keys`, new: real keys in a headless nested KWin, over a window that logs its own keys, with a control with stops, one without, and a plain pie.
- **Run** in the local Ubuntu 26.04 image (`ticktock-dev:ubuntu-plasma`, host layer included; the Dell had about ten jobs queued): 0 warnings, 7/7 passed, e2e 4 passed and 0 skipped. Without the Backtab naming, the area test and `e2e.control-keys` both fail on the missing Shift+Tab. Not run on the Dell.

## Next

Nothing of input's is open. Development resumes from the plan.

## Open points

- **Space on an open control:** the matrix has no Space row, so a control holds it and nothing happens. tick-tock-controls' music control documents `select()` as "Space, Enter, A". A Space row would apply to every control (it would keep a dial's value and close it, and pick on the reel), so it is raised to the integration session, not settled here.
- Others unchanged (`docs/status.md`, Open points).

## Interface needs

- tick-tock-controls' `ControlHost`: `Q_INVOKABLE void stepStop(int delta)`, calling the music control's `stepPill(delta)` and doing nothing for the other controls. Until it is there, Tab does nothing, as today.
