//! The Mods & Tools page: upscaler modules, the DLSS 5 slot, each game's mod list (with
//! files dropped on the window, drag-to-reorder load order), Add to Steam (the launcher and/or
//! one entry per built game) and Save All Logs; and the Have It Your Way settings page.

use crate::modules::{self, MODULES};
use crate::updates::{self, Channel};
use crate::manifest::{TITLES, Title};
use crate::{AppWindow, ModRow, ModuleRow, OldModRow, SettingRow, SteamChoice, diag, logs, migrate, mods, settings, setup, steam, step3};
use std::cell::RefCell;
use slint::{ComponentHandle, ModelRc, VecModel};
use std::path::{Path, PathBuf};
use std::rc::Rc;

pub struct Options {
    /// Test switch --steam-vdf: this file in place of Steam's own shortcuts.vdf files.
    pub steam_vdf: Option<PathBuf>,
    pub layout: setup::Layout,
    pub shortcut_dirs: Vec<PathBuf>,
    /// Test switch --logs-to: Save All Logs writes this file in place of one on the Desktop.
    pub logs_target: Option<PathBuf>,
}

thread_local! {
    /// The last update check's target (tag or branch), for the Update button.
    static UPDATE_TARGET: RefCell<Option<String>> = const { RefCell::new(None) };
}

fn channel(root: &Path) -> Channel {
    Channel::parse(&setup::read_setting(root, "Channel").unwrap_or_default())
}

fn show_update_state(app: &AppWindow, root: &Path) {
    let source = step3::source_tree(root);
    let managed = updates::is_managed(root, &source);
    app.set_channel_index(if channel(root) == Channel::Nightly { 1 } else { 0 });
    if !managed && !updates::managed_source(root).exists() {
        app.set_update_action_text("Get source".into());
    } else {
        app.set_update_action_text("".into());
    }
    if app.get_update_text().is_empty() {
        app.set_update_text(
            if managed { format!("source: the launcher's own clone ({})", updates::remote(root)) } else { format!("source: {} (updated with git, not here)", source.display()) }
                .into(),
        );
    }
}

/// Runs `work` on a thread, then `done` with its result on the UI thread.
fn in_background<T: Send + 'static>(app: &AppWindow, work: impl FnOnce() -> T + Send + 'static, done: impl FnOnce(&AppWindow, T) + Send + 'static) {
    app.set_update_busy(true);
    let weak = app.as_weak();
    std::thread::spawn(move || {
        let result = work();
        let _ = weak.upgrade_in_event_loop(move |app| {
            app.set_update_busy(false);
            done(&app, result);
        });
    });
}

fn game_dir(root: &Path) -> PathBuf {
    step3::paths(root).port().join("runtime")
}

fn setting_on(root: &Path, key: &str) -> bool {
    setup::read_setting(root, key).is_none_or(|v| !v.eq_ignore_ascii_case("off"))
}

/// After a build (which puts every module's files beside the game), takes away the modules
/// the player turned off (launcher.ini Module_<id> = off).
pub fn apply_saved_modules(root: &Path) {
    let (game, build) = (game_dir(root), step3::paths(root).work);
    for m in &MODULES {
        if !setting_on(root, &format!("Module_{}", m.id)) {
            let _ = modules::set(&game, &build, m, false);
        }
    }
}

/// A game's mod scope: its library is `<data>/games/<title>/mods` (mods::library), so a mod
/// for one game never reaches another.
pub fn mods_scope(root: &Path, t: &Title) -> PathBuf {
    root.join("games").join(t.id)
}

/// The active profile's folder for a title, where its mods.txt is kept.
fn title_profile(root: &Path, t: &Title) -> PathBuf {
    setup::profile_dir(root, &setup::active_profile(root)).join(t.id)
}

fn mods_title(app: &AppWindow) -> &'static Title {
    &TITLES[(app.get_mods_game().clamp(0, 2)) as usize]
}

