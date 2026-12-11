# 2026-12-11: cross-repository follow-ups (crossrepo-followups)

Three follow-ups the integration session sent to every component after pins round 22.

## Done

- **Strict string casts for every target.** `QT_NO_CAST_FROM_ASCII`, `QT_NO_CAST_TO_ASCII` and `QT_NO_URL_CAST_FROM_STRING` are defined in the top-level `CMakeLists.txt` (and in `tests/consumer`), tests included. ECM's `KDECompilerSettings` already set them, so nothing needed fixing. Defining them here keeps them on whatever settings level ECM brings, so this project's Arch CI catches what only Debian 13 caught for timepiece#125 and pie-engine#100.
- **A lost settings notification no longer leaves the zoom switches stale.** `PieInputArea` watches `ticktockrc [Input]` with a `KConfigWatcher`. KConfig sends `ConfigChanged` asynchronously, and `kwriteconfig6 --notify` exits right after (table#117), so the signal can be lost. A lost signal used to leave a switched-off input zooming until the next area was made. Now the area checks the file's modification time as a scroll, pinch, trigger or key comes in (the events a zoom switch gates), and reads the file again if it changed. Test: `pieinputarea zoomSettingsFromTicktockrc` writes with no notification and checks that the same area follows. Nothing else here watches config: the KWin scripts (menu-bar Alt, overlay gesture, first test) read none, and this project's e2e never writes with `--notify`.
- **Status files.** From now on each PR adds its own entry here, `docs/status/<YYYY-MM-DD>-<short-branch>.md`. `docs/status.md` keeps its history, which is no longer added to.
- **CLAUDE.md follows the new convention** (the maintainer's decision, Decisions-answered-2026-12-01): the two lines that said to update `docs/status.md` now say to write the PR's own file in `docs/status/`. The lines about reading `docs/status.md` are unchanged.

## Next

Nothing of input's is open from the audit fix pass. Development resumes from the plan.

## Open points

Unchanged (`docs/status.md`, Open points).

## Interface needs

None.
