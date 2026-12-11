#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Mineral Glass installer and updater. Install or update with one line:
#
#   curl -fsSL https://raw.githubusercontent.com/LucipurrsDad/mineral-glass/main/install.sh | bash
#
# It keeps a checkout under ~/.local/share/mineralGL/src, builds it as you,
# and installs to /usr, which asks for your password once. It sets up a daily
# update check (a systemd user timer) but leaves it OFF: turn it on under
# System Settings -> Desktop Effects -> Mineral Glass -> Automatic updates,
# or install with MINERALGL_AUTO_UPDATE=1. Updating keeps the user's choice.
# A first install also adds the Mineral Glass Settings shortcut to the system
# tray (once; if you remove it, it stays removed).
#
# Options (environment):
#   MINERALGL_AUTO_UPDATE=1   turn the daily update check on
#   MINERALGL_AUTO_UPDATE=0   turn it off (also on an existing install)
#   MINERALGL_TRAY=0          do not add the settings shortcut to the tray
#   MINERALGL_BRANCH=name     branch to follow (default: main)
#   MINERALGL_PREFIX=/usr     install prefix
#   MINERALGL_DRY_RUN=1       fetch and build only; install nothing, enable nothing
#
# Arguments:
#   --auto     run by the timer: stay quiet when up to date, notify on results
#   --check    only report whether an update is available
set -euo pipefail

repo="${MINERALGL_REPO:-https://github.com/LucipurrsDad/mineral-glass.git}"
branch="${MINERALGL_BRANCH:-main}"
prefix="${MINERALGL_PREFIX:-/usr}"
data="${XDG_DATA_HOME:-$HOME/.local/share}/mineralGL"
state="${XDG_STATE_HOME:-$HOME/.local/state}/mineralGL"
units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
src="$data/src"
mode="${1:-install}"
dry="${MINERALGL_DRY_RUN:-0}"

say() { printf '==> %s\n' "$*"; }
notify() {
    # Desktop notification for the unattended run; harmless when unavailable.
    if [[ "$mode" == "--auto" ]] && command -v notify-send >/dev/null 2>&1; then
        notify-send --app-name="Mineral Glass" --icon=preferences-desktop-theme "Mineral Glass" "$1" || true
    fi
    say "$1"
}
fail() {
    notify "$1"
    exit 1
}

missing=()
for tool in git cmake python3 c++; do
    command -v "$tool" >/dev/null 2>&1 || missing+=("$tool")