/// The mod rows: active mods in load order, then the rest by name.
fn mod_order(root: &Path, t: &Title) -> Vec<(String, bool)> {
    let active = mods::active(&title_profile(root, t), &mods_scope(root, t));
    let mut rows: Vec<(String, bool)> = active.iter().map(|n| (n.clone(), true)).collect();
    rows.extend(mods::list_library(&mods_scope(root, t)).into_iter().filter(|n| !active.contains(n)).map(|n| (n, false)));
    rows
}

fn save_order(root: &Path, t: &Title, rows: &[(String, bool)]) -> std::io::Result<()> {
    let names: Vec<String> = rows.iter().filter(|r| r.1).map(|r| r.0.clone()).collect();
    let dir = title_profile(root, t);
    std::fs::create_dir_all(&dir)?;
    mods::save_active(&dir, &names)
}

/// Moves row `i` by `delta` places among the active mods (the load order).
pub fn reorder(rows: &mut Vec<(String, bool)>, i: usize, delta: i32) {
    let active = rows.iter().filter(|r| r.1).count();
    if i >= active || delta == 0 {
        return;
    }
    let j = (i as i64 + delta as i64).clamp(0, active as i64 - 1) as usize;
    let row = rows.remove(i);
    rows.insert(j, row);
}

/// The config folder of a title in the active profile (the game's --config-dir).
fn config_dir(root: &Path, t: &Title) -> PathBuf {
    title_profile(root, t).join("config")
}

fn settings_title(app: &AppWindow) -> &'static Title {
    &TITLES[(app.get_settings_game().clamp(0, 2)) as usize]
}

fn refresh_settings(app: &AppWindow, root: &Path) {
    let config = config_dir(root, settings_title(app));
    let rows: Vec<SettingRow> = settings::SETTINGS
        .iter()
        .enumerate()
        .map(|(i, s)| {
            let value = settings::read(&config, s);
            let options: Vec<slint::SharedString> = s.options.iter().map(|o| (*o).into()).collect();
            let index = s.options.iter().position(|o| o.eq_ignore_ascii_case(&value));
            // A value of the file's own that the list lacks is shown as it is.
            let (options, index) = match index {
                Some(n) => (options, n as i32),
                None => {
                    let mut o = options;
                    o.push(value.into());
                    let n = o.len() as i32 - 1;
                    (o, n)
                }
            };
            SettingRow {
                group: s.group.into(),
                first: i == 0 || settings::SETTINGS[i - 1].group != s.group,
                label: s.label.into(),
                options: ModelRc::new(VecModel::from(options)),
                index,
            }
        })
        .collect();
    app.set_setting_rows(ModelRc::new(VecModel::from(rows)));
    app.set_sync_settings(setup::read_setting(root, "SyncSettings").is_some_and(|v| v.eq_ignore_ascii_case("on")));
}

/// The titles a settings change goes to: every built one when synced (and the shown one).
fn settings_targets(app: &AppWindow, root: &Path) -> Vec<&'static Title> {
    let shown = settings_title(app);
    if !app.get_sync_settings() {
        return vec![shown];
    }
    let p = step3::paths(root);
    TITLES.iter().filter(|t| t.id == shown.id || p.built(t)).collect()
}

/// Steam's entries: the launcher, then each game (only built ones can be added).
fn refresh_steam(app: &AppWindow, root: &Path) {
    let p = step3::paths(root);
    let mut choices = vec![SteamChoice { label: "BK Trilogy launcher".into(), on: setting_on(root, "Steam.launcher"), enabled: true }];
    for t in &TITLES {
        let built = p.built(t);
        choices.push(SteamChoice {
            label: if built { t.name.into() } else { format!("{} (not built)", t.name).into() },
            on: built && setup::read_setting(root, &format!("Steam.{}", t.id)).is_some_and(|v| v.eq_ignore_ascii_case("on")),
            enabled: built,
        });
    }
    app.set_steam_choices(ModelRc::new(VecModel::from(choices)));
}

