#!/usr/bin/env bash
# Installs the scenes as a wallpaper of KDE Plasma 6, for this user, or updates it.
#   bash install.sh                  then pick it: right click on the desktop, Desktop and
#                                    Wallpaper, wallpaper type Vulpen Wallpapers
#   bash install.sh --set <scene>    and shows it on every screen: lake aurora city torii falls
#   bash install.sh --remove         takes it off; pick another wallpaper first
# Needs Plasma 6, python3, and Qt 6's qsb, which builds the shaders.
set -euo pipefail
here=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
id=vulpen-wallpapers
die() { echo "install.sh: $*" >&2; exit 2; }
((EUID != 0)) || die "run it without sudo: a wallpaper is a person's own"
command -v kpackagetool6 >/dev/null || die "kpackagetool6 not found: this needs KDE Plasma 6"
scene=
case ${1:-} in
  "") ;;
  --remove) exec kpackagetool6 -t Plasma/Wallpaper -r "$id" ;;
  --set)
    scene=${2:-}
    [[ $scene =~ ^(lake|aurora|city|torii|falls)$ ]] || die "--set takes lake, aurora, city, torii or falls" ;;
  *) sed -n '2,/^set -/{/^set -/d;s/^# \{0,1\}//;p}' "$here/install.sh"; exit 2 ;;
esac
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
cp -r "$here/plugin" "$work/$id"
python3 "$here/build-shaders.py" "$work/$id/contents"
if kpackagetool6 -t Plasma/Wallpaper -s "$id" >/dev/null 2>&1; then
  kpackagetool6 -t Plasma/Wallpaper -u "$work/$id"
  echo "Plasma shows the update once it starts again: systemctl --user restart plasma-plasmashell"
else
  kpackagetool6 -t Plasma/Wallpaper -i "$work/$id"
fi
[[ $scene ]] || exit 0
dbus-send --session --print-reply --dest=org.kde.plasmashell /PlasmaShell \
  org.kde.PlasmaShell.evaluateScript "string:
    for (const desktop of desktops()) {
      desktop.wallpaperPlugin = '$id';
      desktop.currentConfigGroup = ['Wallpaper', '$id', 'General'];
      desktop.writeConfig('live', true);
      desktop.writeConfig('scene', '$scene');
      desktop.writeConfig('params', '');
      desktop.reloadConfig();
    }" >/dev/null
echo "every screen shows $scene"
