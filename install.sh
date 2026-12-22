#!/usr/bin/env bash
# penumbra installer: dependencies, scenefx, compositor, helper scripts.
# EXPERIMENTAL and optional: the README explains how to build by hand instead.
#   ./install.sh            asks what you want
#   ./install.sh --full -y  everything, no questions
#   ./install.sh --help
set -euo pipefail

REPO=https://github.com/PKpro4/penumbra
WLROOTS_REPO=https://gitlab.freedesktop.org/wlroots/wlroots.git
WLROOTS_TAG=0.19.3
SCENEFX_REPO=https://github.com/wlrfx/scenefx
SCENEFX_TAG=0.4.1
BINDIR=$HOME/.local/bin
LOCAL=$HOME/.local
SESSION=/usr/share/wayland-sessions/penumbra.desktop
CORE_SCRIPTS="penumbra-session penumbra-launch penumbra-autostart penumbra-osk penumbra-lock penumbra-settings wal-penumbra wal-system wal-cava"

MODE= YES=0 DRY=0 DEPS=1 HELPERS= ECLIPSE= LOGIN= APPS=

if [ -t 1 ]; then B=$'\e[1m' G=$'\e[32m' Y=$'\e[33m' R=$'\e[31m' N=$'\e[0m'; else B= G= Y= R= N=; fi
say()  { printf '%s==>%s %s\n' "$B$G" "$N" "$*"; }
warn() { printf '%s==> %s%s\n' "$Y" "$*" "$N" >&2; }
die()  { printf '%serror:%s %s\n' "$R" "$N" "$*" >&2; exit 1; }
run()  { if [ "$DRY" = 1 ]; then printf '   would run: %s\n' "$*"; else "$@"; fi; }

usage() { cat <<'USAGE'
penumbra installer (experimental, optional: see "by hand" in the README)

usage: ./install.sh [options]      (no options: asks what you want)

what to install
  --full            compositor + helper scripts + eclipse + login entry + apps
  --minimal         only the compositor (installed to /usr/local/bin)
  --[no-]helpers    settings app, session launcher, lock screen, pywal scripts
  --[no-]eclipse    the terminal screensaver
  --[no-]login      add penumbra to your login screen's session list
  --[no-]apps       foot, grim, wtype, hyprlock, pywal16

how
  -y, --yes         don't ask, use the defaults (--full unless told otherwise)
  --skip-deps       don't install distro packages
  --dry-run         only show what would be done
  --uninstall       remove what this script installed (keeps your settings)
  -h, --help        this text
USAGE
}

while [ $# -gt 0 ]; do
	case $1 in
	--full) MODE=full ;;
	--minimal) MODE=minimal ;;
	--helpers) HELPERS=1 ;;   --no-helpers) HELPERS=0 ;;
	--eclipse) ECLIPSE=1 ;;   --no-eclipse) ECLIPSE=0 ;;
	--login) LOGIN=1 ;;       --no-login) LOGIN=0 ;;
	--apps) APPS=1 ;;         --no-apps) APPS=0 ;;
	-y|--yes) YES=1 ;;
	--skip-deps) DEPS=0 ;;
	--dry-run) DRY=1 ;;
	--uninstall) MODE=uninstall ;;
	-h|--help) usage; exit 0 ;;
	*) usage >&2; die "unknown option: $1" ;;
	esac
	shift
done

[ "$(id -u)" != 0 ] || die "run this as your normal user; it asks for sudo when needed"

# read from the terminal even when piped (curl ... | bash)
ask() { # question default(y/n)
	local a
	[ "$YES" = 1 ] && { [ "$2" = y ]; return; }
	printf '%s [%s] ' "$1" "$([ "$2" = y ] && echo Y/n || echo y/N)" >/dev/tty
	read -r a </dev/tty || a=
	case ${a:-$2} in [Yy]*) return 0 ;; *) return 1 ;; esac
}
have_tty() { { : </dev/tty; } 2>/dev/null; }

# --- where the source is (clone it when run through curl) -------------------
SRC=
self=${BASH_SOURCE[0]:-}
[ -n "$self" ] && [ -f "$(dirname "$self")/config.mk" ] && SRC=$(cd "$(dirname "$self")" && pwd)

