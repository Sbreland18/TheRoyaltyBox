# Phase 1 wrap-up: headless boot (2026-12-15)

| Item | bigbumpin | pocketbikeracer | sneakking | Where |
| :--- | :--- | :--- | :--- | :--- |
| `<game>_boot_reaches_main_loop` (300 swaps) | pass, 25 s | pass, 17 s | pass, 21 s | `runtime/bk_runtime.cmake` |
| `<game>_boot_reaches_front_end` | `w_frontend_fetm.xen` at 3.9 s | `attract_` movie at ~50 s | `l_kingme_frontendsector.xen` at 2.0 s | `runtime/bk_runtime.cmake` |
| 1,800-swap stability | runs to 200 s (front end, attract level `lms_broiler`, back to press-start) | stable | stable | `docs/phase1-boot.md` |
| Stub imports hit during boot | 0 | 0 | 0 | |
| Guest clock vs wall clock | | | 1.0000 (14 intervals) | `docs/phase1-boot.md` |

Shared runtime fixes (each from that title's own logs, after Xenia): `MmQueryStatistics`, title
module handle + `XexGetModuleSection`, `XamLoader*LaunchData`, user APCs and file completion
APCs, the 0xE0000000 physical view, the 50 MHz timebase (fork `92050e3` emits
`PPC_QUERY_TIMEBASE()`), exit code 6 for a dashboard quit, `guest_memory_views` ctest.

## Not done

* Big Bumpin' runs at ~12 swaps/s headless (~6/s in its attract level) against ~12–19 for
  the others: null-GPU / headless pacing, to measure again with the real GPU in Phase 2.
* `cache:` is not mapped; `\Device\Harddisk0\partition0` and the disc write test fail as on
  Xenia. None blocks boot.
* `XMsgInProcessCall(app 0xFC)` and Pocketbike Racer's repeated `XMsgStartIORequest(app 0xFA)`
  are unhandled: Phase 3 stub audit.
* Kernel comments still quote Condemned 2 call sites (`docs/open-items.md`).
* mftb ignores paused time (only `Kernel::GuestTimebase()` does), as in the Condemned 2 runtime;
  revisit with the Phase 4 focus-pause hooks.

## Questions for the owner

* None for Phase 1.
