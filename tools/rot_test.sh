#!/bin/sh
# Run, pause with Space, grab twice (must be identical), fit the shot to the renderer model.
#   tools/rot_test.sh NAME "Key=Val ..." SECS WA WB [verify_wander.py options]
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
WINE=${WINE:-/home/box/tools/wine-11.22-amd64-wow64/bin/wine}
export WINEPREFIX=${WINEPREFIX:-$HOME/.wine-st} WINEDEBUG=-all
name=$1 opts=$2 secs=$3 wa=$4 wb=$5
shift 5
mkdir -p shots build/run
cp build/StripeWander.exe build/run/
arg=
{ echo "[Wander]"; for kv in $opts; do case $kv in FullScreen=1) arg=/full;; Windowed=1) arg=/window;; *) echo "$kv";; esac; done; } > build/run/StripeWander.ini
cd build/run
timeout 90 xvfb-run -a -s "-screen 0 1280x720x24" sh -c "
  grab() { ffmpeg -loglevel error -y -f x11grab -video_size 1280x720 -i \$DISPLAY -frames:v 1 -update 1 $ROOT/shots/\$1.png; }
  xfwm4 --compositor=off --sm-client-disable >/dev/null 2>&1 &
  sleep 2
  $WINE StripeWander.exe $arg &
  sleep $secs
  xdotool key space; sleep 1; grab $name; sleep 1; grab $name-b
  ${WINE%wine}wineserver -k; true"
cd ../..
python3 - "$name" <<'PY'
import sys, numpy as np
from PIL import Image
a, b = (np.asarray(Image.open(f"shots/{sys.argv[1]}{s}.png")) for s in ("", "-b"))
print("paused shots identical:", np.array_equal(a, b))
PY
python3 tools/verify_wander.py shots/$name.png $wa $wb "$@"
