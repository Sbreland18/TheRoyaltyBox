//! The files each title's dump must hold (path inside the Xbox 360 game partition, size and
//! SHA-256), for the unified launcher's per-game verification (CLAUDE.md §1, §11.2). Facts only,
//! as recorded in docs/phase0.md; no game data. Empty until the Phase 0 extraction of each disc
//! is hashed; the single-game Condemned 2 list this launcher came with was removed (CLAUDE.md §3).
//! Phase 7 turns this into one list per title (bigbumpin, pocketbikeracer, sneakking).

pub struct DumpFile {
    pub path: &'static str,
    pub size: u64,
    pub sha256: &'static str,
}

/// default.xex, the quick check.
pub const XEX: &str = "default.xex";

pub const FILES: &[DumpFile] = &[];


pub fn total_size() -> u64 {
    FILES.iter().map(|f| f.size).sum()
}
