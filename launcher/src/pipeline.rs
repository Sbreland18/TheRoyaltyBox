//! Now Serving: builds the chosen titles (any 1, 2 or all 3 whose copies passed) on this PC
//! from the player's verified copies and this source tree, in the steps of docs/phase0.md and
//! the README (CLAUDE.md §11.2):
//!
//!  1. Pre-flight: the build tools are found (never installed) and the disk has room.
//!  2. Game files: each title's files, read straight out of its GOD package or disc image (what
//!     God2ISO and extract-xiso do, without the intermediate image) or copied from the folder,
//!     into `source/<title>/game`.
//!  3. XEX: tools/xex_unpack.py (pure Python, every OS) for each executable on the disc
//!     (default.xex, and CharacterTool.xex on Big Bumpin' and Pocketbike Racer), then each
//!     `<stem>_unpacked.xex`'s SHA-256 is checked.
//!  4. XenonRecomp, the recompiler, is built once from its submodule.
//!  5. Each executable's PowerPC code is recompiled to C++ (`recomp/<exe>/generated`).
//!  6. The port is configured with CMake (BK_SOURCE_ROOT, BK_RECOMP_ROOT, and BK_BUILD_<TITLE>
//!     on for every title recompiled in this build folder, now or before).
//!  7. The port is compiled: the shared runtime once, each title's game (Ninja's [n/m]).
//!  8. Shader prep: each chosen game's `--prebuild-shaders` fills its shader cache.
//!
//! Every step writes to one log in `<data>\logs`. A step whose result is already there is
//! skipped, so a cancelled or failed build resumes where it stopped.

use crate::evidence::{Candidate, Kind, Partition};
use crate::manifest::{Exe, TITLES, Title};
use sha2::{Digest, Sha256};
use std::collections::HashMap;
use std::fs::{self, File};
use std::io::{self, BufRead, BufReader, Write};
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};

pub const STEPS: [&str; 8] = [
    "Pre-flight checks",
    "Game files",
    "Unpack the executables",
    "Build XenonRecomp",
    "Recompile the PowerPC code",
    "Configure the port",
    "Compile the port",
    "Shader prep",
];
/// Rough share of the whole build each step takes, for the overall bar.
const WEIGHTS: [f32; 8] = [1.0, 4.0, 1.0, 4.0, 8.0, 6.0, 70.0, 6.0];

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum StepState {
    Running,
    Done,
    Skipped,
    Failed,
}

/// What the pipeline reports to whoever shows it.
pub trait Report: Send {
    fn step(&mut self, index: usize, state: StepState, note: &str);
    fn progress(&mut self, index: usize, fraction: f32);
    fn line(&mut self, text: &str);
}

pub fn overall(step: usize, fraction: f32) -> f32 {
    let total: f32 = WEIGHTS.iter().sum();
    let before: f32 = WEIGHTS[..step].iter().sum();
    (before + WEIGHTS[step] * fraction.clamp(0.0, 1.0)) / total
}

/// Room a build needs: the shared part (XenonRecomp, the runtime's objects, caches) and each
/// title's (its files, unpacked executables, generated code and objects). Measured on the
/// owner's PC (2026-12-17): the three dumps hold 1.9, 1.1 and 1.4 GB.
pub fn build_space(titles: usize) -> u64 {
    (6u64 << 30) + titles as u64 * (5u64 << 30)
}

pub struct Paths {
    /// The port's source tree (a checkout of this repository, with its submodules).
    pub source: PathBuf,
    /// This build's folder: `<data>\builds\current`, shared by the three titles.
    pub work: PathBuf,
    /// The profile whose folders the games use: `<profile>\<title>\config`, `...\saves`.
    pub profile: PathBuf,
    pub logs: PathBuf,
    /// When `source` is the launcher's own clone: its data root and remote, so a build that
    /// finds no source there clones it first (at this launcher's release tag) and fetches the
    /// pinned SDKs. None for a source tree the player chose.
    pub get_source: Option<(PathBuf, String)>,
}

impl Paths {
    /// BK_SOURCE_ROOT: `<title>/<stem>_unpacked.xex` and `<title>/game/`.
    pub fn source_root(&self) -> PathBuf {
        self.work.join("source")
    }
    pub fn data(&self, t: &Title) -> PathBuf {
        self.source_root().join(t.id)
    }
    pub fn game_dir(&self, t: &Title) -> PathBuf {
        self.data(t).join("game")
    }
    pub fn xex(&self, t: &Title, e: &Exe) -> PathBuf {
        self.data(t).join(e.unpacked_name())
    }
    /// BK_RECOMP_ROOT: `<exe>/generated`.
    pub fn recomp_root(&self) -> PathBuf {
        self.work.join("recomp")
    }
    pub fn recomp(&self, e: &Exe) -> PathBuf {
        self.recomp_root().join(e.recomp).join("generated")
    }
    pub fn port(&self) -> PathBuf {
        self.work.join("port")
    }
    pub fn runtime_dir(&self) -> PathBuf {
        self.port().join("runtime")
    }
    pub fn game_exe(&self, t: &Title) -> PathBuf {
        self.runtime_dir().join(format!("{}{}", t.game_target(), std::env::consts::EXE_SUFFIX))
    }
    pub fn xenonrecomp_exe(&self) -> PathBuf {
        self.work.join("xenonrecomp").join("XenonRecomp").join(format!("XenonRecomp{}", std::env::consts::EXE_SUFFIX))
    }
    pub fn xex_unpack(&self) -> PathBuf {
        self.source.join("tools").join("xex_unpack.py")
    }
    fn built_marker(&self, t: &Title) -> PathBuf {
        self.work.join(format!("build-{}.ok", t.id))
    }
    /// Whether a finished build of `t` is here.
    pub fn built(&self, t: &Title) -> bool {
        self.game_exe(t).is_file() && self.built_marker(t).is_file()
    }
    /// A title's own folders in the profile, so the three games never share settings or saves.
    pub fn profile_dir(&self, t: &Title) -> PathBuf {
        self.profile.join(t.id)
    }
    /// Whether `t`'s code has been recompiled in this build folder (now or by an earlier build).
    fn recompiled(&self, t: &Title) -> bool {
        t.exes.iter().all(|e| self.recomp(e).join("ppc_func_mapping.cpp").is_file())
    }
}

