//! Moving an older install's shared mod library into the per-game ones (round 64).
//!
//! Before the trilogy launcher there was one library, `<data>\mods\<name>`, and one load
//! order per profile, `<profile>\mods.txt`. Now each game has its own
//! (`<data>\games\<title>\mods`, `<profile>\<title>\mods.txt`; tools_ui::mods_scope). This
//! module guesses each old mod's game and moves it on the player's word:
//!
//! * by its files' paths: a mod is laid out like the game's folder, so a file that only one
//!   title's dump has (the manifest's paths, manifest_files.rs), or a top folder only one
//!   title has, names that title;
//! * else by its name ("sneak", "bump", "pocketbike", "pbr", ...);
//! * else it is left for the player to choose in the Mods & Tools page.
//!
//! A moved mod that was active in a profile stays active there: it is added to the end of the
//! profile's list for its game and taken out of the old list. "Move all guessed" moves them
//! in the active profile's old load order, so that order carries over.

use crate::manifest::{TITLES, Title};
use std::fs;
use std::io;
use std::path::{Path, PathBuf};

pub struct OldMod {
    pub name: String,
    /// The guessed title, and why.
    pub guess: Option<(&'static Title, String)>,
}

pub fn old_library(root: &Path) -> PathBuf {
    root.join("mods")
}

fn files_under(dir: &Path, base: &Path, out: &mut Vec<String>) {
    for e in fs::read_dir(dir).into_iter().flatten().flatten() {
        let p = e.path();
        if p.is_dir() {
            files_under(&p, base, out);
        } else if let Ok(rel) = p.strip_prefix(base) {
            out.push(rel.to_string_lossy().replace('\\', "/").to_ascii_lowercase());
        }
    }
}

fn top_folder(path: &str) -> Option<&str> {
    path.split_once('/').map(|(top, _)| top)
}

/// The title a mod's files or name point to, with the reason.
pub fn guess(name: &str, files: &[String]) -> Option<(&'static Title, String)> {
    // Files: exact paths first, then top folders, each counted only when one title has it.
    let mut paths = [0usize; 3];
    let mut tops = [0usize; 3];
    for f in files {
        let owners: Vec<usize> = (0..3).filter(|&i| TITLES[i].files.iter().any(|d| d.path.eq_ignore_ascii_case(f))).collect();
        if owners.len() == 1 {
            paths[owners[0]] += 1;
        }
        if let Some(top) = top_folder(f) {
            let owners: Vec<usize> =
                (0..3).filter(|&i| TITLES[i].files.iter().any(|d| top_folder(&d.path.to_ascii_lowercase()) == Some(top))).collect();
            if owners.len() == 1 {
                tops[owners[0]] += 1;
            }
        }
    }
    for (counts, what) in [(paths, "files only it has"), (tops, "folders only it has")] {
        let best = (0..3).max_by_key(|&i| counts[i]).unwrap_or(0);
        if counts[best] > 0 && (0..3).filter(|&i| counts[i] == counts[best]).count() == 1 {
            return Some((&TITLES[best], format!("{} of its {what}", counts[best])));
        }
    }
    // Name hints.
    let lower = name.to_ascii_lowercase();
    let hints: [(&str, usize); 8] =
        [("sneak", 2), ("bigbump", 0), ("big bump", 0), ("bumpin", 0), ("bump", 0), ("pocketbike", 1), ("pocket bike", 1), ("pbr", 1)];
    let hit: Vec<usize> = hints.iter().filter(|(h, _)| lower.contains(h)).map(|&(_, i)| i).collect();
    if let Some(&i) = hit.first().filter(|&&i| hit.iter().all(|&j| j == i)) {
        return Some((&TITLES[i], "its name".into()));
    }
    None
}

/// The old library's mods, each with its guess.
pub fn scan(root: &Path) -> Vec<OldMod> {
    let mut mods: Vec<OldMod> = fs::read_dir(old_library(root))
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| e.path().is_dir())
        .map(|e| {
            let name = e.file_name().to_string_lossy().to_string();
            let mut files = Vec::new();
            files_under(&e.path(), &e.path(), &mut files);
            OldMod { guess: guess(&name, &files), name }
        })
        .collect();
    mods.sort_by_key(|m| m.name.to_lowercase());
    mods
}

fn read_list(path: &Path) -> Vec<String> {
    fs::read_to_string(path)
        .unwrap_or_default()
        .lines()
        .map(str::trim)
        .filter(|l| !l.is_empty() && !l.starts_with('#'))
        .map(String::from)
        .collect()
}

/// The order to move mods in: the active profile's old load order, then the rest by name.
pub fn move_order(root: &Path, names: &[String]) -> Vec<String> {
    let profile = crate::setup::profile_dir(root, &crate::setup::active_profile(root));
    let mut order: Vec<String> = read_list(&profile.join("mods.txt")).into_iter().filter(|n| names.contains(n)).collect();
    let rest: Vec<String> = names.iter().filter(|n| !order.contains(n)).cloned().collect();
    order.extend(rest);
    order
}

