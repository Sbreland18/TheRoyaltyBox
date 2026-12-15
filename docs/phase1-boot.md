# Phase 1: headless boot

Runner exit codes: 0 milestone reached, 2 crash, 3 unmapped indirect call, 4 watchdog,
5 bugcheck, **6 the title quit to the dashboard** (`XamLoaderTerminateTitle` /
`XamLoaderLaunchTitle`), so a boot test that ends there fails.

## Pocketbike Racer (`pocketbikeracer`)

* Verified (dev PC, RTX 5090, `PocketbikeRacerHeadless <xex> --game-dir … --timeout 40
  --exit-after-swaps 300`, scratch save/mods/log folders): exit 0 after 17.2 s, "Milestone
  reached: VdSwap count 300". No stub imports hit.

## Big Bumpin' (`bigbumpin`) and Sneak King (`sneakking`)

Both stopped at the same start-up steps (shared XAPI start-up code; every address below was
read from that title's own log):

| Step | Big Bumpin' | Sneak King | Fix |
| :--- | :--- | :--- | :--- |
| `MmQueryStatistics` failed (stub) | lr 0x8212F424 | lr 0x820D36F4 | Implemented after Xenia |
| `XexGetModuleHandle(NULL)` failed, then `XexGetModuleSection(0, "sig")` | lr 0x8212F37C / 0x820AB3E8 | lr 0x820D35BC / 0x82096698 | Title module handle + resource lookup ("sig": BB 0x82739580, SK 0x82692E00, 336 bytes) |
| Then quit to the dashboard (`XamLoaderLaunchTitle("")`) | lr 0x821282CC | lr 0x820BB83C | gone after the two fixes |
| `NtQueueApcThread` to thread 2 failed (stub), then thread 13 called a null callback (exit 3) | lr 0x820A98FC; bctrl 0x820C8C2C in sub_820C8B38 | lr 0x820969D4; bctrl 0x820B3E04 in sub_820B3D10 | User APCs queued and delivered at alertable waits (after Xenia) |
| `NtReadFile` completion APC not delivered (first package read: BB `w_apploadingscreen_fetm.xen`, routine 0x8212F721; SK `w_gameboot_fetm.xen`, routine 0x820D3A59; low bit = flag) | lr 0x8212F7D0 | lr 0x820D3B08 | Queued to the reading thread after the read, as Xenia |
| Thread 13 called a null callback: its command list was written through 0xE0000000 (BB phys 0x18BEE100, SK 0x18BF1C00) and read through 0xC0000000, and the 0xE0000000 view was separate memory | bctrl 0x820C8C2C in sub_820C8B38 | bctrl 0x820B3E04 in sub_820B3D10 | 0xE0000000 view now maps the shared physical section from offset 0x1000 (`guest_memory_views` ctest) |
| Loading stopped after the first package: the read-completion callback throttles to 100 MB/s with `((bytes>>10)*((freq/rate)<<10) - elapsed) * 1000 / freq`; with the TSC (3.69 GHz) as timebase the 64-bit wrap gave a 709,034 s Sleep, at 50 MHz it is negative (no sleep) | Sleep at lr 0x820AB628 in the APC of 0x8212A9E8 | Sleep at lr 0x820D4F00 in sub_820BDEF0 (rate at 0x82581C5C) | mftb and KeQueryPerformanceFrequency use a 50 MHz timebase (TSC scaled; fork emits `PPC_QUERY_TIMEBASE()`) |

With a local 50 MHz test, Sneak King opened 17 packages (first front end
`l_kingme_frontendsector.xen`) and Big Bumpin' 23 (`w_frontend_fetm.xen`).

## Start-up probes that fail, as expected

* `\Device\Harddisk0\partition0` (raw partition header read): path not found, the title takes
  its error path. `cache:\`: not mapped, error path. `d:\_T_E_S_T.___` (disposition 5): access
  denied on the read-only disc. None of them blocks loading.
* `XMsgInProcessCall(app 0xFC, 0x00058006)` in BB/SK and `XMsgStartIORequest(app 0xFA,
  0x0007000C)` about 5 times a second in Pocketbike Racer (XMP music player) are "not handled"
  (0x80004005): to look at in the Phase 3 stub audit.