pub fn refresh(app: &AppWindow, root: &Path) {
    let game = game_dir(root);
    let build = step3::paths(root).work;
    let rows: Vec<ModuleRow> = MODULES
        .iter()
        .map(|m| ModuleRow { name: m.name.into(), available: modules::available(&build, m), on: modules::present(&game, m) })
        .collect();
    app.set_module_rows(ModelRc::new(VecModel::from(rows)));
    let n = modules::dlss5_count(&game);
    app.set_dlss5_text(
        if n == 0 { "empty (your own authorised NVIDIA files only)".into() } else { format!("{n} files of yours").into() },
    );
    let t = mods_title(app);
    let rows: Vec<ModRow> = mod_order(root, t).into_iter().map(|(name, active)| ModRow { name: name.into(), active }).collect();
    app.set_mod_rows(ModelRc::new(VecModel::from(rows)));
    refresh_settings(app, root);
    refresh_steam(app, root);
    let old: Vec<OldModRow> = migrate::scan(root)
        .into_iter()
        .map(|m| {
            let (guess, reason) = match &m.guess {
                Some((t, why)) => (TITLES.iter().position(|x| x.id == t.id).map_or(-1, |i| i as i32), why.clone()),
                None => (-1, String::new()),
            };
            OldModRow { name: m.name.into(), guess, reason: reason.into() }
        })
        .collect();
    app.set_old_mods(ModelRc::new(VecModel::from(old)));
}

fn migrate_one(root: &Path, name: &str, t: &'static Title) -> String {
    match migrate::move_mod(root, name, t, &mods_scope(root, t)) {
        Ok(new) => {
            let text = format!("moved old mod \"{name}\" to {} as \"{new}\"", t.name);
            logs::note(root, &text);
            text
        }
        Err(e) => format!("{name}: {e}"),
    }
}

fn add_mod(app: &AppWindow, root: &Path, path: &Path) {
    let t = mods_title(app);
    match mods::add(&mods_scope(root, t), path) {
        Ok(name) => {
            // A new mod starts active, last in the order.
            let mut rows = mod_order(root, t);
            if let Some(r) = rows.iter_mut().find(|r| r.0 == name) {
                r.1 = true;
            }
            rows.sort_by_key(|r| !r.1);
            let _ = save_order(root, t, &rows);
            app.set_tools_status(format!("added mod \"{name}\" to {}", t.name).into());
        }
        Err(e) => app.set_tools_status(format!("{}: {e}", path.display()).into()),
    }
    refresh(app, root);
}

fn diagnostic_text(root: &Path) -> String {
    let report = diag::run();
    let mut text = format!("BK Trilogy launcher {}\n{}\n{}\n\n", env!("CARGO_PKG_VERSION"), report.tier_title, report.tier_body);
    for r in report.rows {
        text.push_str(&format!("{}: {}\n", r.label, r.value));
    }
    text.push_str(&format!("\nData folder: {}\nActive profile: {}\nProfiles: {:?}\n", root.display(), setup::active_profile(root), setup::list_profiles(root)));
    let game = game_dir(root);
    for m in &MODULES {
        text.push_str(&format!("Module {}: {}\n", m.id, if modules::present(&game, m) { "on" } else { "off" }));
    }
    text.push_str(&format!("DLSS 5 slot files: {}\n", modules::dlss5_count(&game)));
    for t in &TITLES {
        text.push_str(&format!("Mods of {} (load order): {:?}\n", t.id, mod_order(root, t)));
    }
    text
}