uninstall() {
	[ -n "$SRC" ] || die "run --uninstall from the penumbra folder"
	local f
	for f in $CORE_SCRIPTS eclipse; do
		[ -e "$BINDIR/$f" ] || continue
		if cmp -s "$SRC/bin/$f" "$BINDIR/$f"; then run rm -f "$BINDIR/$f"
		else warn "kept $BINDIR/$f (it was changed)"; fi
	done
	[ ! -e "$SESSION" ] || run sudo rm -f "$SESSION"
	[ ! -e /usr/local/bin/penumbra ] || run sudo rm -f /usr/local/bin/penumbra /usr/local/share/wayland-sessions/penumbra.desktop
	say "done. Kept: $SRC, ~/.config/penumbra, distro packages, scenefx in ~/.local/lib"
}
[ "$MODE" != uninstall ] || { uninstall; exit 0; }

# --- choices -----------------------------------------------------------------
if [ -z "$MODE" ] && [ "$YES" = 0 ] && [ -z "$HELPERS$ECLIPSE$LOGIN$APPS" ]; then
	have_tty || die "no terminal to ask on; use --full -y or --minimal -y"
	printf '\n%spenumbra installer%s\n\n  1) full     compositor, settings app, lock screen, eclipse, login entry, apps\n  2) minimal  only the compositor\n  3) custom   choose each part\n\n' "$B" "$N" >/dev/tty
	printf 'which one? [1] ' >/dev/tty; read -r c </dev/tty || c=
	case ${c:-1} in
	1) MODE=full ;;
	2) MODE=minimal ;;
	3) MODE=full
	   ask "helper scripts and settings app?" y && HELPERS=1 || HELPERS=0
	   ask "eclipse terminal screensaver?" y && ECLIPSE=1 || ECLIPSE=0
	   ask "add penumbra to the login screen?" y && LOGIN=1 || LOGIN=0
	   ask "apps (foot, grim, wtype, hyprlock, pywal16)?" y && APPS=1 || APPS=0 ;;
	*) die "pick 1, 2 or 3" ;;
	esac
fi
if [ "$MODE" = minimal ]; then d=0; else d=1; fi
: "${HELPERS:=$d}" "${ECLIPSE:=$d}" "${LOGIN:=$d}" "${APPS:=$d}"

# --- packages ----------------------------------------------------------------
ID= ID_LIKE=
[ ! -r /etc/os-release ] || . /etc/os-release
family=
for i in $ID $ID_LIKE; do
	case $i in
	arch|archlinux|artix) family=arch ;;
	debian|ubuntu) family=debian ;;
	fedora) family=fedora ;;
	esac
	[ -z "$family" ] || break
done
case $family in
arch)
	PM="sudo pacman -S --needed"; [ "$YES" = 0 ] || PM="$PM --noconfirm"
	P_BASE="base-devel git meson ninja wayland wayland-protocols libinput libxkbcommon libdrm fcft pixman xorg-xwayland xcb-util-wm xcb-util-renderutil mesa libglvnd seatd hwdata libdisplay-info libliftoff"
	P_HELP="python-gobject gtk4 libadwaita"
	P_ECL="python-numpy"
	P_APPS="foot grim wtype hyprlock python-pipx" ;;
debian)
	PM="sudo apt-get install"; [ "$YES" = 0 ] || PM="$PM -y"
	P_BASE="build-essential git pkg-config meson ninja-build libwayland-dev wayland-protocols libxkbcommon-dev libinput-dev libdrm-dev libfcft-dev libpixman-1-dev libxcb1-dev libxcb-icccm4-dev libxcb-ewmh-dev libxcb-composite0-dev libxcb-render-util0-dev libxcb-xfixes0-dev libxcb-res0-dev xwayland libegl-dev libgles-dev libgbm-dev libseat-dev libudev-dev hwdata libdisplay-info-dev libliftoff-dev"
	P_HELP="python3-gi gir1.2-gtk-4.0 gir1.2-adw-1"
	P_ECL="python3-numpy"
	P_APPS="foot grim wtype pipx" ;;
