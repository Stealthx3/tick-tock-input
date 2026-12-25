# Every e2e session keeps one fake input device (2026-12-25, branch `test/hold-pointer`)

tick-tock-table#141 and tick-tock-home-search#130 fixed two flakes with one cause: the nested KWin has no input device of its own. Each `ticktock-fake-input` call adds a fake device (pointer, keyboard and touch) and removes it about 100 ms after its last event, so the seat gains and loses its pointer with every call. Qt then destroys and makes again its `wl_pointer` each time. It may drop an event it has not handed on yet (#141), and KWin sends the new pointer an old enter serial (#130).

- **Change (test only):** `first-test`, `control-keys`, `new-window`, `overlay-gesture` and `menubar-alt` each start one `ticktock-fake-input sleep 600000` before their programs, as a computer keeps its mouse. It is killed with the session's other pids. The calls then only move, click and press keys.
- **What the client sees** (`first-test` with `TICKTOCK_WAYLAND_DEBUG=1`, Ubuntu 26.10 image): before, the app got 9 `wl_seat.capabilities` events and bound and released 2 `wl_pointer`s. Now it gets 1 event and binds 1 `wl_pointer`, which it never releases.
- **Runs:** the whole-shell build (tick-tock-shell main, each component at its main with this branch), in the shell CI's Ubuntu 26.04 and 26.10 images. Per image: 3 unlimited runs, 1 run held to two CPUs and 1 to one CPU. All five input e2e tests passed in every run (5 runs per image, 10 in all, with up to ten other e2e containers running beside them). No holder is left after a session ends (`first-test`'s own check of what outlives the session passes, and no fake-input process was left in the container).
- **Users:** not affected; a real seat keeps its mouse.

Open points: none. Interface needs: none.