/// The build tools, as found.
#[derive(Default, Debug)]
pub struct Tools {
    pub env: HashMap<String, String>,
    pub cmake: Option<PathBuf>,
    pub ninja: Option<PathBuf>,
    pub clang_cl: Option<PathBuf>,
    pub vcvars: Option<PathBuf>,
    pub python: Option<PathBuf>,
    pub problems: Vec<String>,
    pub warnings: Vec<String>,
}

fn find_on_path(env: &HashMap<String, String>, exe: &str) -> Option<PathBuf> {
    let path = env.iter().find(|(k, _)| k.eq_ignore_ascii_case("PATH")).map(|(_, v)| v.clone())?;
    std::env::split_paths(&path).map(|d| d.join(exe)).find(|p| p.is_file())
}

/// Finds Visual Studio's C++ tools (vswhere), takes their environment (vcvars64), and looks
/// for LLVM's clang-cl, CMake, Ninja and Python. Nothing is installed.
pub fn find_tools(source: &Path) -> Tools {
    let mut tools = Tools::default();
    if !cfg!(windows) {
        // Linux (and the Steam Deck): clang / clang++ 18+, CMake, Ninja and Python 3 from the
        // system's packages (docs/phase6-linux.md lists them), found on PATH.
        tools.env = std::env::vars().collect();
        tools.clang_cl = find_on_path(&tools.env, "clang++");
        tools.cmake = find_on_path(&tools.env, "cmake");
        tools.ninja = find_on_path(&tools.env, "ninja");
        tools.python = find_on_path(&tools.env, "python3");
        if tools.clang_cl.is_none() || find_on_path(&tools.env, "clang").is_none() {
            tools.problems.push("clang and clang++ (18 or newer) were not found: install them with your system's packages".into());
        }
        check_common(source, &mut tools);
        return tools;
    }
    let vswhere = PathBuf::from(r"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe");
    let install = Command::new(&vswhere)
        .args(["-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"])
        .output()
        .ok()
        .and_then(|o| String::from_utf8(o.stdout).ok())
        .map(|s| s.trim().to_string())
        .filter(|s| !s.is_empty());
    let vcvars = install.map(|i| PathBuf::from(i).join(r"VC\Auxiliary\Build\vcvars64.bat")).filter(|p| p.is_file());
    match &vcvars {
        Some(v) => {
            // `set` after vcvars64: the environment MSVC's tools need (cl, link, the Windows SDK).
            // raw_arg: cmd.exe needs the quotes as written, not escaped the C runtime's way.
            // It now and then gives nothing when started from the launcher (about 1 run in 5,
            // never by hand): tried up to 3 times, and the last exit code and stderr reported.
            let mut why = String::new();
            for attempt in 0..3 {
                if attempt > 0 {
                    std::thread::sleep(std::time::Duration::from_millis(500));
                }
                let mut c = Command::new("cmd");
                c.stdin(Stdio::null());
                #[cfg(windows)]
                {
                    use std::os::windows::process::CommandExt;
                    c.creation_flags(0x0800_0000); // CREATE_NO_WINDOW
                    c.raw_arg(format!("/d /c \"call \"{}\" >nul && set\"", v.display()));
                }
                match c.output() {
                    Ok(out) => {
                        for line in String::from_utf8_lossy(&out.stdout).lines() {
                            if let Some((k, v)) = line.split_once('=') {
                                tools.env.insert(k.to_string(), v.to_string());
                            }
                        }
                        why = format!("exit {:?}, stderr: {}", out.status.code(), String::from_utf8_lossy(&out.stderr).trim());
                    }
                    Err(e) => why = e.to_string(),
                }
                if !tools.env.is_empty() {
                    if attempt > 0 {
                        tools.warnings.push(format!("{} gave no environment {attempt} time(s) before it worked ({why})", v.display()));
                    }
                    break;
                }
            }
            if tools.env.is_empty() {
                tools.problems.push(format!("{} did not run, 3 tries ({why})", v.display()));
            }
        }
        None => tools.problems.push(
            "Visual Studio's C++ build tools (\"Desktop development with C++\", with a Windows SDK) were not found: install Visual Studio Build Tools 2022".into(),
        ),
    }
    tools.vcvars = vcvars;
    if tools.env.is_empty() {
        tools.env = std::env::vars().collect();
    }
    // LLVM first on PATH, as the README's build does.
    let llvm = PathBuf::from(r"C:\Program Files\LLVM\bin");
    if llvm.join("clang-cl.exe").is_file() {
        let key = tools.env.keys().find(|k| k.eq_ignore_ascii_case("PATH")).cloned().unwrap_or_else(|| "PATH".into());
        let old = tools.env.get(&key).cloned().unwrap_or_default();
        tools.env.insert(key, format!("{};{old}", llvm.display()));
    }
    tools.clang_cl = find_on_path(&tools.env, "clang-cl.exe");
    tools.cmake = find_on_path(&tools.env, "cmake.exe");
    tools.ninja = find_on_path(&tools.env, "ninja.exe");
    tools.python = find_on_path(&tools.env, "py.exe").or_else(|| find_on_path(&tools.env, "python.exe"));
    if tools.clang_cl.is_none() {
        tools.problems.push("LLVM's clang-cl (18 or newer) was not found: install LLVM for Windows".into());
    }
    check_common(source, &mut tools);
    tools
}

