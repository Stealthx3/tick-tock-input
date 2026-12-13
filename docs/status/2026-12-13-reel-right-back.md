# 2026-12-13: right-click on an open control goes back (reel-right-back)

## Done

- **The maintainer's decision of 13 December 2026:** "Right clicking on the A-Z reel activates the context menu for that item, and doesn't 'Go back' to the previous slice. I think I'd rather have it go back." On an open control (the A-Z reel, a dial), the mouse's right-click and the touchpad's two-finger tap now give `back` when the button is let go, not `item-context`. Two rows (`release right`, `when: control`) sit just ahead of the open-pie rows in `data/desktop-release1.json`.
- **Unchanged:** the Menu key, Shift+F10, the pen's barrel and a touch hold still give the item's context on a control, so keyboard, pen and touch can open the marked item's pie. Controls' "more" corner orbit (controls#76) opens it for the mouse. On an open pie with no control, right-click still gives the item's context.
- **No format bump:** the rows use names format 2 already has (`when: control`, `back`), so the format stays at version 12 and readers need no change. `docs/matrix-data.md` documents it under "Gaps filled in the data".
- **Test:** router `rightClickOnAControlGoesBack` (right-click and two-finger tap on a control → back; with no control → item context; Menu, Shift+F10, barrel and touch hold on a control → item context). Dell (`~/tt-work/dell-slot`, nested headless KWin, `--no-tests=error`): 0 warnings, 7/7 passed, e2e 3 passed and 0 skipped.

## Next

Nothing of input's is open. Development resumes from the plan.

## Open points

- Scoped to controls, as asked. If the maintainer means right-click to go back on every open pie (not only on a control), that is a wider change. On a pie it would take the mouse's way to an app slice's app-icon pie (the decision of 2 December 2026), so it is raised to the integration session, not settled here.
- Others unchanged (`docs/status.md`, Open points).

## Interface needs

None. The matrix format is unchanged. tick-tock-controls already handles `back` on its controls.
