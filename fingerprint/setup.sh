#!/bin/sh
# Fingerprint unlock for penumbra on the ThinkPad X380 Yoga.
#
# The X380's sensor (USB 138a:009d, Validity/Synaptics) isn't supported by
# the normal fprintd/libfprint. python-validity drives it instead (it also
# turns on the sensor's white light while it waits for a finger), and
# open-fprintd provides the standard fprintd D-Bus service that hyprlock uses.
#
# Run it once from a terminal as yourself (not with sudo); it asks for your
# password when needed:
#     sh ~/penumbra/fingerprint/setup.sh
#
# Steps:
#   1. install hyprlock (lock screen)
#   2. install python-validity, open-fprintd and fprintd-clients from the AUR
#   3. download the sensor firmware from Lenovo
#   4. start the sensor service (and keep it working across suspend)
#   5. enroll a finger, then test it
#
# This does NOT change PAM, so login/sudo keep working exactly as before;
# only the lock screen uses the fingerprint.
set -eu

say() { printf '\n\033[1m==> %s\033[0m\n' "$*"; }

if [ "$(id -u)" -eq 0 ]; then
	echo "run this as your user, not with sudo" >&2
	exit 1
fi

say "1/5 hyprlock"
sudo pacman -S --needed hyprlock

say "2/5 python-validity + open-fprintd + fprintd-clients (AUR)"
if pacman -Q fprintd >/dev/null 2>&1; then
	echo "fprintd (the standard daemon) is installed and conflicts with open-fprintd; removing it"
	sudo pacman -Rns fprintd
fi
yay -S --needed python-validity open-fprintd fprintd-clients

say "3/5 sensor firmware"
sudo validity-sensors-firmware

say "4/5 services"
sudo systemctl enable --now python3-validity.service
sudo systemctl enable open-fprintd-resume.service open-fprintd-suspend.service 2>/dev/null || true
sleep 2
if ! systemctl is-active --quiet python3-validity.service; then
	echo
	echo "python3-validity did not start. Its log:"
	journalctl -u python3-validity -n 30 --no-pager || true
	cat <<'EOF'

If the sensor was set up by Windows before, it usually needs a factory
reset first (this erases fingerprints stored on the sensor, e.g. from
Windows Hello):
    sudo systemctl stop python3-validity
    sudo validity-sensors-tools --tool=factory-reset
    sudo systemctl start python3-validity
then run this script again.
EOF
	exit 1
fi

say "5/5 enroll a finger (touch the sensor repeatedly when asked)"
finger="${1:-right-index-finger}"
fprintd-enroll -f "$finger"

say "test: touch the sensor once (the white light should be on)"
fprintd-verify || true

cat <<'EOF'

Done. Lock with Super+L: touch the sensor or type your password.
To add another finger:   fprintd-enroll -f left-index-finger
To list fingers:         fprintd-list "$USER"
EOF
