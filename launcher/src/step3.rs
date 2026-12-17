//! The Combo Tray and Now Serving: each title's card and status pill, the build of one title
//! or of every title whose copy passed (on a worker thread with step and overall progress, the
//! log tail and cancel), and Play. The steps themselves are in pipeline.rs.

use crate::evidence::{self, Candidate};
use crate::manifest::{TITLES, Title};
use crate::pipeline::{self, Paths, Report, StepState};
use crate::setup;
use crate::{AppWindow, BuildStep, GameCard};
use slint::{ComponentHandle, Model, ModelRc, SharedString, VecModel, Weak};
use std::path::{Path, PathBuf};
use std::process::Child;
use std::rc::Rc;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};

/// The source tree: launcher.ini `Source`, else the checkout this launcher was built from.
pub fn source_tree(root: &Path) -> PathBuf {
    setup::read_setting(root, "Source")
        .map(PathBuf::from)
        .unwrap_or_else(|| plain_path(PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("..").canonicalize().unwrap_or_default()))
}

/// canonicalize() gives `\\?\C:\...` paths, which compilers' include searches do not take.
fn plain_path(p: PathBuf) -> PathBuf {
    match p.to_str().and_then(|s| s.strip_prefix(r"\\?\")) {
        Some(rest) if !rest.starts_with("UNC") => PathBuf::from(rest),
        _ => p,
    }
}

pub fn paths(root: &Path) -> Paths {
    let profile = setup::active_profile(root);
    Paths { source: source_tree(root), work: root.join("builds").join("current"), profile: setup::profile_dir(root, &profile), logs: root.join("logs") }
}

/// A title's verified copy remembered in launcher.ini (Add Discs writes it), if it is still
/// there and still that title.
pub fn remembered_copy(root: &Path, title: &'static Title) -> Option<Candidate> {
    let path = setup::read_setting(root, &crate::step2::evidence_key(title))?;
    evidence::classify(Path::new(&path)).filter(|c| c.title.is_some_and(|t| t.id == title.id))
}

/// Every title whose copy passed.
pub fn remembered_copies(root: &Path) -> Vec<(&'static Title, Candidate)> {
    TITLES.iter().filter_map(|t| remembered_copy(root, t).map(|c| (t, c))).collect()
}

thread_local! {
    /// The titles the running build makes (their cards say Building...).
    static BUILDING: std::cell::RefCell<Vec<&'static str>> = const { std::cell::RefCell::new(Vec::new()) };
}

/// The status pill: 0 Needs Dump, 1 Ready to Build, 2 Building..., 3 Ready to Play.
fn card(p: &Paths, t: &'static Title, copy: Option<&Candidate>, building: bool) -> GameCard {
    let (status, text, detail) = if building {
        (2, "Building...", "Now Serving: see the build page".to_string())
    } else if p.built(t) {
        (3, "Ready to Play", "Built. Play starts it with the selected profile.".to_string())
    } else if let Some(c) = copy {
        (1, "Ready to Build", format!("{} checked: {}", c.kind.name(), c.path.display()))
    } else {
        (0, "Needs Dump", "Add your own disc image, GOD package or extracted folder.".to_string())
    };
    GameCard { id: t.id.into(), name: t.name.into(), tagline: t.tagline.into(), status, status_text: text.into(), detail: detail.into() }
}

struct UiReport {
    weak: Weak<AppWindow>,
    last_progress: std::time::Instant,
}

impl Report for UiReport {
    fn step(&mut self, index: usize, state: StepState, note: &str) {
        let (weak, note) = (self.weak.clone(), SharedString::from(note));
        let _ = slint::invoke_from_event_loop(move || {
            let Some(app) = weak.upgrade() else { return };
            let steps = app.get_build_steps();
            if let Some(mut s) = steps.row_data(index) {
                s.state = match state {
                    StepState::Running => 1,
                    StepState::Done => 2,
                    StepState::Skipped => 3,
                    StepState::Failed => 4,
                };
                s.note = note;
                if matches!(state, StepState::Done | StepState::Skipped) {
                    s.progress = 1.0;
                }
                steps.set_row_data(index, s);
            }
            if matches!(state, StepState::Done | StepState::Skipped) {
                app.set_build_progress(pipeline::overall(index, 1.0));
            }
        });
    }

    fn progress(&mut self, index: usize, fraction: f32) {
        if self.last_progress.elapsed().as_millis() < 100 && fraction < 1.0 {
            return;
        }
        self.last_progress = std::time::Instant::now();
        let weak = self.weak.clone();
        let _ = slint::invoke_from_event_loop(move || {
            let Some(app) = weak.upgrade() else { return };
            let steps = app.get_build_steps();
            if let Some(mut s) = steps.row_data(index) {
                s.progress = fraction;
                steps.set_row_data(index, s);
            }
            app.set_build_progress(pipeline::overall(index, fraction));
        });
    }

    fn line(&mut self, text: &str) {
        let (weak, text) = (self.weak.clone(), SharedString::from(text.chars().take(240).collect::<String>()));
        let _ = slint::invoke_from_event_loop(move || {
            let Some(app) = weak.upgrade() else { return };
            let model = app.get_build_log();
            if let Some(vec) = model.as_any().downcast_ref::<VecModel<SharedString>>() {
                vec.push(text);
                while vec.row_count() > 14 {
                    vec.remove(0);
                }
            }
        });
    }
}

fn reset_steps(app: &AppWindow, built: bool) {
    let steps: Vec<BuildStep> = pipeline::STEPS
        .iter()
        .map(|name| BuildStep { name: (*name).into(), state: if built { 2 } else { 0 }, progress: if built { 1.0 } else { 0.0 }, note: "".into() })
        .collect();
    app.set_build_steps(ModelRc::new(VecModel::from(steps)));
    app.set_build_log(ModelRc::new(VecModel::<SharedString>::default()));
    app.set_build_progress(if built { 1.0 } else { 0.0 });
}

pub fn refresh(app: &AppWindow, root: &Path) {
    let p = paths(root);
    let copies = remembered_copies(root);
    let building: Vec<&str> = if app.get_building() { BUILDING.with(|b| b.borrow().clone()) } else { Vec::new() };
    let cards: Vec<GameCard> =
        TITLES.iter().map(|t| card(&p, t, copies.iter().find(|(x, _)| x.id == t.id).map(|(_, c)| c), building.contains(&t.id))).collect();
    app.set_cards(ModelRc::new(VecModel::from(cards)));
    app.set_build_source(p.source.display().to_string().into());
    app.set_build_copy(copies.iter().map(|(t, c)| format!("{}: {} ({})", t.name, c.path.display(), c.kind.name())).collect::<Vec<_>>().join("   ").into());
    let any_built = TITLES.iter().any(|t| p.built(t));
    app.set_can_launch(any_built);
    if !app.get_building() {
        reset_steps(app, false);
        app.set_build_status(if copies.is_empty() {
            "Check a copy in Add Discs first: any 1, 2 or all 3 of the games.".into()
        } else {
            format!(
                "{} ready to build: a few minutes a title on a fast PC, longer on fewer cores; mostly compiling.",
                copies.iter().map(|(t, _)| t.name).collect::<Vec<_>>().join(", ")
            )
            .into()
        });
    }
}

pub fn install(app: &AppWindow, root: PathBuf) {
    let root = Rc::new(root);
    let cancel = Arc::new(AtomicBool::new(false));
    let child: Arc<Mutex<Option<Child>>> = Arc::default();
    refresh(app, &root);

    let (weak, r, c, ch) = (app.as_weak(), root.clone(), cancel.clone(), child.clone());
    app.on_start_build(move |which| {
        let Some(app) = weak.upgrade() else { return };
        if app.get_building() {
            return;
        }
        // -1: every title whose copy passed; else that title alone.
        let copies: Vec<(&'static Title, Candidate)> =
            remembered_copies(&r).into_iter().filter(|(t, _)| which < 0 || TITLES.get(which as usize).is_some_and(|x| x.id == t.id)).collect();
        if copies.is_empty() {
            app.set_build_status("Check a copy in Add Discs first: any 1, 2 or all 3 of the games.".into());
            return;
        }
        BUILDING.with(|b| *b.borrow_mut() = copies.iter().map(|(t, _)| t.id).collect());
        reset_steps(&app, false);
        app.set_building(true);
        app.set_can_launch(false);
        app.set_build_status(format!("Now serving: {}...", copies.iter().map(|(t, _)| t.name).collect::<Vec<_>>().join(", ")).into());
        refresh(&app, &r);
        c.store(false, Ordering::Relaxed);
        let paths = paths(&r);
        let (weak, cancel, child) = (app.as_weak(), c.clone(), ch.clone());
        let root_copy: PathBuf = (*r).clone();
        std::thread::spawn(move || {
            let mut report = UiReport { weak: weak.clone(), last_progress: std::time::Instant::now() };
            let result = pipeline::build(&paths, &copies, &mut report, cancel, child);
            let _ = slint::invoke_from_event_loop(move || {
                let Some(app) = weak.upgrade() else { return };
                app.set_building(false);
                BUILDING.with(|b| b.borrow_mut().clear());
                crate::tools_ui::apply_saved_modules(&root_copy);
                crate::tools_ui::refresh(&app, &root_copy);
                refresh(&app, &root_copy);
                app.set_build_status(match result {
                    Ok(log) => format!("Built. Log: {}", log.display()).into(),
                    Err((step, why)) => format!("{} failed: {why}", pipeline::STEPS[step]).into(),
                });
            });
        });
    });

    let (c, ch) = (cancel.clone(), child.clone());
    app.on_cancel_build(move || {
        c.store(true, Ordering::Relaxed);
        if let Some(child) = ch.lock().unwrap().as_mut() {
            let _ = child.kill();
        }
    });

    let (weak, r) = (app.as_weak(), root.clone());
    app.on_launch_game(move |which| {
        let Some(app) = weak.upgrade() else { return };
        let Some(title) = TITLES.get(which as usize) else { return };
        let text = match launch(&r, title) {
            Ok(text) => text,
            Err(e) => format!("Could not start {}: {e}", title.name),
        };
        app.set_tray_status(text.clone().into());
        app.set_build_status(text.into());
    });

    let weak = app.as_weak();
    app.on_refresh_build(move || {
        if let Some(app) = weak.upgrade() {
            refresh(&app, &root);
        }
    });
}

/// The title `--launch` starts: `--game <id>` when given, else the first one built.
pub fn launch_choice(root: &Path, id: Option<&str>) -> Option<&'static Title> {
    let p = paths(root);
    match id {
        Some(id) => crate::manifest::by_id(id),
        None => TITLES.iter().find(|t| p.built(t)),
    }
}

/// Starts a title with the active profile: its active-mods folder made afresh (the build's
/// menu package, then the profile's mods in load order), the title's own config and save
/// folders in the profile, and a log in `<data>\logs`.
pub fn launch(root: &Path, title: &'static Title) -> std::io::Result<String> {
    let p = paths(root);
    if !p.built(title) {
        return Err(std::io::Error::other(format!("{} is not built yet", title.name)));
    }
    let profile = setup::active_profile(root);
    let dir = setup::profile_dir(root, &profile);
    let files = crate::mods::assemble(&dir.join("active-mods"), &pipeline::built_mods(&p), root, &dir)?;
    let mods = crate::mods::active(&dir, root);
    let stamp = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    let log = root.join("logs").join(format!("{}-{stamp}.log", title.id));
    pipeline::launch(&p, title, &setup::game_args(root, &profile, title.id), &log)?;
    Ok(format!("{} started with profile \"{profile}\" ({} mods, {files} mod files). Log: {}", title.name, mods.len(), log.display()))
}

/// `--build-headless`: the same build with no window, for tests, of each copy given (any 1, 2
/// or 3 titles). Progress goes to the log.
pub fn headless(root: &Path, copy_paths: &[PathBuf]) -> i32 {
    struct Quiet;
    impl Report for Quiet {
        fn step(&mut self, _: usize, _: StepState, _: &str) {}
        fn progress(&mut self, _: usize, _: f32) {}
        fn line(&mut self, _: &str) {}
    }
    let mut copies = Vec::new();
    for path in copy_paths {
        let Some(copy) = evidence::classify(path) else { return 2 };
        let Some(title) = copy.title else { return 2 };
        copies.push((title, copy));
    }
    let paths = paths(root);
    match pipeline::build(&paths, &copies, &mut Quiet, Arc::default(), Arc::default()) {
        Ok(_) => 0,
        Err((step, why)) => {
            let _ = std::fs::write(root.join("logs").join("headless-failure.txt"), format!("{}: {why}\n", pipeline::STEPS[step]));
            1
        }
    }
}
