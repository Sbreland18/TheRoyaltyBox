#!/bin/sh
# Builds dist/BKTrilogyLauncher-x86_64.AppImage from a Linux release build of the launcher.
#
# Needs appimagetool (https://github.com/AppImage/appimagetool), which this script does not
# download: put it on PATH or point APPIMAGETOOL at it. Run from launcher/:
#     cargo build --release --locked
#     APPIMAGETOOL=/path/to/appimagetool-x86_64.AppImage sh packaging/linux/make-appimage.sh
# APPIMAGETOOL may also be a small wrapper script, for example one that adds
# --runtime-file <type2 runtime> when appimagetool cannot download the runtime itself.
# Inside the AppImage the launcher uses $APPIMAGE as its own file (setup::launcher_exe), so
# Install copies the AppImage and Run Portable keeps its data beside it.
# Run-time requirement: libxkbcommon-x11 (Debian/Ubuntu: libxkbcommon-x11-0), loaded by Slint's
# window layer; desktop distributions and SteamOS normally have it (a minimal Ubuntu does not).
# Packaged for v0.1.1 (first release: v0.1.0) with appimagetool 1.9.1 (docs/third-party-licenses.md).
# The launcher links against the system's fontconfig, X11/xkbcommon and (at run time, through
# the loader) libvulkan.so.1; those come from the user's distribution, not the AppImage.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
launcher=$(cd "$here/../.." && pwd)
bin="${CARGO_TARGET_DIR:-$launcher/target}/release/BKTrilogyLauncher"
tool=${APPIMAGETOOL:-$(command -v appimagetool || command -v appimagetool-x86_64.AppImage || true)}

[ -x "$bin" ] || { echo "no $bin: run 'cargo build --release --locked' first" >&2; exit 1; }
[ -n "$tool" ] && [ -x "$tool" ] || { echo "appimagetool not found: put it on PATH or set APPIMAGETOOL" >&2; exit 1; }

app="$launcher/dist/AppDir"
rm -rf "$app"
mkdir -p "$app/usr/bin" "$app/usr/share/icons/hicolor/256x256/apps"
cp "$bin" "$app/usr/bin/BKTrilogyLauncher"
cp "$launcher/../tools/icon/bktrilogy-256.png" "$app/usr/share/icons/hicolor/256x256/apps/bktrilogy-launcher.png"
cp "$launcher/../tools/icon/bktrilogy-256.png" "$app/bktrilogy-launcher.png"
cat > "$app/bktrilogy-launcher.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=BK Trilogy Launcher
Comment=BK Trilogy: Big Bumpin', Pocketbike Racer and Sneak King launcher and builder
Exec=BKTrilogyLauncher
Icon=bktrilogy-launcher
Terminal=false
Categories=Game;
StartupWMClass=BKTrilogyLauncher
DESKTOP
cat > "$app/AppRun" <<'APPRUN'
#!/bin/sh
here=$(dirname "$(readlink -f "$0")")
exec "$here/usr/bin/BKTrilogyLauncher" "$@"
APPRUN
chmod +x "$app/AppRun"

out="$launcher/dist/BKTrilogyLauncher-x86_64.AppImage"
ARCH=x86_64 "$tool" "$app" "$out"
( cd "$launcher/dist" && sha256sum "$(basename "$out")" > "$(basename "$out").sha256" )
echo "built $out"
