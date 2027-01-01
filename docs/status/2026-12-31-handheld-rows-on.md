# The handheld's rows are on by default on a handheld (2026-12-31, branch `feat/handheld-rings`)

**This merges last:** after tick-tock-pie-engine, the five surfaces (tick-tock-timepiece, tick-tock-home-search, tick-tock-context-pies, tick-tock-notifications, tick-tock-shell) and tick-tock-table. Before that, some pies on a handheld would open as node chains and change to rings on the way.

- **`DefaultRowsDevice` is `auto`:** on a PC handheld a finger's submenus are child rings. `TICKTOCK_INPUT_DEVICE=desktop` turns that off. Other machines keep the desktop's rows.
- **A new pie hears the mode of the input that first touches it,** also when that input was the active one already. Before, a pie opened without naming its input stayed a node chain for a finger that had been used before. It is said only where the pointing inputs' modes differ, so never on a desktop.
- **A hover at the finger is not the mouse.** Qt Quick also reports a hover where a finger is, when another item holds its stroke. That made the mouse the active input and turned a finger's rings into a node chain. This holds on a desktop too; there it only corrects which input counts as active.

`docs/matrix-data.md`, "Devices".

**Tests:** `core.router` `aNewPieHearsTheModeAgain`, `handheldByDefaultOnAHandheld`; `renderer.pieinputarea` `handheldRowsOnAHandheld`, `handheldPieFollowsTheInputInUse`. Each has its desktop half.

**Open points**

- A handheld's trackpad that reaches the surface as a mouse still opens node chains; one that Qt reports as a touchpad opens rings.
- Not tried on a real Steam Deck or with a real touch screen.
