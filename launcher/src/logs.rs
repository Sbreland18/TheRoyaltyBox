//! Save All Logs (CLAUDE.md §5.6): one `.zip` for a bug report.
//!
//! It holds:
//! * the launcher's own log (`<data>\logs\launcher.log`, written by [`note`]), its build logs
//!   and each run's console log (`<data>\logs`);
//! * every game's own log beside its executable (`bigbumpin.log`, `pocketbikeracer.log`,
//!   `sneakking.log`, kernel/runner.cpp) and crash dumps there (`*.dmp`);
//! * each profile's settings files per title (graphics.ini, bindings.ini, audio.ini) and each
//!   title's mod order (mods.txt); never saves;
//! * `diagnostic.txt`: the hardware diagnostic, the mode, the profiles, the modules and the
//!   active mods.
//!
//! Nothing from the games' own files goes in.

use std::fs;
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use zip::write::SimpleFileOptions;

fn add_file(zip: &mut zip::ZipWriter<fs::File>, name: &str, path: &Path) -> io::Result<()> {
    zip.start_file(name, SimpleFileOptions::default()).map_err(io::Error::other)?;
    io::copy(&mut fs::File::open(path)?, zip)?;
    Ok(())
}

/// Appends a time-stamped line to the launcher's own log (`<data>\logs\launcher.log`),
/// starting it afresh past 1 MB. Failures are ignored: the log never stops the launcher.
pub fn note(root: &Path, text: &str) {
    let dir = root.join("logs");
    let path = dir.join("launcher.log");
    if fs::metadata(&path).is_ok_and(|m| m.len() > 1 << 20) {
        let _ = fs::rename(&path, dir.join("launcher.old.log"));
    }
    let secs = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    let (day, t) = (secs / 86_400, secs % 86_400);
    let line = format!("[day {day} {:02}:{:02}:{:02} UTC] {text}\n", t / 3600, t / 60 % 60, t % 60);
    let _ = fs::create_dir_all(&dir).and_then(|_| fs::OpenOptions::new().create(true).append(true).open(&path)?.write_all(line.as_bytes()));
}

/// Writes the bundle to `out`; returns how many files went in. `game_dirs` are the folders of
/// the games' executables, each with its title id (for its log's name).
pub fn bundle(out: &Path, root: &Path, game_dirs: &[(&str, PathBuf)], diagnostic: &str) -> io::Result<usize> {
    let mut zip = zip::ZipWriter::new(fs::File::create(out)?);
    let mut n = 0;
    zip.start_file("diagnostic.txt", SimpleFileOptions::default()).map_err(io::Error::other)?;
    zip.write_all(diagnostic.as_bytes())?;
    n += 1;
    if let Ok(entries) = fs::read_dir(root.join("logs")) {
        for e in entries.flatten() {
            let name = e.file_name().to_string_lossy().to_string();
            if e.path().is_file() && (name.ends_with(".log") || name.ends_with(".txt")) {
                add_file(&mut zip, &format!("logs/{name}"), &e.path())?;
                n += 1;
            }
        }
    }
    if let Ok(profiles) = fs::read_dir(root.join("profiles")) {
        for p in profiles.flatten() {
            let profile = p.file_name().to_string_lossy().to_string();
            // Each title's own config folder (and the older shared one).
            let mut configs = vec![(String::new(), p.path().join("config"))];
            configs.extend(crate::manifest::TITLES.iter().map(|t| (format!("{}/", t.id), p.path().join(t.id).join("config"))));
            for (sub, dir) in configs {
                for ini in ["graphics.ini", "bindings.ini", "audio.ini"] {
                    let path = dir.join(ini);
                    if path.is_file() {
                        add_file(&mut zip, &format!("profiles/{profile}/{sub}{ini}"), &path)?;
                        n += 1;
                    }
                }
            }
            for t in &crate::manifest::TITLES {
                let mods = p.path().join(t.id).join("mods.txt");
                if mods.is_file() {
                    add_file(&mut zip, &format!("profiles/{profile}/{}/mods.txt", t.id), &mods)?;
                    n += 1;
                }
            }
        }
    }
    // The games' own logs and crash dumps; the games share one folder, so each file once.
    let mut seen = std::collections::HashSet::new();
    for (id, dir) in game_dirs {
        let log = dir.join(format!("{id}.log"));
        if log.is_file() {
            add_file(&mut zip, &format!("games/{id}.log"), &log)?;
            n += 1;
        }
        if !seen.insert(dir.clone()) {
            continue;
        }
        for e in fs::read_dir(dir).into_iter().flatten().flatten() {
            let name = e.file_name().to_string_lossy().to_string();
            if name.to_ascii_lowercase().ends_with(".dmp") {
                add_file(&mut zip, &format!("crash/{name}"), &e.path())?;
                n += 1;
            }
        }
    }
    zip.finish().map_err(io::Error::other)?;
    Ok(n)
}

