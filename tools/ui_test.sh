#!/bin/sh
# Startup shows only the settings; both start buttons; a click, Esc or F11 on the stripes; nothing of the settings in full screen.
# Wine + Xvfb + xfwm4, keyboard (Tab, Space) for the buttons, mouse for the click.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
WINE=${WINE:-/home/box/tools/wine-11.22-amd64-wow64/bin/wine}
export WINEPREFIX=${WINEPREFIX:-$HOME/.wine-st} WINEDEBUG=-all
mkdir -p shots build/run
cp build/StripeWander.exe build/run/
printf '[Wander]\nSpeed=1\nWidthA=5\nWidthB=5\nShowFps=1\nRotate=0\nAntiAlias=0\nBrightnessChange=1\nBrightness=30\n' > build/run/StripeWander.ini
cd build/run
timeout 150 xvfb-run -a -s "-screen 0 1280x900x24" sh -c "
  grab() { ffmpeg -loglevel error -y -f x11grab -draw_mouse 0 -video_size 1280x900 -i \$DISPLAY -frames:v 1 -update 1 $ROOT/shots/\$1.png; }
  xfwm4 --compositor=off --sm-client-disable >/dev/null 2>&1 &
  sleep 2
  $WINE StripeWander.exe &
  sleep 5; grab ui-0-start
  xdotool mousemove 141 75 click 1; sleep 2; grab ui-1-window
  xdotool mousemove 900 500 click 1; sleep 1.5; grab ui-2-click-closes-window
  xdotool mousemove 351 75 click 1; sleep 2; grab ui-3-full
  xdotool click 1; sleep 1.5; grab ui-4-click-closes-full
  xdotool mousemove 351 75 click 1; sleep 2; grab ui-5-full-again
  xdotool key Escape; sleep 1.5; grab ui-6-esc-closes-full
  xdotool mousemove 141 75 click 1; sleep 2
  xdotool key F11; sleep 2; grab ui-7-f11-full
  xdotool key F11; sleep 2; grab ui-8-f11-window
  xdotool key Escape; sleep 1.5; grab ui-9-esc
  ${WINE%wine}wineserver -k; true"
cd ../..
python3 - <<'PY'
import numpy as np
from PIL import Image
def im(n): return np.asarray(Image.open(f"shots/ui-{n}.png").convert("RGB")).astype(int)
def pure(a, box=(6, 6, 196, 30)):      # nothing but the hard 5/5 stripes outside the FPS label box
    h, w, _ = a.shape
    white = (a == 255).all(axis=2); black = (a == 0).all(axis=2)
    keep = np.ones((h, w), bool); keep[box[1]:box[3], box[0]:box[2]] = False
    x = np.mgrid[0:h, 0:w][1]
    return bool(((white | black) | ~keep).all()) and any(np.array_equal((((x - s) % 10) < 5)[keep], white[keep]) for s in range(10))
def settings_only(a):                    # the stripes are not on screen: the right part is the empty desktop
    return bool((a[:, 600:] == a[0, 700]).all()), bool((a[:, :400] != a[0, 700]).any())
for n in ("0-start", "2-click-closes-window", "4-click-closes-full", "6-esc-closes-full", "9-esc"):
    r, l = settings_only(im(n))
    print(f"ui-{n}: settings only {'OK' if r and l else 'FAIL'} (empty right side {r}, settings drawn {l})")
for n in ("3-full", "5-full-again", "7-f11-full"):
    print(f"ui-{n}: full screen, only stripes (and the FPS label): {'OK' if pure(im(n)) else 'FAIL'}")
a = im("1-window")
print("ui-1-window: stripes and settings both visible:", bool((a[:, 600:] != a[0, 1200]).any()) and bool((a[:, :400] != a[0, 1200]).any()))
a = im("8-f11-window")
print("ui-8-f11-window: stripes and settings both visible:", bool((a[:, 600:] != a[0, 1275]).any()) and bool((a[:, :400] != a[0, 1275]).any()))
PY