/// The C and C++ compilers CMake is given: clang-cl on Windows (MSVC's headers and libraries),
/// clang / clang++ elsewhere.
fn compilers() -> [&'static str; 2] {
    if cfg!(windows) { ["-DCMAKE_C_COMPILER=clang-cl", "-DCMAKE_CXX_COMPILER=clang-cl"] } else { ["-DCMAKE_C_COMPILER=clang", "-DCMAKE_CXX_COMPILER=clang++"] }
}

/// One file of each submodule the build needs: their absence means the submodules are not
/// checked out.
const SUBMODULE_FILES: [&str; 5] =
    ["tools/XenonRecomp/CMakeLists.txt", "tools/XenosRecomp/CMakeLists.txt", "runtime/thirdparty/SDL/CMakeLists.txt", "runtime/thirdparty/zlib/CMakeLists.txt", "runtime/thirdparty/imgui/imgui.h"];

/// Whether every submodule of the launcher's own clone, nested ones too, is checked out at
/// the commit the source pins (git marks the others `-` not checked out, `+` another commit).
fn submodules_ready(source: &Path) -> bool {
    SUBMODULE_FILES.iter().all(|f| source.join(f).is_file())
        && crate::updates::git(source, &["submodule", "status", "--recursive"])
            .is_ok_and(|status| !status.lines().any(|l| l.starts_with('-') || l.starts_with('+')))
}

/// The checks every OS shares: CMake, Ninja, Python 3 and the source tree's submodules.
fn check_common(source: &Path, tools: &mut Tools) {
    if tools.cmake.is_none() {
        tools.problems.push("CMake (3.20 or newer) was not found".into());
    }
    if tools.ninja.is_none() {
        tools.problems.push("Ninja was not found".into());
    }
    if tools.python.is_none() {
        tools.problems.push("Python 3 was not found: it unpacks default.xex (tools/xex_unpack.py)".into());
    }
    for sub in SUBMODULE_FILES {
        if !source.join(sub).is_file() {
            tools.problems.push(format!("the source tree has no {sub}: its submodules are missing (git submodule update --init --recursive)"));
        }
    }
    for e in TITLES.iter().flat_map(|t| t.exes) {
        if !source.join("tools").join(e.recomp).join("config.toml").is_file() {
            tools.problems.push(format!("{} is not the port's source tree (no tools/{}/config.toml)", source.display(), e.recomp));
            break;
        }
    }
}

struct Runner<'a> {
    report: &'a mut dyn Report,
    log: File,
    cancel: Arc<AtomicBool>,
    child: Arc<Mutex<Option<Child>>>,
}

impl Runner<'_> {
    fn line(&mut self, text: &str) {
        let _ = writeln!(self.log, "{text}");
        self.report.line(text);
    }

    fn cancelled(&self) -> bool {
        self.cancel.load(Ordering::Relaxed)
    }

    /// Runs a command, logging every line. `parse` turns a line into the step's progress.
    fn run(&mut self, step: usize, cmd: &mut Command, parse: &dyn Fn(&str) -> Option<f32>) -> io::Result<()> {
        self.line(&format!("> {:?}", cmd));
        let mut child = cmd.stdout(Stdio::piped()).stderr(Stdio::piped()).stdin(Stdio::null()).spawn()?;
        let (tx, rx) = std::sync::mpsc::channel::<String>();
        let mut readers = Vec::new();
        for pipe in [child.stdout.take().map(|p| Box::new(p) as Box<dyn io::Read + Send>), child.stderr.take().map(|p| Box::new(p) as Box<dyn io::Read + Send>)].into_iter().flatten() {
            let tx = tx.clone();
            readers.push(std::thread::spawn(move || {
                for line in BufReader::new(pipe).split(b'\n').map_while(Result::ok) {
                    let _ = tx.send(String::from_utf8_lossy(&line).trim_end().to_string());
                }
            }));
        }
        drop(tx);
        *self.child.lock().unwrap() = Some(child);
        for line in rx {
            if let Some(f) = parse(&line) {
                self.report.progress(step, f);
            }
            self.line(&line);
        }
        for r in readers {
            let _ = r.join();
        }
        let status = self.child.lock().unwrap().take().map(|mut c| c.wait()).transpose()?;
        if self.cancelled() {
            return Err(io::Error::other("cancelled"));
        }
        match status {
            Some(s) if s.success() => Ok(()),
            Some(s) => Err(io::Error::other(format!("exited with {s}"))),
            None => Err(io::Error::other("the process was stopped")),
        }
    }
}

