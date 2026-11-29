# Status

## Milestone M0 (Groundwork): done, in review

Pull request from branch `m0-groundwork`:

- CMake skeleton with the layer split (plan section 4): a core target (`src/core`, `TickTock::InputCore`, C++ standard library only), a renderer QML module (`src/renderer`, `org.ticktock.input` on Qt Quick, linking the core). All of it is a placeholder: the core only reports its version, and the QML module only exposes it as `ModuleInfo.coreVersion`.
- One placeholder test (`tick-tock-input.core.version`).
- An exported, versioned CMake package: `find_package(TickTockInput 0.1 REQUIRED)`; `tests/consumer` checks it after install.
- CI: `plasma-free` jobs on Arch Linux containers, and a REUSE lint job.
- Build and test commands in `CLAUDE.md`; workstation standards (lab, PII, phone alerts) set up.

Checked in the lab guest (2026-11-29): builds and passes its test on its own and inside the tick-tock-shell integration build, with no Plasma installed; the installed package is found by `tests/consumer`.

## Next

M1 with the pie engine (Prompt 2): intents and the release 1 desktop rows of the matrix as data, switching mode when the active input changes.

## Open points

- See the release 1 plan, section 10, for design points this component touches.
- Placeholder names chosen at M0 by the integration session, not by a design document: CMake package `TickTockInput`, targets `TickTock::InputCore`, QML URI `org.ticktock.input`. To confirm or rename before other projects depend on them.
- Toolchain minimums (CMake 3.24, Qt 6.8, KDE Frameworks 6.13) are the lowest that Debian 13 brings; whether release 1 needs lower or higher ones follows from the 6.6 LTS question (plan section 10).
- Host code for KWin's gesture handlers will be a packaged KWin script (no compiled plugin); M0 has no host target yet.

## Interface needs

- None recorded yet.