fedora)
	PM="sudo dnf install"; [ "$YES" = 0 ] || PM="$PM -y"
	P_BASE="gcc make git pkgconf-pkg-config meson ninja-build wayland-devel wayland-protocols-devel libxkbcommon-devel libinput-devel libdrm-devel fcft-devel pixman-devel libxcb-devel xcb-util-wm-devel xcb-util-renderutil-devel xorg-x11-server-Xwayland-devel mesa-libEGL-devel libglvnd-devel mesa-libgbm-devel libseat-devel systemd-devel hwdata-devel libdisplay-info-devel libliftoff-devel"
	P_HELP="python3-gobject gtk4 libadwaita"
	P_ECL="python3-numpy"
	P_APPS="foot grim wtype pipx" ;;
*)
	PM= P_BASE= P_HELP= P_ECL= P_APPS= ;;
esac

export PKG_CONFIG_PATH="$LOCAL/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
pc() { pkg-config --exists "$1" 2>/dev/null; }
yn() { [ "$1" = 1 ] && echo yes || echo no; }

warn "EXPERIMENTAL: this script is new and not tested on every distro. It installs"
warn "packages with sudo and builds into ~/.local. Use it at your own risk; --dry-run"
warn "only shows the steps, and the README explains how to build by hand instead."
say "plan"
cat <<PLAN
   distro packages    $([ "$DEPS" = 1 ] && echo "${family:-not supported, install them yourself}" || echo skipped)
   wlroots 0.19       $(pc wlroots-0.19 && echo "already there" || echo "built into ~/.local")
   scenefx 0.4        $(pc scenefx-0.4 && echo "already there" || echo "built into ~/.local")
   source             ${SRC:-$HOME/penumbra (cloned)}
   settings, scripts  $(yn $HELPERS)
   eclipse            $(yn $ECLIPSE)
   login entry        $(yn $LOGIN)
   apps               $(yn $APPS)
PLAN
if [ "$YES" = 0 ] && [ "$DRY" = 0 ]; then
	have_tty || die "no terminal to confirm on; add -y"
	ask "this is experimental, go ahead?" n || exit 0
fi

if [ "$DEPS" = 1 ] && [ -n "$PM" ]; then
	pkgs=$P_BASE
	[ "$HELPERS" = 0 ] || pkgs="$pkgs $P_HELP"
	[ "$ECLIPSE" = 0 ] || pkgs="$pkgs $P_ECL"
	[ "$APPS" = 0 ] || pkgs="$pkgs $P_APPS"
	say "installing packages"
	[ "$family" != debian ] || run sudo apt-get update
	# shellcheck disable=SC2086
	if have_tty; then run $PM $pkgs </dev/tty; else run $PM $pkgs; fi || die "package install failed (see above). Fix it, or install them yourself and use --skip-deps"
elif [ "$DEPS" = 1 ]; then
	warn "I don't know this distro's package names. Needed: a C compiler, make, git, pkg-config, meson, ninja, wayland, wayland-protocols, libxkbcommon, libinput, libdrm, fcft, pixman, libxcb, xcb-util-wm, xwayland; GTK4, libadwaita and python-gobject for the settings app, numpy for eclipse"
fi

if [ "$DRY" = 0 ]; then
	missing=
	for t in git make cc pkg-config meson ninja; do command -v $t >/dev/null || missing="$missing $t"; done
	[ -z "$missing" ] || die "missing tools:$missing"
	for l in wayland-server wayland-protocols wayland-scanner xkbcommon libinput libdrm fcft pixman-1 xcb xcb-icccm; do pc $l || missing="$missing $l"; done
	[ -z "$missing" ] || die "missing libraries (pkg-config names):$missing"
fi

TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
build_meson() { # name url tag meson-options...
	local name=$1 url=$2 tag=$3; shift 3
	say "building $name $tag into ~/.local"
	run git clone -q --depth 1 -b "$tag" "$url" "$TMP/$name"
	run meson setup "$TMP/$name/build" "$TMP/$name" --prefix="$LOCAL" --libdir=lib --buildtype=release -Dexamples=false "$@"
	run ninja -C "$TMP/$name/build" install
}
rpath="-Dc_link_args=['-Wl,-rpath,$LOCAL/lib']"  # list form: meson splits plain values at commas
pc wlroots-0.19 ||
	build_meson wlroots "$WLROOTS_REPO" "$WLROOTS_TAG" -Dxwayland=enabled "$rpath"
pc scenefx-0.4 || build_meson scenefx "$SCENEFX_REPO" "$SCENEFX_TAG" "$rpath"

# --- compositor ----------------------------------------------------------------
if [ -z "$SRC" ]; then
	SRC=$HOME/penumbra
	if [ -f "$SRC/config.mk" ]; then say "using the existing $SRC"
	elif [ -e "$SRC" ]; then die "$SRC exists but isn't penumbra"
	else run git clone "$REPO" "$SRC"; fi
fi
say "building penumbra"
run make -C "$SRC"

# --- helper scripts ------------------------------------------------------------
put() { # bin/ file -> ~/.local/bin, keeping a changed old one as .bak
	if [ -e "$BINDIR/$1" ] && ! cmp -s "$SRC/bin/$1" "$BINDIR/$1"; then
		warn "$BINDIR/$1 differs, old one saved as $1.bak"
		run cp -L "$BINDIR/$1" "$BINDIR/$1.bak"
	fi
	run install -Dm755 "$SRC/bin/$1" "$BINDIR/$1"
}
if [ "$HELPERS" = 1 ]; then
	say "installing helper scripts to $BINDIR"
	for f in $CORE_SCRIPTS; do put "$f"; done
	# pywal template that turns a wallpaper into the compositor's colours
	tpl=${XDG_CONFIG_HOME:-$HOME/.config}/wal/templates/penumbra-colors.h
	[ -e "$tpl" ] || run install -Dm644 "$SRC/templates/penumbra-colors.h" "$tpl"
	# the scripts look for the source in ~/penumbra
	if [ "$SRC" != "$HOME/penumbra" ]; then
		if [ ! -e "$HOME/penumbra" ]; then run ln -s "$SRC" "$HOME/penumbra"
		elif [ ! "$HOME/penumbra" -ef "$SRC" ]; then warn "~/penumbra is something else; set PENUMBRADIR=$SRC in your environment"; fi
	fi
else
	say "installing penumbra to /usr/local/bin"
	run sudo install -Dm755 "$SRC/penumbra" /usr/local/bin/penumbra
fi
[ "$ECLIPSE" = 0 ] || put eclipse

if [ "$LOGIN" = 1 ]; then
	say "adding the login entry"
	if [ "$HELPERS" = 1 ]; then cmd=$BINDIR/penumbra-session; else cmd=/usr/local/bin/penumbra; fi
	printf '[Desktop Entry]\nName=Penumbra\nComment=Penumbra Wayland Compositor\nExec=%s\nType=Application\n' "$cmd" > "$TMP/penumbra.desktop"
	run sudo install -Dm644 "$TMP/penumbra.desktop" "$SESSION"
fi

if [ "$APPS" = 1 ] && ! command -v wal >/dev/null; then
	if command -v pipx >/dev/null || [ "$DRY" = 1 ]; then run pipx install pywal16 || warn "pywal16 failed to install; themes from wallpapers won't work until you install it"
	else warn "pipx not found; install pywal16 yourself for wallpaper themes"; fi
fi

say "done"
[ "$HELPERS" = 1 ] && start=penumbra-session || start=penumbra
echo "   start it from a tty with:  $start$([ "$LOGIN" = 0 ] || echo '   (or pick Penumbra on your login screen)')"
[ "$HELPERS" = 0 ] || echo "   settings: penumbra-settings   |   terminal: Super+Q   |   quit: Super+Shift+Q"
case ":$PATH:" in *":$BINDIR:"*) ;; *) [ "$HELPERS$ECLIPSE" = 00 ] || warn "$BINDIR is not in your PATH; add it to run the scripts by name" ;; esac
