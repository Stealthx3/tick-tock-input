# 2026-12-16: Ctrl+Enter runs an open control's second action (control-secondary)

## Done

- **Matrix format 15, the `secondary` intent** (decided by the integration session on 2026-12-16): with a control open, Ctrl+Enter, on the main block or the keypad, runs the control's second action, such as opening the player's window from the music control. `IntentKind::Secondary`; `PieInputArea` calls the controller's `secondaryAction()` if it has one.
- **Not Enter too:** Ctrl+Enter never gives `select` or lights the hub as a held Enter does, also when Ctrl is let go first. A control without a second action ignores it, the key is always held, and held it acts once.
- **Unchanged:** Enter, and Ctrl+Enter with a pie and no control open (a quick-select).
- **The control keys are complete:** `step-stop` (Tab, format 13), `primary` (Space, 14), `secondary` (Ctrl+Enter, 15).
- **Tests:** router and area `ctrlEnterRunsAControlsSecondAction`, the version tests, and Ctrl+Enter in `e2e.control-keys`.
- **Run** in the local Ubuntu 26.04 image (`ticktock-dev:ubuntu-plasma`, host layer included): 0 warnings, 7/7 passed, e2e 4 passed and 0 skipped. Not run on the Dell.

## Next

Nothing of input's is open. Development resumes from the plan.

## Open points

Unchanged (`docs/status.md`, Open points).

## Interface needs

- tick-tock-controls' `ControlHost`: `Q_INVOKABLE void secondaryAction()`, passed to the music control (open the player's window) and doing nothing for the other controls. Until it is there, Ctrl+Enter does nothing on a control, as today.
