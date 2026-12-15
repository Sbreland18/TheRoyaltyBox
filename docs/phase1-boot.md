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
