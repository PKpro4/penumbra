#!/bin/sh
# Installs penumbra-greeter as the greetd login screen.
#
#   sudo ./install.sh              install; asks before switching from your
#                                  current display manager to greetd
#   sudo ./install.sh --uninstall  switch back to the previous display manager
#
# What it does:
#   - installs cage (kiosk compositor the greeter runs in) if missing
#   - copies penumbra-greeter to /usr/local/bin
#   - creates /var/lib/penumbra-greeter: owned by you, group greeter, so
#     penumbra-theme can sync the wallpaper/colors there and the greeter can
#     read them (and remember the last user/session)
#   - writes /etc/greetd/config.toml (old one kept as config.toml.penumbra-bak).
#     If the greeter ever fails to start, greetd falls back to the plain text
#     login (agreety), so you can always still log in.
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
data=/var/lib/penumbra-greeter
conf=/etc/greetd/config.toml
backup=$conf.penumbra-bak
statefile=/var/lib/penumbra-greeter/.previous-dm

if [ "$(id -u)" -ne 0 ]; then
	echo "run me with sudo: sudo $0 $*" >&2
	exit 1
fi
owner=${SUDO_USER:-}
if [ -z "$owner" ] || [ "$owner" = root ]; then
	echo "run me with sudo from your own account (SUDO_USER is not set)" >&2
	exit 1
fi
ownerhome=$(getent passwd "$owner" | cut -d: -f6)

current_dm() {
	l=$(readlink /etc/systemd/system/display-manager.service 2>/dev/null || true)
	[ -n "$l" ] && basename "$l" .service
}

if [ "${1:-}" = "--uninstall" ]; then
	prev=$(cat "$statefile" 2>/dev/null || echo sddm)
	[ -f "$backup" ] && mv "$backup" "$conf"
	systemctl disable greetd
	systemctl enable "$prev"
	echo "Back to $prev from the next boot. Files in $data and /usr/local/bin/penumbra-greeter were left in place."
	exit 0
fi

# --- packages ---
need=""
command -v greetd >/dev/null 2>&1 || need="$need greetd greetd-agreety"
command -v cage >/dev/null 2>&1 || need="$need cage"
python3 -c 'import gi; gi.require_version("Gtk", "4.0")' 2>/dev/null || need="$need python-gobject gtk4"
if [ -n "$need" ]; then
	echo "installing:$need"
	pacman -S --needed --noconfirm $need
fi

# --- greeter + shared data dir ---
install -Dm755 "$here/penumbra-greeter" /usr/local/bin/penumbra-greeter
install -d -m 2775 -o "$owner" -g greeter "$data"

# seed it with the current wallpaper and colors (penumbra-theme keeps it in sync)
python3 - "$ownerhome" "$data" <<'EOF'
import json, os, shutil, sys
home, data = sys.argv[1], sys.argv[2]
try:
    pal = json.load(open(os.path.join(home, ".cache/wal/colors.json")))
except (OSError, ValueError):
    sys.exit(0)
wp = pal.get("wallpaper", "")
theme = os.path.join(home, ".config/penumbra/theme")
if os.path.exists(theme):
    for line in open(theme):
        if line.startswith("wallpaper="):
            wp = line[10:].strip() or wp
if wp and os.path.exists(wp):
    shutil.copyfile(wp, os.path.join(data, "wallpaper"))
sem = {
    "background": pal["special"]["background"], "foreground": pal["special"]["foreground"],
    "accent": pal["colors"]["color4"], "accent2": pal["colors"]["color2"],
    "urgent": pal["colors"]["color1"], "dim": pal["colors"]["color8"],
}
json.dump(sem, open(os.path.join(data, "colors.json"), "w"), indent=2)
EOF
chown "$owner:greeter" "$data"/* 2>/dev/null || true
chmod 664 "$data"/* 2>/dev/null || true

# --- greetd config ---
[ -f "$conf" ] && [ ! -f "$backup" ] && cp "$conf" "$backup"
cat > "$conf" <<EOF
# written by penumbra greeter/install.sh (previous config: $backup)
[terminal]
vt = 1

[default_session]
# the graphical greeter; falls back to the text login if it can't start
command = "sh -c 'cage -s -d -- /usr/local/bin/penumbra-greeter || agreety --cmd penumbra'"
user = "greeter"
EOF

echo "penumbra-greeter installed."

# --- switch display manager (asks first) ---
dm=$(current_dm || true)
if [ "$dm" = greetd ]; then
	echo "greetd is already your display manager; the new greeter shows at the next login."
	exit 0
fi
printf 'Switch the login screen from %s to greetd now? It takes effect at the next boot. [y/N] ' "${dm:-none}"
read -r ans
case "$ans" in
y|Y|yes)
	[ -n "$dm" ] && echo "$dm" > "$statefile" && systemctl disable "$dm"
	systemctl enable greetd
	echo "Done. Reboot to see it. To go back: sudo $0 --uninstall"
	;;
*)
	echo "Not switched. Run this again (or: systemctl disable ${dm:-<dm>}; systemctl enable greetd) when you want it."
	;;
esac
