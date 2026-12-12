# 2026-12-11: phase 7, second pass (phase7-rerun)

Phase 7 re-proved on today's main (07e5e3e, matrix format 12) after the audit and its fix pass, on the Dell rebuilt from every main (brief: Phase-7-rerun-brief-2026-12-11).

## Done

- **7.6, the exit check** (`docs/exit-check.md`): re-run row by row; no row failed. clean build with 0 warnings, 7/7 tests passed (`--no-tests=error`, nested headless KWin under `flock -o`), e2e 3 passed and 0 skipped (first-test, overlay-gesture, menubar-alt). A new section, "Since 7 December", lists the rows the audit changed, with their tests: Meta closes an open pie, Meta+Alt+T, Alt over any normal window, Alt held over an open pie, touch hold by event times, dropped strokes cancelled, lost `--notify`, clickfinger. Hand check 14 had gone out of date with LW-72 (Qt apps keep their menu bars in the window, and Alt opens those too) and is corrected. Hand checks 43 to 46 are new.
- **7.1, accessibility** (`docs/accessibility.md`): the keyboard and AT-SPI paths still pass (Meta, Meta+Alt+T, Alt's menu-bar pie, Shift+F10 and the Menu key: router `table`, area tests, e2e.first-test and e2e.menubar-alt). The table gains the Meta+Alt+T row, and the Alt row now covers any normal window. Input has no surface of its own to give a role.
- **7.2, crash recovery:** not applicable. Input owns no long-running process. Its two KWin scripts restart with KWin, and tick-tock-first-test is milestone M1's prototype.
- **7.5, artbook rows the audit touched:** input has no `docs/artbook-walk.md`. Clickfinger matches: the session sets it (tick-tock-shell `session/xdg/kcminputrc`); a real touchpad needs hand checks 46 and 13. "Meta closes an open pie" matches for home (input#40, area `metaClosesAnOpenPie`). For the other pies, home-search's KWin script now asks `org.ticktock.ActivePie` first (LW-74); hand check 44.
- The menu-bar Alt script's header comment no longer says "for apps that export it".

## Next

Nothing of input's is open. Development resumes from the plan.

## Open points

Unchanged (`docs/status.md`, Open points).

## Interface needs

None.