/// Ninja's "[12/345] ..." lines.
fn ninja_progress(line: &str) -> Option<f32> {
    let rest = line.strip_prefix('[')?;
    let (pair, _) = rest.split_once(']')?;
    let (n, m) = pair.split_once('/')?;
    let (n, m) = (n.trim().parse::<f32>().ok()?, m.trim().parse::<f32>().ok()?);
    (m > 0.0).then(|| n / m)
}

/// The game's "Shader prebuild progress: N of M" lines.
fn prebuild_progress(line: &str) -> Option<f32> {
    let at = line.find("Shader prebuild progress: ")?;
    let rest = &line[at + 26..];
    let (n, m) = rest.split_once(" of ")?;
    let (n, m) = (n.trim().parse::<f32>().ok()?, m.trim().parse::<f32>().ok()?);
    (m > 0.0).then(|| n / m)
}

fn hex(digest: &[u8]) -> String {
    digest.iter().map(|b| format!("{b:02X}")).collect()
}

fn sha256_file(path: &Path) -> io::Result<String> {
    let mut f = File::open(path)?;
    let mut h = Sha256::new();
    let mut buf = vec![0u8; 1 << 20];
    loop {
        let n = io::Read::read(&mut f, &mut buf)?;
        if n == 0 {
            break;
        }
        h.update(&buf[..n]);
    }
    Ok(hex(&h.finalize()))
}

/// Writes `t`'s files into `source/<title>/game`. `done` and `total` count bytes across every
/// title this build extracts, for the step's bar. Returns whether anything was written.
fn extract(r: &mut Runner, paths: &Paths, t: &Title, copy: &Candidate, done: &mut u64, total: u64) -> io::Result<bool> {
    let dest = paths.game_dir(t);
    fs::create_dir_all(&dest)?;
    let mut wrote = false;
    let out_path = |rel: &str| -> io::Result<PathBuf> {
        // Paths come from the manifest only, so nothing can land outside `dest`.
        let p = dest.join(rel.split('/').collect::<PathBuf>());
        if let Some(parent) = p.parent() {
            fs::create_dir_all(parent)?;
        }
        Ok(p)
    };
    let mut partition = match copy.kind {
        Kind::Folder => None,
        _ => Some(Partition::open(copy)?),
    };
    let entries = match &mut partition {
        Some(p) => p.entries()?,
        None => Vec::new(),
    };
    for want in t.files.iter() {
        let target = out_path(want.path)?;
        if target.metadata().is_ok_and(|m| m.len() == want.size) {
            *done += want.size;
            continue;
        }
        r.line(&format!("{}: writing {}", t.id, want.path));
        wrote = true;
        let tmp = target.with_extension("partial");
        {
            let mut out = io::BufWriter::new(File::create(&tmp)?);
            match &mut partition {
                Some(p) => {
                    let entry = entries
                        .iter()
                        .find(|e| e.path.eq_ignore_ascii_case(want.path))
                        .ok_or_else(|| io::Error::other(format!("{} is not in the copy", want.path)))?;
                    let mut error = None;
                    let cancel = r.cancel.clone();
                    let ok = p.read_file(entry, |bytes| {
                        if let Err(e) = out.write_all(bytes) {
                            error = Some(e);
                            return false;
                        }
                        *done += bytes.len() as u64;
                        r.report.progress(1, *done as f32 / total.max(1) as f32);
                        !cancel.load(Ordering::Relaxed)
                    })?;
                    if let Some(e) = error {
                        return Err(e);
                    }
                    if !ok {
                        return Err(io::Error::other("cancelled"));
                    }
                }
                None => {
                    let mut src = File::open(copy.path.join(want.path))?;
                    io::copy(&mut src, &mut out)?;
                    *done += want.size;
                    r.report.progress(1, *done as f32 / total.max(1) as f32);
                }
            }
            out.flush()?;
        }
        fs::rename(&tmp, &target)?;
    }
    Ok(wrote)
}

/// tools\<exe>\config.toml for this build, in the build folder as `config_<exe>.toml`.
/// XenonRecomp joins every path in it to the config's own folder as text (directoryPath +
/// path), so the paths must be relative to it: the switch tables are copied in beside it, and
/// the xex and the output are inside it.
fn write_recomp_config(paths: &Paths, t: &Title, e: &Exe) -> io::Result<PathBuf> {
    let tools = paths.source.join("tools").join(e.recomp);
    let text = fs::read_to_string(tools.join("config.toml"))?;
    let tables = format!("switch_tables_{}.toml", e.recomp);
    fs::copy(tools.join("switch_tables.toml"), paths.work.join(&tables))?;
    let mut out = String::new();
    for line in text.lines() {
        let key = line.split('=').next().unwrap_or("").trim();
        let line = match key {
            "file_path" => format!("file_path = \"source/{}/{}\"", t.id, e.unpacked_name()),
            "out_directory_path" => format!("out_directory_path = \"recomp/{}/generated\"", e.recomp),
            "switch_table_file_path" => format!("switch_table_file_path = \"{tables}\""),
            _ => line.to_string(),
        };
        out.push_str(&line);
        out.push('\n');
    }
    let config = paths.work.join(format!("config_{}.toml", e.recomp));
    fs::write(&config, out)?;
    Ok(config)
}

