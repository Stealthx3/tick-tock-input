# A pie opened by a key does not aim at the resting mouse (2026-12-18, branch `fix/resting-pointer`)

Found while going through the file pie. The Menu key on a file opens its pie at the file, and the pie at once pointed at the slice nearest the mouse, wherever that lay; the arrow keys went on from there, so the same keys did something else each time, and Enter at once opened that slice.

- **The cause:** a context pie has a surface of its own, where the pointer is reported for the first time. With no place to compare with, that counted as motion. Pies on a surface that stays were fixed before (`aStillPointerIsNoInputWhenAKeyOpensThePie`).
- **The fix:** `PieInputArea.openedByKey()`, called by the host as it opens the pie: the first place the pointer is found at is where it rests. Any move after that is the mouse's again.
- **Test:** `whereThePointerRestsIsNoInputOnANewSurface`.

## Open points

None.

## Interface needs

- Additive: `openedByKey()`. tick-tock-context-pies calls it for the Menu key and Shift+F10 (its branch `fix/resting-pointer`).
