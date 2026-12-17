//! The three titles and the files each title's dump must hold (path inside the Xbox 360 game
//! partition, size and SHA-256), for the unified launcher's per-game verification (CLAUDE.md
//! §1, §11.2). Facts only, as recorded in docs/phase0.md; no game data. The file lists are in
//! manifest_files.rs, written by launcher/tools/make_manifest.py from each disc's Phase 0 report.

#[derive(Debug)]
pub struct DumpFile {
    pub path: &'static str,
    pub size: u64,
    pub sha256: &'static str,
}

mod files {
    use super::DumpFile;
    include!("manifest_files.rs");
}

/// default.xex, the quick check and the title's identity.
pub const XEX: &str = "default.xex";

/// One executable on a disc: what tools/xex_unpack.py makes of it, and where it is recompiled.
#[derive(Debug)]
pub struct Exe {
    /// The xex's stem on the disc: `default` or `CharacterTool`.
    pub stem: &'static str,
    /// Its folder in tools/ (config.toml, switch_tables.toml) and in the recompiled code.
    pub recomp: &'static str,
    /// Its CMake name: the game is `<target>Recomp`.
    pub target: &'static str,
    /// SHA-256 of `<stem>_unpacked.xex` (docs/phase0.md; the CharacterTool ones measured the same way).
    pub unpacked_sha256: &'static str,
}

impl Exe {
    pub fn xex_name(&self) -> String {
        format!("{}.xex", self.stem)
    }
    pub fn unpacked_name(&self) -> String {
        format!("{}_unpacked.xex", self.stem)
    }
}

#[derive(Debug)]
pub struct Title {
    /// The folder name everywhere: tools/<id>, source/<id>, recomp/<id>.
    pub id: &'static str,
    pub name: &'static str,
    /// A line for the Combo Tray card.
    pub tagline: &'static str,
    pub title_id: &'static str,
    /// The CMake switch that builds it (BK_BUILD_<ID>).
    pub cmake_switch: &'static str,
    /// The game first; a disc's second executable after it.
    pub exes: &'static [Exe],
    pub files: &'static [DumpFile],
}

impl Title {
    pub fn xex(&self) -> &'static DumpFile {
        self.files.iter().find(|f| f.path == XEX).expect("every title lists default.xex")
    }
    pub fn total_size(&self) -> u64 {
        self.files.iter().map(|f| f.size).sum()
    }
    /// The game's executable name (no extension): BigBumpinRecomp, ...
    pub fn game_target(&self) -> String {
        format!("{}Recomp", self.exes[0].target)
    }
}

pub static TITLES: [Title; 3] = [
    Title {
        id: "bigbumpin",
        name: "Big Bumpin'",
        tagline: "Bumper-car brawls in the arena",
        title_id: "4D538801",
        cmake_switch: "BK_BUILD_BIGBUMPIN",
        exes: &[
            Exe { stem: "default", recomp: "bigbumpin", target: "BigBumpin", unpacked_sha256: "ADB3AECDF63EAAC6C8191CAE56112D7422443C678085512AF3CA7EBC10144880" },
            Exe {
                stem: "CharacterTool",
                recomp: "bigbumpin_chartool",
                target: "BigBumpinCharacterTool",
                unpacked_sha256: "727B9B99B1EFD0F946D7F76B6DE420C2FBDE1388616BD9A7FE7EC1F2A9114FFD",
            },
        ],
        files: files::BIGBUMPIN,
    },
    Title {
        id: "pocketbikeracer",
        name: "Pocketbike Racer",
        tagline: "Mini-moto racing, flat out",
        title_id: "4D538803",
        cmake_switch: "BK_BUILD_POCKETBIKERACER",
        exes: &[
            Exe {
                stem: "default",
                recomp: "pocketbikeracer",
                target: "PocketbikeRacer",
                unpacked_sha256: "F2FED398CA1CA586347872FF7D09CE775692271A4A33F4BEAE80B64FECB9C46E",
            },
            Exe {
                stem: "CharacterTool",
                recomp: "pocketbikeracer_chartool",
                target: "PocketbikeRacerCharacterTool",
                unpacked_sha256: "8B34C0FF5FFA7DB286BA76D84FDA166709C71AE9011DBAAF39991E91BDA2B31D",
            },
        ],
        files: files::POCKETBIKERACER,
    },
    Title {
        id: "sneakking",
        name: "Sneak King",
        tagline: "Midnight stealth deliveries",
        title_id: "4D538802",
        cmake_switch: "BK_BUILD_SNEAKKING",
        exes: &[Exe { stem: "default", recomp: "sneakking", target: "SneakKing", unpacked_sha256: "8BD6C04D0438DAFF3129469881B6EE6AA31BBBA81573066217C6654EF1096C61" }],
        files: files::SNEAKKING,
    },
];

pub fn by_id(id: &str) -> Option<&'static Title> {
    TITLES.iter().find(|t| t.id == id)
}

/// The smallest of the three dumps: a disc image smaller than it holds none of them.
pub fn smallest_total() -> u64 {
    TITLES.iter().map(Title::total_size).min().unwrap_or(0)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn titles_are_whole() {
        for t in &TITLES {
            assert!(!t.files.is_empty(), "{}", t.id);
            assert_eq!(t.files.iter().filter(|f| f.path == XEX).count(), 1, "{}", t.id);
            for f in t.files {
                assert_eq!(f.sha256.len(), 64, "{} {}", t.id, f.path);
                assert!(f.sha256.chars().all(|c| c.is_ascii_hexdigit()), "{} {}", t.id, f.path);
                assert!(!f.path.starts_with('/') && !f.path.contains('\\') && !f.path.contains(".."), "{} {}", t.id, f.path);
            }
            for e in t.exes {
                assert_eq!(e.unpacked_sha256.len(), 64, "{} {}", t.id, e.stem);
                assert!(t.files.iter().any(|f| f.path == e.xex_name()), "{} has no {}", t.id, e.xex_name());
            }
            assert_eq!(by_id(t.id).map(|x| x.title_id), Some(t.title_id));
        }
        // docs/phase0.md: the packed default.xex of each disc.
        assert!(TITLES[0].xex().sha256.starts_with("001278B18EBB"));
        assert!(TITLES[1].xex().sha256.starts_with("6ED29E939968"));
        assert!(TITLES[2].xex().sha256.starts_with("A613C183751D"));
        // Each default.xex is told apart by its size alone (the scan's quick check).
        let mut sizes: Vec<u64> = TITLES.iter().map(|t| t.xex().size).collect();
        sizes.sort();
        sizes.dedup();
        assert_eq!(sizes.len(), 3);
    }
}
