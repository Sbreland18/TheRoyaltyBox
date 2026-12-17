//! "Have It Your Way" (CLAUDE.md §11.1): Display, Graphics, ray tracing, Upscalers and Audio for
//! each game, written into that game's own files in the active profile
//! (`<profile>/<title>/config/graphics.ini`, `audio.ini`), the files the game reads at start
//! (runtime/kernel/port_config.cpp, runtime/audio/audio_settings.cpp). A key the file does not
//! have yet is added; every other line is kept. A game that has not made its files yet gets
//! only these keys, and the game's own defaults fill in the rest.
//!
//! "Sync Graphics & Display Across Trilogy" (launcher.ini `SyncSettings = on`) writes each
//! change to every built game, and turning it on copies the shown game's choices to them.
//!
//! Preset offers auto (the game picks for the GPU at every start, overriding the rows below)
//! and custom (the rows below as set); the levels are chosen in the game's PC Settings.

use std::fs;
use std::io;
use std::path::Path;

pub struct Setting {
    pub file: &'static str,
    pub key: &'static str,
    pub label: &'static str,
    pub group: &'static str,
    pub options: &'static [&'static str],
    /// The game's own default (its default file), shown when the file does not set it.
    pub default: &'static str,
}

const ON_OFF: &[&str] = &["on", "off"];

pub static SETTINGS: [Setting; 15] = [
    Setting { file: "graphics.ini", key: "Preset", label: "Preset", group: "GRAPHICS", options: &["custom", "auto"], default: "custom" },
    Setting { file: "graphics.ini", key: "RenderTier", label: "Rendering tier", group: "GRAPHICS", options: &["auto", "full", "ray_traced", "raster"], default: "auto" },
    Setting { file: "graphics.ini", key: "Borderless", label: "Borderless window", group: "DISPLAY", options: ON_OFF, default: "off" },
    Setting { file: "graphics.ini", key: "VSync", label: "VSync", group: "DISPLAY", options: ON_OFF, default: "on" },
    Setting { file: "graphics.ini", key: "HDR", label: "HDR10", group: "DISPLAY", options: ON_OFF, default: "off" },
    Setting { file: "graphics.ini", key: "AspectRatio", label: "Aspect ratio", group: "DISPLAY", options: &["auto", "16:9", "16:10", "21:9", "32:9"], default: "auto" },
    Setting { file: "graphics.ini", key: "RtShadows", label: "Ray-traced shadows", group: "RAY & PATH TRACING", options: ON_OFF, default: "off" },
    Setting { file: "graphics.ini", key: "RtAo", label: "Ray-traced ambient occlusion", group: "RAY & PATH TRACING", options: ON_OFF, default: "off" },
    Setting { file: "graphics.ini", key: "RtReflections", label: "Ray-traced reflections", group: "RAY & PATH TRACING", options: ON_OFF, default: "off" },
    Setting { file: "graphics.ini", key: "RtGi", label: "Ray-traced global illumination", group: "RAY & PATH TRACING", options: ON_OFF, default: "off" },
    Setting { file: "graphics.ini", key: "RtPathTracing", label: "Path tracing", group: "RAY & PATH TRACING", options: ON_OFF, default: "off" },
    Setting { file: "graphics.ini", key: "Upscaler", label: "Upscaler", group: "UPSCALERS", options: &["off", "fsr", "xess", "dlss"], default: "off" },
    Setting {
        file: "graphics.ini",
        key: "UpscalerMode",
        label: "Upscaler mode",
        group: "UPSCALERS",
        options: &["native", "quality", "balanced", "performance", "ultraperformance"],
        default: "native",
    },
    Setting { file: "audio.ini", key: "Volume", label: "Volume", group: "AUDIO", options: &["1.0", "0.75", "0.5", "0.25", "0.0"], default: "1.0" },
    Setting { file: "audio.ini", key: "DynamicRange", label: "Dynamic range", group: "AUDIO", options: &["home_theater", "headphones", "night"], default: "home_theater" },
];

fn key_of(line: &str) -> Option<&str> {
    let t = line.trim();
    if t.starts_with('#') {
        return None;
    }
    Some(t.split_once('=')?.0.trim())
}

/// A setting's value in a game's config folder (the game's default when the file lacks it).
pub fn read(config: &Path, s: &Setting) -> String {
    fs::read_to_string(config.join(s.file))
        .ok()
        .and_then(|text| {
            text.lines()
                .filter(|l| key_of(l).is_some_and(|k| k.eq_ignore_ascii_case(s.key)))
                .last()
                .and_then(|l| l.split_once('=').map(|(_, v)| v.trim().to_string()))
        })
        .unwrap_or_else(|| s.default.to_string())
}

/// Sets a setting in a game's config folder: its line replaced, or added at the end.
pub fn write(config: &Path, s: &Setting, value: &str) -> io::Result<()> {
    fs::create_dir_all(config)?;
    let path = config.join(s.file);
    let text = fs::read_to_string(&path).unwrap_or_else(|_| "# Written by the BK Trilogy launcher (Have It Your Way); the game adds the rest.\n".into());
    let mut found = false;
    let mut lines: Vec<String> = text
        .lines()
        .map(|l| {
            if key_of(l).is_some_and(|k| k.eq_ignore_ascii_case(s.key)) {
                found = true;
                format!("{} = {value}", s.key)
            } else {
                l.to_string()
            }
        })
        .collect();
    if !found {
        lines.push(format!("{} = {value}", s.key));
    }
    let tmp = path.with_extension("ini.tmp");
    fs::write(&tmp, lines.join("\n") + "\n")?;
    fs::rename(tmp, path)
}

/// Copies every setting from one game's config folder to another's.
pub fn copy_all(from: &Path, to: &Path) -> io::Result<()> {
    for s in &SETTINGS {
        write(to, s, &read(from, s))?;
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn writes_keep_the_rest() {
        let dir = std::env::temp_dir().join("bk_launcher_settings");
        let _ = fs::remove_dir_all(&dir);
        let (a, b) = (dir.join("a"), dir.join("b"));
        let rt = SETTINGS.iter().find(|s| s.key == "RtShadows").unwrap();
        let vol = SETTINGS.iter().find(|s| s.key == "Volume").unwrap();
        // No file yet: the game's default.
        assert_eq!(read(&a, rt), "off");
        write(&a, rt, "on").unwrap();
        assert_eq!(read(&a, rt), "on");
        // An existing file: comments and other keys kept, the key replaced in place.
        fs::create_dir_all(&b).unwrap();
        fs::write(b.join("graphics.ini"), "# RtShadows = on means traced\nRtShadows = off\nRtLightRadius = 2\n").unwrap();
        write(&b, rt, "on").unwrap();
        assert_eq!(fs::read_to_string(b.join("graphics.ini")).unwrap(), "# RtShadows = on means traced\nRtShadows = on\nRtLightRadius = 2\n");
        // Audio goes to audio.ini; sync copies every setting.
        write(&a, vol, "0.5").unwrap();
        copy_all(&a, &b).unwrap();
        assert_eq!((read(&b, vol).as_str(), read(&b, rt).as_str()), ("0.5", "on"));
        assert!(fs::read_to_string(b.join("graphics.ini")).unwrap().contains("RtLightRadius = 2"));
        for s in &SETTINGS {
            assert!(s.options.contains(&s.default), "{}", s.key);
        }
    }
}