fn newer(a: &Path, b: &Path) -> bool {
    match (a.metadata().and_then(|m| m.modified()), b.metadata().and_then(|m| m.modified())) {
        (Ok(a), Ok(b)) => a >= b,
        _ => false,
    }
}

/// Runs the whole pipeline for `copies` (each a title and its verified copy). Returns the
/// log's path; Err holds the failing step and why.
pub fn build(paths: &Paths, copies: &[(&'static Title, Candidate)], report: &mut dyn Report, cancel: Arc<AtomicBool>, child: Arc<Mutex<Option<Child>>>) -> Result<PathBuf, (usize, String)> {
    if copies.is_empty() {
        return Err((0, "no title chosen: check a copy in Add Discs first".into()));
    }
    fs::create_dir_all(&paths.work).map_err(|e| (0, e.to_string()))?;
    fs::create_dir_all(&paths.logs).map_err(|e| (0, e.to_string()))?;
    let stamp = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    let log_path = paths.logs.join(format!("build-{stamp}.log"));
    let log = File::create(&log_path).map_err(|e| (0, e.to_string()))?;
    for (t, _) in copies {
        let _ = fs::remove_file(paths.built_marker(t));
    }
    let mut r = Runner { report, log, cancel, child };
    r.line(&format!("BK Trilogy launcher build: source {}", paths.source.display()));
    for (t, copy) in copies {
        r.line(&format!("  {} ({}): {} ({})", t.name, t.title_id, copy.path.display(), copy.kind.name()));
    }

    macro_rules! step {
        ($i:expr, $body:expr) => {{
            if r.cancelled() {
                return Err(($i, "cancelled".into()));
            }
            r.report.step($i, StepState::Running, "");
            r.line(&format!("== {}", STEPS[$i]));
            let result: io::Result<Option<String>> = $body;
            match result {
                Ok(Some(skip)) => r.report.step($i, StepState::Skipped, &skip),
                Ok(None) => {
                    r.report.progress($i, 1.0);
                    r.report.step($i, StepState::Done, "")
                }
                Err(e) => {
                    let why = e.to_string();
                    r.line(&format!("FAILED: {why}"));
                    r.report.step($i, StepState::Failed, &why);
                    return Err(($i, why));
                }
            }
        }};
    }

    let mut tools = Tools::default();
    step!(0, 'preflight: {
        if let Some((root, remote)) = &paths.get_source {
            // The launcher's own clone: made on the first build, repaired when a clone stopped
            // before its submodules, and its pinned SDKs topped up (only missing files download).
            let unreachable = |e: &str| {
                if e.contains("could not read Username") || e.contains("Repository not found") {
                    " (GitHub refused a repository the source needs: it is private or gone)"
                } else {
                    " (the first build needs Git and an internet connection)"
                }
            };
            if !crate::updates::is_port_tree(&paths.source) {
                let tag = crate::updates::own_tag();
                r.line(&format!("no source yet: cloning {remote} ({tag}) with its submodules into {}", paths.source.display()));
                r.report.step(0, StepState::Running, "getting the source (first build only)");
                match crate::updates::get_source_at(root, remote, Some(&tag)) {
                    Ok(out) => r.line(&out),
                    Err(e) => {
                        r.line(&format!("the source could not be cloned: {e}"));
                        break 'preflight Err(io::Error::other(format!("the source could not be cloned{}: {e}", unreachable(&e))));
                    }
                }
            }
            if crate::updates::is_port_tree(&paths.source) && !submodules_ready(&paths.source) {
                r.line("the source's submodules are not all there: fetching them");
                r.report.step(0, StepState::Running, "getting the source's submodules");
                // GitHub now and then times a fetch out (seen: 300 s, then 1 s on the next try).
                let mut result = Ok(String::new());
                for attempt in 0..3 {
                    if attempt > 0 {
                        r.line(&format!("retrying the submodules ({})", attempt + 1));
                    }
                    result = crate::updates::git(&paths.source, &["submodule", "update", "--init", "--recursive", "--depth", "1"]);
                    if submodules_ready(&paths.source) || result.as_ref().is_err_and(|e| !unreachable(e).contains("internet")) {
                        break;
                    }
                }
                if let Err(e) = result {
                    r.line(&format!("the submodules could not be fetched: {e}"));
                    break 'preflight Err(io::Error::other(format!("the source's submodules could not be fetched{}: {e}", unreachable(&e))));
                }
                if !submodules_ready(&paths.source) {
                    break 'preflight Err(io::Error::other(format!(
                        "{}: some of its submodules are missing after 3 tries (git submodule status --recursive shows them); press Build again",
                        paths.source.display()
                    )));
                }
            }
            if crate::updates::is_port_tree(&paths.source) {
                r.report.step(0, StepState::Running, "checking the pinned SDKs");
                match crate::updates::fetch_sdks(&paths.source) {
                    Ok(out) => r.line(&out),
                    // The build reports each missing optional SDK itself (its STATUS lines).
                    Err(e) => r.line(&format!("warning: {e}")),
                }
            }
        }
        if !crate::updates::is_port_tree(&paths.source) {
            // One clear reason, not a list of every file a missing tree lacks.
            break 'preflight Err(io::Error::other(format!(
                "{} is not the port's source tree: set launcher.ini Source to a checkout of {} (with its submodules), or remove that line so the build clones one",
                paths.source.display(),
                crate::updates::DEFAULT_REMOTE
            )));
        }
        tools = find_tools(&paths.source);
        for w in &tools.warnings {
            r.line(&format!("warning: {w}"));
        }
        // CMake keeps object paths under 250 characters; a deep build folder runs out of room
        // (seen at 150 characters: XenonRecomp's xxHash objects).
        let depth = paths.work.as_os_str().len();
        if depth > 110 {
            tools.problems.push(format!(
                "the build folder's path is {depth} characters long ({}); keep it under 110 (install, or put the portable launcher in a shorter folder)",
                paths.work.display()
            ));
        }
        if !paths.xex_unpack().is_file() {
            tools.problems.push(format!("the source tree has no {}", paths.xex_unpack().display()));
        }
        let free = crate::diag::free_space(&paths.work).unwrap_or(u64::MAX);
        let new_titles = copies.iter().filter(|(t, _)| !paths.game_dir(t).is_dir()).count();
        let need = if paths.port().is_dir() { build_space(new_titles) - (6u64 << 30) } else { build_space(copies.len()) };
        if free < need / 2 {
            tools.problems.push(format!("only {} GB free on the build drive ({} GB needed for {} title(s))", free >> 30, need >> 30, copies.len()));
        }
        if tools.problems.is_empty() { Ok(None) } else { Err(io::Error::other(tools.problems.join("; "))) }
    });
    let env = tools.env.clone();
    let cmake = tools.cmake.clone().unwrap_or_default();
    let cmd = |exe: &Path| {
        let mut c = Command::new(exe);
        c.env_clear().envs(&env);
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            c.creation_flags(0x0800_0000); // CREATE_NO_WINDOW
        }
        c
    };

    step!(1, {
        let total: u64 = copies.iter().map(|(t, _)| t.total_size()).sum();
        let mut done = 0u64;
        let mut wrote = false;
        let mut result = Ok(());
        for (t, copy) in copies {
            match extract(&mut r, paths, t, copy, &mut done, total) {
                Ok(w) => wrote |= w,
                Err(e) => {
                    result = Err(io::Error::other(format!("{}: {e}", t.name)));
                    break;
                }
            }
        }
        result.map(|_| (!wrote).then(|| "already there".to_string()))
    });

    step!(2, {
        let mut unpacked = 0;
        let mut result = Ok(());
        for (t, _) in copies {
            for e in t.exes {
                let out = paths.xex(t, e);
                if out.is_file() && sha256_file(&out).ok().as_deref() == Some(e.unpacked_sha256) {
                    continue;
                }
                let python = tools.python.clone().unwrap_or_default();
                let mut c = cmd(&python);
                if python.file_stem().is_some_and(|s| s.eq_ignore_ascii_case("py")) {
                    c.arg("-3");
                }
                result = r
                    .run(2, c.arg("-I").arg(paths.xex_unpack()).arg(paths.game_dir(t).join(e.xex_name())).arg(&out), &|_| None)
                    .and_then(|_| sha256_file(&out))
                    .and_then(|h| {
                        if h == e.unpacked_sha256 { Ok(()) } else { Err(io::Error::other(format!("{}: {} has SHA-256 {h}, not phase0's", t.name, e.unpacked_name()))) }
                    });
                if result.is_err() {
                    break;
                }
                unpacked += 1;
            }
            if result.is_err() {
                break;
            }
        }
        result.map(|_| (unpacked == 0).then(|| "already there".to_string()))
    });

    step!(3, {
        if paths.xenonrecomp_exe().is_file() {
            Ok(Some("already built".into()))
        } else {
            let dir = paths.work.join("xenonrecomp");
            r.run(
                3,
                cmd(&cmake)
                    .arg("-S")
                    .arg(paths.source.join("tools").join("XenonRecomp"))
                    .arg("-B")
                    .arg(&dir)
                    .args(["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"])
                    .args(compilers()),
                &|_| None,
            )
            .and_then(|_| r.run(3, cmd(&cmake).arg("--build").arg(&dir).args(["--target", "XenonRecomp"]), &ninja_progress))
            .map(|_| None)
        }
    });

    step!(4, {
        let exes: Vec<(&Title, &Exe)> = copies.iter().flat_map(|(t, _)| t.exes.iter().map(move |e| (*t, e))).collect();
        let mut recompiled = 0;
        let mut result = Ok(());
        for (n, (t, e)) in exes.iter().enumerate() {
            let out = paths.recomp(e);
            let mapping = out.join("ppc_func_mapping.cpp");
            let config_src = paths.source.join("tools").join(e.recomp).join("config.toml");
            let tables = paths.source.join("tools").join(e.recomp).join("switch_tables.toml");
            if mapping.is_file() && newer(&mapping, &config_src) && newer(&mapping, &tables) && newer(&mapping, &paths.xex(t, e)) {
                continue;
            }
            let _ = fs::remove_dir_all(&out);
            let header = paths.source.join("tools").join("XenonRecomp").join("XenonUtils").join("ppc_context.h");
            result = fs::create_dir_all(&out)
                .and_then(|_| write_recomp_config(paths, t, e))
                .and_then(|config| r.run(4, cmd(&paths.xenonrecomp_exe()).arg(&config).arg(&header).current_dir(paths.source.join("tools")), &|_| None))
                .and_then(|_| if mapping.is_file() { Ok(()) } else { Err(io::Error::other(format!("XenonRecomp wrote no ppc_func_mapping.cpp for {}", e.recomp))) });
            if result.is_err() {
                break;
            }
            recompiled += 1;
            r.report.progress(4, (n + 1) as f32 / exes.len() as f32);
        }
        result.map(|_| (recompiled == 0).then(|| "already recompiled".to_string()))
    });

    step!(5, {
        let slash = |p: &Path| p.display().to_string().replace('\\', "/");
        let mut args: Vec<String> = vec![
            "-G".into(),
            "Ninja".into(),
            compilers()[0].into(),
            compilers()[1].into(),
            "-DCMAKE_BUILD_TYPE=RelWithDebInfo".into(),
            format!("-DBK_SOURCE_ROOT={}", slash(&paths.source_root())),
            format!("-DBK_RECOMP_ROOT={}", slash(&paths.recomp_root())),
        ];
        // Every title recompiled here, now or by an earlier build, stays built.
        for t in &TITLES {
            args.push(format!("-D{}={}", t.cmake_switch, if paths.recompiled(t) { "ON" } else { "OFF" }));
        }
        r.run(5, cmd(&cmake).arg("-S").arg(&paths.source).arg("-B").arg(paths.port()).args(&args), &|_| None).map(|_| None)
    });

    step!(6, r.run(6, cmd(&cmake).arg("--build").arg(paths.port()), &ninja_progress).map(|_| None));

    step!(7, {
        let mut result = Ok(());
        for (n, (t, _)) in copies.iter().enumerate() {
            let dir = paths.profile_dir(t);
            let count = copies.len() as f32;
            let parse = move |line: &str| prebuild_progress(line).map(|f| (n as f32 + f) / count);
            result = fs::create_dir_all(dir.join("config")).and_then(|_| fs::create_dir_all(dir.join("saves"))).and_then(|_| {
                r.run(
                    7,
                    cmd(&paths.game_exe(t))
                        .arg(paths.xex(t, &t.exes[0]))
                        .arg("--game-dir")
                        .arg(paths.game_dir(t))
                        .arg("--config-dir")
                        .arg(dir.join("config"))
                        .arg("--save-dir")
                        .arg(dir.join("saves"))
                        .args(["--mute", "--prebuild-shaders"])
                        .current_dir(paths.runtime_dir()),
                    &parse,
                )
            });
            if result.is_err() {
                break;
            }
        }
        result.map(|_| None)
    });

    // The upscaler modules' files, kept so the Tools page can take them away and put them back.
    if let Err(e) = crate::modules::capture(&paths.runtime_dir(), &paths.work) {
        r.line(&format!("warning: modules not kept: {e}"));
    }
    for (t, copy) in copies {
        let _ = fs::write(paths.built_marker(t), format!("source = {}\ncopy = {}\nfinished = {stamp}\n", paths.source.display(), copy.path.display()));
    }
    r.line("Build finished.");
    Ok(log_path)
}

