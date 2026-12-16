# 2026-12-16: Space runs an open control's main action (control-primary)

## Done

- **Matrix format 14, the `primary` intent** (decided by the integration session on 2026-12-16): with a control open, Space runs the control's own main action, such as the music control's play or pause, also while a pill is aimed. `IntentKind::Primary`; `PieInputArea` calls the controller's `primaryAction()` if it has one.
- **Not Enter's `select`:** that would close a dial and pick on the reel. A control without a main action ignores Space, as today. The key is always held, and a held Space acts once.
- **Unchanged:** Enter, Tab, typing, and Space with a pie and no control open.
- **Tests:** router and area `spaceRunsAControlsMainAction`, the version tests, and Space in `e2e.control-keys`.
- **Run** in the local Ubuntu 26.04 image (`ticktock-dev:ubuntu-plasma`, host layer included): 0 warnings, 7/7 passed, e2e 4 passed and 0 skipped. Not run on the Dell.

## Next

Nothing of input's is open. Development resumes from the plan.

## Open points

- Closes "Space on an open control" from `2026-12-16-control-stops.md`.
- Others unchanged (`docs/status.md`, Open points).

## Interface needs

- tick-tock-controls' `ControlHost`: `Q_INVOKABLE void primaryAction()`, passed to the music control (play or pause) and doing nothing for the other controls. Until it is there, Space does nothing, as today.