/// Moves `name` from the old library into `title`'s, with its place in every profile's old
/// load order. Returns the name it has there (a number is added if the name is taken).
pub fn move_mod(root: &Path, name: &str, title: &Title, scope: &Path) -> io::Result<String> {
    let from = old_library(root).join(name);
    if !from.is_dir() {
        return Err(io::Error::other(format!("\"{name}\" is not in the old mods folder")));
    }
    let library = crate::mods::library(scope);
    fs::create_dir_all(&library)?;
    let mut new_name = name.to_string();
    let mut n = 2;
    while library.join(&new_name).exists() {
        new_name = format!("{name} ({n})");
        n += 1;
    }
    fs::rename(&from, library.join(&new_name))?;
    for profile in crate::setup::list_profiles(root) {
        let dir = crate::setup::profile_dir(root, &profile);
        let old = read_list(&dir.join("mods.txt"));
        if !old.iter().any(|m| m == name) {
            continue;
        }
        let title_dir = dir.join(title.id);
        fs::create_dir_all(&title_dir)?;
        let mut list = read_list(&title_dir.join("mods.txt"));
        if !list.contains(&new_name) {
            list.push(new_name.clone());
        }
        crate::mods::save_active(&title_dir, &list)?;
        let rest: Vec<String> = old.into_iter().filter(|m| m != name).collect();
        crate::mods::save_active(&dir, &rest)?;
    }
    // The old folder goes once it is empty.
    let _ = fs::remove_dir(old_library(root));
    Ok(new_name)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn guesses_and_moves_with_the_load_order() {
        let root = std::env::temp_dir().join("bk_launcher_migrate");
        let _ = fs::remove_dir_all(&root);
        let old = old_library(&root);
        // A mod laid out like Big Bumpin's folder: a file only its dump has.
        let only_bb = TITLES[0].files.iter().find(|d| d.path.contains('/') && !TITLES[1..].iter().any(|t| t.files.iter().any(|e| e.path.eq_ignore_ascii_case(d.path)))).unwrap();
        let bb_file = old.join("Arena Pack").join(only_bb.path.replace('/', std::path::MAIN_SEPARATOR_STR));
        fs::create_dir_all(bb_file.parent().unwrap()).unwrap();
        fs::write(&bb_file, b"mod").unwrap();
        // Named for its game, with only material overrides (no paths to go by).
        fs::create_dir_all(old.join("Sneak King HD").join("materials")).unwrap();
        fs::write(old.join("Sneak King HD").join("materials").join("0123abcd.dds"), b"tex").unwrap();
        // Nothing to go by.
        fs::create_dir_all(old.join("Mystery")).unwrap();
        fs::write(old.join("Mystery").join("readme.txt"), b"?").unwrap();
        let profile = crate::setup::ensure_profile(&root, "Default").unwrap();
        crate::mods::save_active(&profile, &["Sneak King HD".into(), "Mystery".into(), "Arena Pack".into()]).unwrap();

        let found = scan(&root);
        let by = |n: &str| found.iter().find(|m| m.name == n).unwrap().guess.as_ref().map(|g| g.0.id);
        assert_eq!(by("Arena Pack"), Some("bigbumpin"));
        assert_eq!(by("Sneak King HD"), Some("sneakking"));
        assert_eq!(by("Mystery"), None);
        assert_eq!(guess("PBR tyres", &[]).map(|g| g.0.id), Some("pocketbikeracer"));
        assert_eq!(guess("sneak bump", &[]).map(|g| g.0.id), None, "two games named: ask");

        let sk = &TITLES[2];
        let scope = root.join("games").join(sk.id);
        // A mod of that name already there: the moved one is numbered.
        fs::create_dir_all(crate::mods::library(&scope).join("Sneak King HD")).unwrap();
        assert_eq!(move_mod(&root, "Sneak King HD", sk, &scope).unwrap(), "Sneak King HD (2)");
        assert!(crate::mods::library(&scope).join("Sneak King HD (2)").join("materials").join("0123abcd.dds").is_file());
        assert_eq!(read_list(&profile.join("sneakking").join("mods.txt")), vec!["Sneak King HD (2)".to_string()]);
        assert_eq!(read_list(&profile.join("mods.txt")), vec!["Mystery".to_string(), "Arena Pack".to_string()]);
        let bb = &TITLES[0];
        move_mod(&root, "Arena Pack", bb, &root.join("games").join(bb.id)).unwrap();
        move_mod(&root, "Mystery", bb, &root.join("games").join(bb.id)).unwrap();
        assert_eq!(read_list(&profile.join("bigbumpin").join("mods.txt")), vec!["Arena Pack".to_string(), "Mystery".to_string()]);
        assert!(!old.exists(), "the emptied old folder is gone");
        assert!(scan(&root).is_empty());
        let names = vec!["b".to_string(), "a".to_string(), "c".to_string()];
        let _ = fs::create_dir_all(&profile);
        crate::mods::save_active(&profile, &["c".into(), "a".into()]).unwrap();
        assert_eq!(move_order(&root, &names), vec!["c", "a", "b"]);
    }
}
