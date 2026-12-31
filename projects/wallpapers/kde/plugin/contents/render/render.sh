#!/usr/bin/env bash
# Renders a scene as a seamless loop, at any size.
#   bash render.sh <scene|all> [options]    scenes: lake aurora city torii falls
#   --size <w>x<h>   the video's size, from 160x120 to 7680x7680 (2560x1440)
#   --format <f>     mp4 (default), gif, or png, a still of the first frame
#   --params <list>  the scene's params, as 'seed=3;amber=0.60,0.80,1.00'; the city's laps are
#                    the loops it shows, each with other traffic
#   --dot <n>        pixels a dot; 0 fits it to the size (0)
#   --fps <n>        frames a second (10)
#   --speed <n>      percent, 10 to 400 (100)
#   --out <file>     where to (Videos/vulpen-wallpapers/<scene>-<w>x<h>.mp4 in your home)
# Needs ffmpeg, and Qt 6's qml6, which Plasma 6 has.
set -euo pipefail
here=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
usage() { sed -n '2,/^set -/{/^set -/d;s/^# \{0,1\}//;p}' "$here/render.sh"; }
die() { echo "render.sh: $*" >&2; exit 2; }
all=(lake aurora city torii falls)
scenes=() size=2560x1440 format=mp4 params= dot=0 fps=10 speed=100 out=
while (($#)); do
  case $1 in
    -h | --help) usage; exit 0 ;;
    --size | --format | --params | --dot | --fps | --speed | --out)
      (($# > 1)) || die "$1 needs a value"
      printf -v "${1#--}" %s "$2"; shift 2 ;;
    all) scenes=("${all[@]}"); shift ;;
    lake | aurora | city | torii | falls) scenes=("$1"); shift ;;
    *) die "unknown: $1 (--help lists what it takes)" ;;
  esac
done
((${#scenes[@]})) || { usage; exit 2; }
for name in dot fps speed; do [[ ${!name} =~ ^[0-9]{1,4}$ ]] || die "--$name takes a whole number"; done
((fps > 0)) || die "--fps starts at 1"
((speed >= 10 && speed <= 400)) || die "--speed is from 10 to 400"
[[ $format == mp4 || $format == gif || $format == png ]] || die "--format is mp4, gif or png"
[[ ${#scenes[@]} == 1 || -z $out ]] || die "--out names one file, so not with all"
[[ $size =~ ^([1-9][0-9]{2,3})x([1-9][0-9]{2,3})$ ]] || die "--size is as 1920x1080"
w=${BASH_REMATCH[1]} h=${BASH_REMATCH[2]}
((w >= 160 && h >= 120 && w <= 7680 && h <= 7680)) || die "--size is from 160x120 to 7680x7680"
[[ $format != mp4 ]] || ((w % 2 == 0 && h % 2 == 0)) || die "an mp4's width and height are even"
qml=$(command -v qml6 || true)
[[ $qml || ! -x /usr/lib/qt6/bin/qml ]] || qml=/usr/lib/qt6/bin/qml
[[ $qml ]] || die "qml6 not found: it comes with Qt 6's declarative package"
command -v ffmpeg >/dev/null || die "ffmpeg not found"
# As dot() in scenes.js.
if ((dot == 0)); then
  if ((w >= h)); then dot=$((w / 320 < h / 180 ? w / 320 : h / 180)); else dot=$((h / 240)); fi
  ((dot > 0)) || dot=1
fi
wide=$(((w + dot - 1) / dot)) high=$(((h + dot - 1) / dot))

work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
render() {
  local scene=$1 to=$2 still=0 squares log=$work/log
  [[ $format != png ]] || still=1
  mkdir -p "$(dirname "$to")"; rm -f "$work"/*.png
  QT_FORCE_STDERR_LOGGING=1 "$qml" "$here/Render.qml" -- --scene "$scene" --width "$wide" \
    --height "$high" --params "$params" --fps "$fps" --speed "$speed" --still "$still" \
    --out "$work" >"$log" 2>&1 || { cat "$log" >&2; die "could not draw $scene"; }
  squares="scale=$wide:$high:flags=neighbor,scale=$((wide * dot)):$((high * dot)):flags=neighbor"
  squares+=",crop=$w:$h:$(((wide * dot - w) / 2)):$((high * dot - h))"
  case $format in
    mp4) ffmpeg -v error -y -framerate "$fps" -i "$work/%05d.png" \
      -vf "$squares,scale=out_color_matrix=bt709:out_range=tv,format=yuv420p" \
      -c:v libx264 -preset slow -crf 16 -tune animation -movflags +faststart \
      -color_primaries bt709 -color_trc bt709 -colorspace bt709 "$to" ;;
    gif) ffmpeg -v error -y -framerate "$fps" -i "$work/%05d.png" \
      -vf "$squares,split[a][b];[a]palettegen=stats_mode=full[p];[b][p]paletteuse=dither=none" "$to" ;;
    png) ffmpeg -v error -y -i "$work/00000.png" -vf "$squares" -update 1 -frames:v 1 "$to" ;;
  esac
  echo "rendered $to, $w by $h, $dot px a dot"
}
for scene in "${scenes[@]}"; do
  render "$scene" "${out:-${XDG_VIDEOS_DIR:-$HOME/Videos}/vulpen-wallpapers/$scene-${w}x$h.$format}"
done
