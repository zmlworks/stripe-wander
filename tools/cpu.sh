#!/bin/sh
# Rough CPU use under Wine + Xvfb (4K by default, SCREEN=WxH).  Not the real thing: Wine paces differently, Direct2D is software here and the picture goes through X11.
#   tools/cpu.sh "Key=Val ..."   prints the exe process (split into Mesa's software rasteriser threads and the rest) and Xvfb CPU
#   as % of one core (ticks are 1/100 s, 10 s window)
set -eu
cd "$(dirname "$0")/.."
WINE=${WINE:-/home/box/tools/wine-11.22-amd64-wow64/bin/wine}
export WINEPREFIX=${WINEPREFIX:-$HOME/.wine-st} WINEDEBUG=-all
mkdir -p build/run
cp ${EXE:-build/StripeWander.exe} build/run/StripeWander.exe
arg=
{ echo "[Wander]"; for kv in $1; do case $kv in FullScreen=1) arg=/full; [ -n "${KEEPFULL:-}" ] && echo "$kv";; Windowed=1) arg=/window;; *) echo "$kv";; esac; done; } > build/run/StripeWander.ini
cd build/run
timeout 120 xvfb-run -a -s "-screen 0 ${SCREEN:-3840x2160}x24" sh -c "
  xfwm4 --compositor=off --sm-client-disable >/dev/null 2>&1 &
  sleep 2
  $WINE StripeWander.exe $arg &
  sleep 6
  exe=\$(pgrep -f 'StripeWander\.exe( /[a-z]+)?$' | tail -1)
  xv=\$(pgrep -n Xvfb)
  snap() { for t in /proc/\$1/task/*; do awk -F'[()]' -v id=\$(basename \$t) '{split(\$3, f, \" \"); print id, \$2, f[12] + f[13]}' \$t/stat; done; }
  snap \$exe > /tmp/cpu-s0; x0=\$(awk '{print \$14+\$15}' /proc/\$xv/stat); sleep 10
  snap \$exe > /tmp/cpu-s1; x1=\$(awk '{print \$14+\$15}' /proc/\$xv/stat)
  awk 'NR==FNR{a[\$1]=\$3; next} {d=\$3-a[\$1]; t+=d; if (\$2 ~ /^llvmpipe/) r+=d} END{printf \"exe %d %% of one core (software rasteriser threads %d %%, the rest %d %%)\", t/10, r/10, (t-r)/10}' /tmp/cpu-s0 /tmp/cpu-s1
  echo \";  Xvfb: \$(( (x1-x0) / 10 )) %\"
  ${WINE%wine}wineserver -k; true"
