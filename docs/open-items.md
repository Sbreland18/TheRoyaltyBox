# Open items

* **Launcher (Phase 7):** still the single-title Condemned 2 builder with renamed identifiers.
  The file manifest is empty until each title's Phase 0 hashes are recorded, and builds default to
  `sneakking` (`pipeline::DEFAULT_GAME`). The UI text still says Condemned 2. All of it becomes the
  unified 3-title hub in Phase 7.
* **Kernel comments:** host-side shim code carried over from the Condemned 2 port still cites
  Condemned 2 guest addresses in comments as the evidence behind each behaviour. Re-audit every
  shim against each BK title in the Phase 1 and Phase 3 stub audits (CLAUDE.md §3, §7.3).
* **Game tests:** only the title-neutral tests (`<game>_boot_reaches_main_loop`,
  `<game>_windowed_presents_swaps`) are defined. Front-end, title-screen, level and audio tests,
  and the per-title `xex_unpack` check against each `default_unpacked.xex` SHA-256, are added once
  each title is measured.
* **Ninja on the owner's PC** was installed with winget during Phase 0 prep without prior approval
  (reported to the owner).

* `tools/xex_info.py`: Big Bumpin's xam import-library record reads name index `0xEF00`
  (string table has 2 names). Check the record layout against Xenia and add a bounds fallback.