/// Where the bundle goes: the user's Desktop, else the data folder.
pub fn default_target(root: &Path) -> PathBuf {
    let stamp = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    let name = format!("BKTrilogy-logs-{stamp}.zip");
    std::env::var_os("USERPROFILE").map(|h| PathBuf::from(h).join("Desktop")).filter(|d| d.is_dir()).unwrap_or_else(|| root.to_path_buf()).join(name)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn bundle_has_logs_and_settings_but_no_saves() {
        let root = std::env::temp_dir().join("bk_launcher_logs");
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("logs")).unwrap();
        fs::write(root.join("logs").join("build-1.log"), b"build").unwrap();
        let p = root.join("profiles").join("Default");
        fs::create_dir_all(p.join("config")).unwrap();
        fs::create_dir_all(p.join("saves")).unwrap();
        fs::write(p.join("config").join("graphics.ini"), b"Preset = high").unwrap();
        fs::create_dir_all(p.join("sneakking").join("config")).unwrap();
        fs::write(p.join("sneakking").join("config").join("graphics.ini"), b"Preset = ultra").unwrap();
        fs::write(p.join("saves").join("slot1.sav"), b"secret progress").unwrap();
        fs::write(p.join("sneakking").join("mods.txt"), b"Crown HUD").unwrap();
        let game = root.join("game");
        fs::create_dir_all(&game).unwrap();
        fs::write(game.join("SneakKingRecomp-crash.dmp"), b"dump").unwrap();
        fs::write(game.join("sneakking.log"), b"[KERNEL] sneakking").unwrap();
        fs::write(game.join("bigbumpin.log"), b"[KERNEL] bigbumpin").unwrap();
        note(&root, "launcher started");
        let out = root.join("bundle.zip");
        let dirs: Vec<(&str, PathBuf)> = crate::manifest::TITLES.iter().map(|t| (t.id, game.clone())).collect();
        assert_eq!(bundle(&out, &root, &dirs, "GPU: test").unwrap(), 9);
        let mut z = zip::ZipArchive::new(fs::File::open(&out).unwrap()).unwrap();
        let names: Vec<String> = (0..z.len()).map(|i| z.by_index(i).unwrap().name().unwrap().to_string()).collect();
        assert!(names.contains(&"diagnostic.txt".to_string()));
        assert!(names.contains(&"logs/build-1.log".to_string()));
        assert!(names.contains(&"profiles/Default/sneakking/graphics.ini".to_string()));
        assert!(names.contains(&"profiles/Default/graphics.ini".to_string()));
        assert!(names.contains(&"crash/SneakKingRecomp-crash.dmp".to_string()));
        assert!(names.contains(&"logs/launcher.log".to_string()));
        assert!(names.contains(&"games/sneakking.log".to_string()) && names.contains(&"games/bigbumpin.log".to_string()));
        assert!(names.contains(&"profiles/Default/sneakking/mods.txt".to_string()));
        assert!(!names.iter().any(|n| n.contains("sav")), "{names:?}");
    }
}