pub fn install(app: &AppWindow, root: PathBuf, options: Options) {
    let root = Rc::new(root);
    refresh(app, &root);
    app.set_steam_found(options.steam_vdf.is_some() || !steam::shortcut_files().is_empty());
    show_update_state(app, &root);
    app.set_can_uninstall(options.layout.mode == setup::Mode::Installed);

    let r = root.clone();
    app.on_channel_changed(move |i| {
        let _ = setup::write_setting(&r, "Channel", if i == 1 { "nightly" } else { "stable" });
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_check_updates(move || {
        let Some(app) = weak.upgrade() else { return };
        let (root_t, root_ui) = ((*r).clone(), (*r).clone());
        let ch = channel(&r);
        app.set_update_text(format!("checking {}...", ch.name()).into());
        in_background(
            &app,
            move || updates::check(&root_t, &step3::source_tree(&root_t), ch),
            move |app, result| {
                let managed = updates::is_managed(&root_ui, &step3::source_tree(&root_ui));
                match result {
                    Err(e) => {
                        app.set_update_text(e.into());
                        app.set_changelog("".into());
                    }
                    Ok(c) => {
                        let text = match &c.target {
                            None => format!("{}: no release yet (no v* tag); now at {}", ch.name(), c.current),
                            Some((t, h)) if c.up_to_date() => format!("{}: up to date at {t} ({h})", ch.name()),
                            Some((t, h)) if !c.known => format!("{}: {t} is at {h}; now at {} (this checkout is updated with git: its changes are listed once fetched)", ch.name(), c.current),
                            Some((t, h)) => format!("{}: {} new commits to {t} ({h}); now at {}", ch.name(), c.changelog.len(), c.current),
                        };
                        app.set_update_text(text.into());
                        app.set_changelog(c.changelog.join("\n").into());
                        // Update checks out the target's exact commit (the one the changelog ends at).
                        let name = c.target.as_ref().filter(|_| !c.changelog.is_empty()).map(|t| t.0.clone());
                        app.set_update_action_text(match (&name, managed) {
                            (Some(t), true) => format!("Update to {t}").into(),
                            _ => "".into(),
                        });
                        UPDATE_TARGET.with(|u| *u.borrow_mut() = name.map(|_| c.commit.clone()));
                    }
                }
            },
        );
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_update_action(move || {
        let Some(app) = weak.upgrade() else { return };
        let (root_t, root_ui) = ((*r).clone(), (*r).clone());
        let target = UPDATE_TARGET.with(|u| u.borrow().clone());
        let getting = target.is_none();
        app.set_update_text(if getting { "cloning the source and its submodules...".into() } else { "updating the source...".into() });
        in_background(
            &app,
            move || -> Result<String, String> {
                let source = updates::managed_source(&root_t);
                match &target {
                    None => {
                        updates::get_source(&root_t, &updates::remote(&root_t))?;
                    }
                    Some(t) => updates::apply(&root_t, &source, t)?,
                }
                let sdks = updates::fetch_sdks(&source)?;
                let log = root_t.join("logs").join("update.log");
                let _ = std::fs::write(&log, &sdks);
                Ok(match &target {
                    None => "source ready; SDKs fetched. Reconstruct (step 3) builds from it.".into(),
                    Some(t) => format!("source now at {}; SDKs fetched. Rebuild (step 3) to play it.", &t[..t.len().min(10)]),
                })
            },
            move |app, result| {
                app.set_update_text(match result {
                    Ok(t) => t.into(),
                    Err(e) => e.into(),
                });
                app.set_changelog("".into());
                UPDATE_TARGET.with(|u| *u.borrow_mut() = None);
                show_update_state(app, &root_ui);
                step3::refresh(app, &root_ui);
            },
        );
    });

    let (weak, layout, dirs) = (app.as_weak(), options.layout.clone(), options.shortcut_dirs.clone());
    app.on_uninstall(move || {
        let Some(app) = weak.upgrade() else { return };
        app.set_uninstall_armed(false);
        match setup::uninstall(&layout, &dirs, app.get_keep_profiles()) {
            Ok(done) => {
                let tail = match setup::remove_after_exit(&layout) {
                    Ok(()) => "The launcher closes now and removes itself.".to_string(),
                    Err(e) => format!("The launcher could not schedule its own removal ({e}); delete {} by hand.", layout.install_dir.display()),
                };
                eprintln!("uninstall: {}; {tail}", done.join("; "));
                app.set_tools_status(format!("Uninstalled ({}). {tail}", done.join("; ")).into());
                let weak = app.as_weak();
                slint::Timer::single_shot(std::time::Duration::from_millis(2500), move || {
                    if let Some(app) = weak.upgrade() {
                        let _ = app.hide();
                    }
                    let _ = slint::quit_event_loop();
                });
            }
            Err(e) => app.set_tools_status(format!("Uninstall: {e}").into()),
        }
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_set_module(move |i, on| {
        let Some(app) = weak.upgrade() else { return };
        let m = &MODULES[i as usize];
        let result = modules::set(&game_dir(&r), &step3::paths(&r).work, m, on);
        let _ = setup::write_setting(&r, &format!("Module_{}", m.id), if on { "on" } else { "off" });
        app.set_tools_status(match result {
            Ok(n) => format!("{}: {} ({n} files)", m.name, if on { "on" } else { "off" }).into(),
            Err(e) => format!("{}: {e}", m.name).into(),
        });
        refresh(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_dlss5_pick(move || {
        let Some(app) = weak.upgrade() else { return };
        let Some(dir) = rfd::FileDialog::new().set_title("Folder with your own DLSS 5 files (from your authorised NVIDIA SDK)").pick_folder() else { return };
        app.set_tools_status(match modules::fill_dlss5(&game_dir(&r), &dir) {
            Ok(n) => format!("DLSS 5 slot: {n} files copied; the game uses them with graphics.ini Dlss5 = on on a GeForce RTX 50").into(),
            Err(e) => format!("DLSS 5 slot: {e}").into(),
        });
        refresh(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_dlss5_clear(move || {
        let Some(app) = weak.upgrade() else { return };
        app.set_tools_status(match modules::clear_dlss5(&game_dir(&r)) {
            Ok(()) => "DLSS 5 slot emptied".into(),
            Err(e) => format!("DLSS 5 slot: {e}").into(),
        });
        refresh(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_mods_game_changed(move |_| {
        if let Some(app) = weak.upgrade() {
            refresh(&app, &r);
        }
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_mod_toggle(move |i, on| {
        let Some(app) = weak.upgrade() else { return };
        let t = mods_title(&app);
        let mut rows = mod_order(&r, t);
        if let Some(row) = rows.get_mut(i as usize) {
            row.1 = on;
        }
        // Active ones keep their order; a newly active one goes last among them.
        rows.sort_by_key(|row| !row.1);
        let _ = save_order(&r, t, &rows);
        refresh(&app, &r);
    });

    // The arrows move one place; dragging a row's handle moves it as far as it was dragged.
    let (weak, r) = (app.as_weak(), root.clone());
    app.on_mod_move(move |i, delta| {
        let Some(app) = weak.upgrade() else { return };
        let t = mods_title(&app);
        let mut rows = mod_order(&r, t);
        reorder(&mut rows, i as usize, delta);
        let _ = save_order(&r, t, &rows);
        refresh(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_mod_remove(move |i| {
        let Some(app) = weak.upgrade() else { return };
        let t = mods_title(&app);
        let rows = mod_order(&r, t);
        if let Some(name) = rows.get(i as usize).map(|row| row.0.clone()) {
            app.set_tools_status(match mods::remove(&mods_scope(&r, t), &name) {
                Ok(()) => format!("\"{name}\" moved to the trash folder").into(),
                Err(e) => format!("{e}").into(),
            });
            let rest: Vec<(String, bool)> = rows.into_iter().filter(|row| row.0 != name).collect();
            let _ = save_order(&r, t, &rest);
        }
        refresh(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_migrate_mod(move |i, game| {
        let Some(app) = weak.upgrade() else { return };
        let (Some(m), Some(t)) = (migrate::scan(&r).into_iter().nth(i as usize), TITLES.get(game as usize)) else { return };
        app.set_tools_status(migrate_one(&r, &m.name, t).into());
        app.set_mods_game(game);
        refresh(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_migrate_guessed(move || {
        let Some(app) = weak.upgrade() else { return };
        let found = migrate::scan(&r);
        let names: Vec<String> = found.iter().filter(|m| m.guess.is_some()).map(|m| m.name.clone()).collect();
        let mut moved = 0;
        for name in migrate::move_order(&r, &names) {
            if let Some((t, _)) = found.iter().find(|m| m.name == name).and_then(|m| m.guess.as_ref()) {
                let text = migrate_one(&r, &name, t);
                moved += usize::from(text.starts_with("moved"));
            }
        }
        let left = found.len() - moved;
        app.set_tools_status(
            if left == 0 { format!("moved {moved} old mods to their games") } else { format!("moved {moved} old mods; {left} left to choose") }.into(),
        );
        refresh(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_settings_game_changed(move |_| {
        if let Some(app) = weak.upgrade() {
            refresh_settings(&app, &r);
        }
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_set_setting(move |i, value| {
        let Some(app) = weak.upgrade() else { return };
        let Some(s) = settings::SETTINGS.get(i as usize) else { return };
        let targets = settings_targets(&app, &r);
        let mut done = Vec::new();
        for t in &targets {
            match settings::write(&config_dir(&r, t), s, &value) {
                Ok(()) => done.push(t.name),
                Err(e) => app.set_settings_status(format!("{}: {e}", t.name).into()),
            }
        }
        if done.len() == targets.len() {
            app.set_settings_status(format!("{} = {value} for {}; applied at the next start", s.key, done.join(", ")).into());
        }
        refresh_settings(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_sync_changed(move |on| {
        let Some(app) = weak.upgrade() else { return };
        let _ = setup::write_setting(&r, "SyncSettings", if on { "on" } else { "off" });
        if on {
            // The shown game's choices become every built game's.
            let shown = settings_title(&app);
            let from = config_dir(&r, shown);
            let mut to = Vec::new();
            for t in settings_targets(&app, &r).into_iter().filter(|t| t.id != shown.id) {
                if settings::copy_all(&from, &config_dir(&r, t)).is_ok() {
                    to.push(t.name);
                }
            }
            app.set_settings_status(
                if to.is_empty() { "Synced: no other game is built yet; each one built later gets these when you change one.".to_string() } else { format!("Synced: {}'s settings copied to {}", shown.name, to.join(", ")) }
                    .into(),
            );
        } else {
            app.set_settings_status("Each game keeps its own settings again".into());
        }
        refresh_settings(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_steam_toggle(move |i, on| {
        let Some(app) = weak.upgrade() else { return };
        let key = if i == 0 { "Steam.launcher".to_string() } else { TITLES.get(i as usize - 1).map_or(String::new(), |t| format!("Steam.{}", t.id)) };
        if !key.is_empty() {
            let _ = setup::write_setting(&r, &key, if on { "on" } else { "off" });
        }
        refresh_steam(&app, &r);
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_mod_add_folder(move || {
        let Some(app) = weak.upgrade() else { return };
        if let Some(dir) = rfd::FileDialog::new().set_title("A mod folder").pick_folder() {
            add_mod(&app, &r, &dir);
        }
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_mod_add_zip(move || {
        let Some(app) = weak.upgrade() else { return };
        if let Some(file) = rfd::FileDialog::new().set_title("A mod .zip").add_filter("Zip", &["zip"]).pick_file() {
            add_mod(&app, &r, &file);
        }
    });

    // Files dropped on the window: folders and .zip files become mods.
    {
        use slint::winit_030::{EventResult, WinitWindowAccessor, winit::event::WindowEvent};
        let (weak, r) = (app.as_weak(), root.clone());
        app.window().on_winit_window_event(move |_, event| {
            // A soft click for each left-button press (silent when UI sounds are off).
            if let WindowEvent::MouseInput { state: slint::winit_030::winit::event::ElementState::Pressed, button: slint::winit_030::winit::event::MouseButton::Left, .. } = event {
                crate::sounds::play(crate::sounds::Sound::Click);
            }
            if let WindowEvent::DroppedFile(path) = event {
                if let Some(app) = weak.upgrade() {
                    app.set_step(4);
                    add_mod(&app, &r, path);
                }
            }
            EventResult::Propagate
        });
    }

    let (weak, r, vdf_override) = (app.as_weak(), root.clone(), options.steam_vdf.clone());
    app.on_add_to_steam(move || {
        let Some(app) = weak.upgrade() else { return };
        let files = match &vdf_override {
            Some(f) => vec![f.clone()],
            None => {
                if steam::steam_running() {
                    app.set_tools_status("Close Steam first: it rewrites its shortcut list when it exits.".into());
                    return;
                }
                steam::shortcut_files()
            }
        };
        let launcher = crate::setup::launcher_exe();
        // The chosen entries: the launcher and/or each built game with its emblem.
        let p = step3::paths(&r);
        let mut entries = Vec::new();
        if setting_on(&r, "Steam.launcher") {
            entries.push(steam::launcher_entry(&launcher));
        }
        for t in TITLES.iter().filter(|t| p.built(t) && setup::read_setting(&r, &format!("Steam.{}", t.id)).is_some_and(|v| v.eq_ignore_ascii_case("on"))) {
            match setup::write_game_icon(&r, t) {
                Ok(icon) => entries.push(steam::game_entry(t, &icon)),
                Err(e) => return app.set_tools_status(format!("{}: icon: {e}", t.name).into()),
            }
        }
        if entries.is_empty() {
            return app.set_tools_status("Tick the launcher or a built game first".into());
        }
        let names: Vec<String> = entries.iter().map(|e| e.name.clone()).collect();
        let mut done = Vec::new();
        for vdf in &files {
            match steam::add_to(vdf, &launcher, &entries) {
                Ok(backup) => done.push(match backup {
                    Some(b) => format!("{} (old list kept as {})", vdf.display(), b.file_name().unwrap_or_default().to_string_lossy()),
                    None => vdf.display().to_string(),
                }),
                Err(e) => done.push(format!("{}: {e}", vdf.display())),
            }
        }
        let text = format!("Added {} to Steam: {}", names.join(", "), done.join("; "));
        logs::note(&r, &text);
        app.set_tools_status(text.into());
    });

    let (weak, r, logs_target) = (app.as_weak(), root.clone(), options.logs_target.clone());
    app.on_save_logs(move || {
        let Some(app) = weak.upgrade() else { return };
        let out = logs_target.clone().unwrap_or_else(|| logs::default_target(&r));
        let p = step3::paths(&r);
        let dirs: Vec<(&str, PathBuf)> = TITLES.iter().filter_map(|t| Some((t.id, p.game_exe(t).parent()?.to_path_buf()))).collect();
        logs::note(&r, &format!("Save All Logs to {}", out.display()));
        app.set_tools_status(match logs::bundle(&out, &r, &dirs, &diagnostic_text(&r)) {
            Ok(n) => format!("Saved {n} files to {}", out.display()).into(),
            Err(e) => format!("Save All Logs: {e}").into(),
        });
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn load_order_drags_within_the_active_mods() {
        let rows = |v: &[(&str, bool)]| v.iter().map(|(n, a)| (n.to_string(), *a)).collect::<Vec<_>>();
        let mut r = rows(&[("a", true), ("b", true), ("c", true), ("off", false)]);
        reorder(&mut r, 0, 2);
        assert_eq!(r, rows(&[("b", true), ("c", true), ("a", true), ("off", false)]));
        // Dragged past the end of the active ones: it stops last among them.
        reorder(&mut r, 0, 9);
        assert_eq!(r, rows(&[("c", true), ("a", true), ("b", true), ("off", false)]));
        reorder(&mut r, 2, -5);
        assert_eq!(r, rows(&[("b", true), ("c", true), ("a", true), ("off", false)]));
        // An inactive one has no place in the order.
        reorder(&mut r, 3, -1);
        assert_eq!(r[3].0, "off");
    }
}
