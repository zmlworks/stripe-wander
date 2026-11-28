#!/bin/sh
# 更新 (R) re-rolls the random flow direction: with Direction=2 (random) the sign of the flow, measured from the shots after
# each of 8 presses, must come out both ways; with Direction=0 it never changes.   Wine + Xvfb + xfwm4.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
WINE=${WINE:-/home/box/tools/wine-11.22-amd64-wow64/bin/wine}
export WINEPREFIX=${WINEPREFIX:-$HOME/.wine-st} WINEDEBUG=-all
mkdir -p shots build/run
cp build/StripeWander.exe build/run/
for dir in 2 0; do
  printf '[Wander]\nRotate=0\nAngle=0\nSpeed=8\nWidthA=25\nWidthB=15\nDirection=%s\n' $dir > build/run/StripeWander.ini
  ( cd build/run && timeout 150 xvfb-run -a -s "-screen 0 1280x720x24" sh -c "
    grab() { ffmpeg -loglevel error -y -f x11grab -video_size 1280x720 -i \$DISPLAY -frames:v 1 -update 1 $ROOT/shots/upd-$dir-\$1.png; date +%s.%N >> $ROOT/shots/upd-$dir.times; }
    rm -f $ROOT/shots/upd-$dir.times
    xfwm4 --compositor=off --sm-client-disable >/dev/null 2>&1 &
    sleep 2
    $WINE StripeWander.exe /full &
    sleep 4
    for i in 0 1 2 3 4 5 6 7; do
      xdotool key r; sleep 0.3; grab \${i}a; sleep 1.2; grab \${i}b
    done
    ${WINE%wine}wineserver -k; true" )
  python3 - $dir <<'PY'
import subprocess, sys, re
d = sys.argv[1]
t = [float(x) for x in open(f"shots/upd-{d}.times")]
signs = []
for i in range(8):
    ph = []
    for s in "ab":
        out = subprocess.run(["python3", "tools/verify_wander.py", f"shots/upd-{d}-{i}{s}.png", "25", "15"], capture_output=True, text=True).stdout
        a, k = map(float, re.search(r"angle (\S+) deg, phase (\S+),", out).groups())
        if abs((a - 0 + 180) % 360 - 180) > 90: k = (-k - 25) % 40      # the mirror-image solution
        ph.append(k)
    v = ((ph[1] - ph[0] + 20) % 40 - 20) / (t[2 * i + 1] - t[2 * i])
    signs.append(1 if v > 0 else -1)
    print(f"  Direction={d}, press {i + 1}: {v:+.2f} px/s")
ok = (set(signs) == {1, -1}) if d == "2" else (set(signs) == {1})
print(f"Direction={d}: signs {signs} -> {'OK' if ok else 'FAIL'}")
sys.exit(0 if ok else 1)
PY
done