done
if ((${#missing[@]})); then
    echo "Missing build tools: ${missing[*]}" >&2
    echo "Install them and the KDE/Qt development packages first. For example:" >&2
    echo "  Arch/CachyOS: sudo pacman -S --needed base-devel git cmake extra-cmake-modules qt6-base qt6-declarative qt6-shadertools qt6-tools kwin kdecoration libepoxy libxcb python" >&2
    echo "  Fedora:       sudo dnf install git cmake gcc-c++ extra-cmake-modules qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtshadertools-devel qt6-qttools-devel kwin-devel kdecoration-devel libepoxy-devel libxcb-devel python3 'cmake(KF6Config)' 'cmake(KF6CoreAddons)' 'cmake(KF6I18n)' 'cmake(KF6KCMUtils)' 'cmake(KF6WindowSystem)'" >&2
    exit 1
fi

mkdir -p "$data" "$state"

# One run at a time: the timer and a manual update must not build together.
exec 9>"$state/lock"
if ! flock -n 9; then
    say "Another Mineral Glass install or update is running."
    exit 0
fi

if [[ -d "$src/.git" ]]; then
    git -C "$src" remote set-url origin "$repo"
    git -C "$src" fetch --quiet --depth 1 origin "$branch" || fail "Could not reach $repo; Mineral Glass was not updated."
else
    say "Downloading Mineral Glass"
    rm -rf "$src"
    git clone --quiet --depth 1 --branch "$branch" "$repo" "$src" || fail "Could not download $repo."
    git -C "$src" fetch --quiet --depth 1 origin "$branch"
fi
latest="$(git -C "$src" rev-parse FETCH_HEAD)"
installed="$(cat "$state/installed-commit" 2>/dev/null || true)"

if [[ "$mode" == "--check" ]]; then
    if [[ "$latest" == "$installed" ]]; then say "Mineral Glass is up to date (${latest:0:9})."; else say "Update available: ${installed:0:9} -> ${latest:0:9}"; fi
    exit 0
fi
if [[ "$mode" == "--auto" && "$latest" == "$installed" ]]; then
    exit 0
fi

# The checkout is managed by this script, so it always matches the remote.
git -C "$src" checkout --quiet --force --detach "$latest"
git -C "$src" clean --quiet -fdx -e build

say "Building Mineral Glass ${latest:0:9}"
log="$state/build.log"
if ! { cmake -S "$src" -B "$src/build" -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_BUILD_TYPE=Release \
        && cmake --build "$src/build" --parallel; } >"$log" 2>&1; then
    tail -n 25 "$log" >&2
    fail "Mineral Glass ${latest:0:9} did not build; the installed version is unchanged. Log: $log"
fi

if [[ "$dry" == "1" ]]; then
    say "Dry run: built $src/build, installed nothing."
    exit 0
fi

say "Installing to $prefix"
if [[ -w "$prefix" ]]; then
    cmake --install "$src/build" >>"$log" 2>&1 || fail "Install failed. Log: $log"
elif sudo -n true 2>/dev/null; then
    sudo cmake --install "$src/build" >>"$log" 2>&1 || fail "Install failed. Log: $log"
elif [[ "$mode" != "--auto" && -t 0 ]] || [[ "$mode" != "--auto" && -e /dev/tty ]]; then
    # Piped from curl, stdin is the script; ask for the password on the terminal.
    sudo cmake --install "$src/build" </dev/tty >>"$log" 2>&1 || fail "Install failed. Log: $log"
elif command -v pkexec >/dev/null 2>&1 && [[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]]; then
    # Unattended run in a desktop session: one authentication prompt.
    pkexec "$(command -v cmake)" --install "$src/build" >>"$log" 2>&1 \
        || fail "Mineral Glass ${latest:0:9} is built but was not installed (authentication was cancelled). It will ask again tomorrow."
else
    fail "Mineral Glass ${latest:0:9} is built but needs: sudo cmake --install $src/build"
fi
printf '%s\n' "$latest" >"$state/installed-commit"

# Keep a copy of this script outside the checkout for the timer to run.
if [[ -f "$src/install.sh" ]]; then
    install -m 755 "$src/install.sh" "$data/update.sh"
fi

# The update timer is always set up and starts OFF: the user decides, in the
# settings module (Automatic updates) or with MINERALGL_AUTO_UPDATE. An update
# run never changes the choice.
if command -v systemctl >/dev/null 2>&1 && [[ -f "$data/update.sh" ]]; then
    mkdir -p "$units"
    cat >"$units/mineralgl-update.service" <<EOF
[Unit]
Description=Check for a Mineral Glass update

[Service]
Type=oneshot
Nice=15
Environment=MINERALGL_BRANCH=$branch MINERALGL_PREFIX=$prefix MINERALGL_REPO=$repo
ExecStart=$data/update.sh --auto
EOF
    cat >"$units/mineralgl-update.timer" <<'EOF'
[Unit]
Description=Daily Mineral Glass update check

[Timer]
OnCalendar=daily
RandomizedDelaySec=2h
Persistent=true

[Install]
WantedBy=timers.target
EOF
    systemctl --user daemon-reload 2>/dev/null || true
    case "${MINERALGL_AUTO_UPDATE:-}" in
        1) systemctl --user enable --now mineralgl-update.timer >/dev/null 2>&1 \
               && say "Automatic updates are on (daily check)." ;;
        0) systemctl --user disable --now mineralgl-update.timer >/dev/null 2>&1 || true
           say "Automatic updates are off." ;;
        *) if [[ "$mode" != "--auto" ]] && ! systemctl --user is-enabled --quiet mineralgl-update.timer 2>/dev/null; then
               say "Automatic updates are off. Turn them on under System Settings -> Desktop Effects -> Mineral Glass."
           fi ;;
    esac
fi

# First install only: put the settings shortcut in the system tray. Never in
# an unattended update, never twice, and not if the user turned it off in the
# tray before (it is then listed as known but not shown).
if [[ "$mode" != "--auto" && "${MINERALGL_TRAY:-1}" != "0" && ! -e "$state/tray-offered" ]]; then
    qdbus_cmd="$(command -v qdbus6 || command -v qdbus || true)"
    if [[ -n "$qdbus_cmd" ]] && "$qdbus_cmd" org.kde.plasmashell /PlasmaShell >/dev/null 2>&1; then
        tray_result="$("$qdbus_cmd" org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript '
var id = "org.mineralgl.settings", result = "no system tray found";
function list(w, key) { var v = w.readConfig(key, []); return typeof v === "string" ? (v ? v.split(",") : []) : v; }
panels().forEach(function (panel) {
    panel.widgets().forEach(function (w) {
        if (w.type !== "org.kde.plasma.systemtray" || result === "added") return;
        w.currentConfigGroup = ["General"];
        var extra = list(w, "extraItems"), known = list(w, "knownItems");
        if (extra.indexOf(id) >= 0) { result = "already there"; return; }
        if (known.indexOf(id) >= 0) { result = "removed by the user earlier, left alone"; return; }
        extra.push(id);
        w.writeConfig("extraItems", extra);
        w.reloadConfig();
        result = "added";
    });
});
print(result);' 2>/dev/null || true)"
        case "$tray_result" in
            *added*) say "Added Mineral Glass Settings to the system tray." ;;
            *) say "System tray: ${tray_result:-could not reach Plasma}." ;;
        esac
        : >"$state/tray-offered"
    fi
fi

notify "Mineral Glass ${latest:0:9} is installed. Log out and back in to load it."