/// The build's own mods folder (the PC Settings menu package).
pub fn built_mods(paths: &Paths) -> PathBuf {
    paths.runtime_dir().join("mods")
}

/// Starts the game with a profile's folders (setup::game_args), logging to `log`. The caller
/// assembles the profile's active-mods folder first (mods::assemble).
pub fn launch(paths: &Paths, t: &Title, profile_args: &[String], log: &Path) -> io::Result<Child> {
    Command::new(paths.game_exe(t))
        .arg(paths.xex(t, &t.exes[0]))
        .arg("--game-dir")
        .arg(paths.game_dir(t))
        .args(profile_args)
        .arg("--log")
        .arg(log)
        .current_dir(paths.runtime_dir())
        .spawn()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn progress_lines() {
        assert_eq!(ninja_progress("[12/48] Building CXX object x.obj"), Some(0.25));
        assert_eq!(ninja_progress("[not a count]"), None);
        assert_eq!(ninja_progress("-- Configuring done"), None);
        assert_eq!(prebuild_progress("[   3.2238] [GPU   ] INFO  Shader prebuild progress: 106 of 424"), Some(0.25));
        assert_eq!(prebuild_progress("Shader prebuild: 108 pixel shaders"), None);
    }

    #[test]
    fn hashes_are_whole() {
        // docs/phase0.md, each default_unpacked.xex
        let firsts: Vec<&str> = TITLES.iter().map(|t| &t.exes[0].unpacked_sha256[..8]).collect();
        assert_eq!(firsts, ["ADB3AECD", "F2FED398", "8BD6C04D"]);
        assert!(build_space(3) > build_space(1));
    }

    #[test]
    fn overall_share() {
        assert_eq!(overall(0, 0.0), 0.0);
        assert!((overall(7, 1.0) - 1.0).abs() < 1e-6);
        assert!(overall(6, 0.5) > overall(5, 1.0));
    }

    #[test]
    fn first_build_without_a_source_tree_clones_it() {
        // A released launcher (no source tree where it was compiled): step 1 clones the
        // launcher's own source first, so pre-flight checks a real tree, not an empty path.
        use crate::updates::git;
        let t = std::env::temp_dir().join("bk_launcher_first_build");
        let _ = fs::remove_dir_all(&t);
        let upstream = t.join("upstream");
        fs::create_dir_all(upstream.join("tools")).unwrap();
        git(&upstream, &["init", "--quiet", "--initial-branch=main"]).unwrap();
        fs::write(upstream.join("tools").join("xex_unpack.py"), "").unwrap();
        fs::create_dir_all(upstream.join("launcher")).unwrap();
        fs::write(upstream.join("launcher").join("Cargo.toml"), "").unwrap();
        git(&upstream, &["add", "."]).unwrap();
        git(&upstream, &["-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-m", "tree"]).unwrap();
        let path = upstream.to_string_lossy().replace('\\', "/");
        let remote = if path.starts_with('/') { format!("file://{path}") } else { format!("file:///{path}") };

        let root = t.join("data");
        let source = crate::updates::managed_source(&root);
        let paths = Paths { source: source.clone(), work: root.join("builds").join("current"), profile: root.join("p"), logs: root.join("logs"), get_source: Some((root.clone(), remote)) };
        let copy = Candidate { kind: crate::evidence::Kind::Folder, path: t.join("copy"), size: 0, title: Some(&TITLES[2]) };
        struct Lines(Vec<String>);
        impl Report for Lines {
            fn step(&mut self, _: usize, _: StepState, _: &str) {}
            fn progress(&mut self, _: usize, _: f32) {}
            fn line(&mut self, text: &str) {
                self.0.push(text.to_string());
            }
        }
        let mut lines = Lines(Vec::new());
        let (step, why) = build(&paths, &[(&TITLES[2], copy)], &mut lines, Arc::default(), Arc::default()).unwrap_err();
        assert_eq!(step, 0);
        assert!(source.join("tools").join("xex_unpack.py").is_file(), "cloned");
        assert!(lines.0.iter().any(|l| l.starts_with("no source yet: cloning")), "{:?}", lines.0);
        // The test tree has no submodules or game configs: pre-flight now names those, in the clone.
        assert!(why.contains("submodules are missing") && why.contains(&source.display().to_string()), "{why}");
        assert!(!why.contains("xex_unpack.py"), "{why}");
        assert_eq!(crate::setup::read_setting(&root, "Source").as_deref(), Some(source.to_string_lossy().as_ref()));

        // A Source the player set that is not the port's tree: one reason, nothing cloned.
        let elsewhere = t.join("not-a-tree");
        let paths = Paths { source: elsewhere.clone(), get_source: None, ..paths };
        let copy = Candidate { kind: crate::evidence::Kind::Folder, path: t.join("copy"), size: 0, title: Some(&TITLES[2]) };
        let (_, why) = build(&paths, &[(&TITLES[2], copy)], &mut lines, Arc::default(), Arc::default()).unwrap_err();
        assert!(why.contains("is not the port's source tree") && !why.contains("submodules are missing"), "{why}");
        assert!(!elsewhere.exists());
    }

    #[test]
    fn recomp_configs_point_inside_the_build_folder() {
        let source = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("..");
        let work = std::env::temp_dir().join("bk_launcher_pipeline_config");
        let _ = fs::remove_dir_all(&work);
        fs::create_dir_all(&work).unwrap();
        let paths = Paths { source: source.clone(), work: work.clone(), profile: work.join("p"), logs: work.join("logs"), get_source: None };
        for t in &TITLES {
            for e in t.exes {
                let config = write_recomp_config(&paths, t, e).unwrap();
                assert_eq!(config.parent(), Some(work.as_path()));
                let text = fs::read_to_string(config).unwrap();
                assert!(text.contains(&format!("file_path = \"source/{}/{}\"", t.id, e.unpacked_name())), "{text}");
                assert!(text.contains(&format!("out_directory_path = \"recomp/{}/generated\"", e.recomp)));
                assert!(text.contains(&format!("switch_table_file_path = \"switch_tables_{}.toml\"", e.recomp)));
                assert!(work.join(format!("switch_tables_{}.toml", e.recomp)).is_file());
                // The paths XenonRecomp joins to the config's folder are the ones the build uses.
                assert_eq!(work.join("source").join(t.id).join(e.unpacked_name()), paths.xex(t, e));
                assert_eq!(work.join("recomp").join(e.recomp).join("generated"), paths.recomp(e));
                assert!(!text.contains("../"), "no path into the repository's own folders");
                // Everything else is kept.
                let original = fs::read_to_string(source.join("tools").join(e.recomp).join("config.toml")).unwrap();
                assert_eq!(text.lines().count(), original.lines().count());
            }
        }
        // Each title's games and folders are its own.
        let exes: Vec<PathBuf> = TITLES.iter().map(|t| paths.game_exe(t)).collect();
        assert!(exes[0].ends_with(format!("BigBumpinRecomp{}", std::env::consts::EXE_SUFFIX)));
        assert!(exes[2].ends_with(format!("SneakKingRecomp{}", std::env::consts::EXE_SUFFIX)));
        assert_ne!(paths.profile_dir(&TITLES[0]), paths.profile_dir(&TITLES[1]));
        assert!(!paths.built(&TITLES[0]));
    }

    #[test]
    fn this_pc_has_the_tools() {
        let source = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("..");
        let tools = find_tools(&source);
        eprintln!("{:?} {:?} {:?} {:?} {:?} problems {:?}", tools.vcvars, tools.clang_cl, tools.cmake, tools.ninja, tools.python, tools.problems);
        if std::env::var_os("BK_DUMP_DIR").is_some() {
            assert!(tools.problems.is_empty(), "{:?}", tools.problems);
        }
    }
}
